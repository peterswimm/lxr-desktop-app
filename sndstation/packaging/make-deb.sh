#!/usr/bin/env bash
#
# Build LXR for sndstation and package it as a .deb for a unit:
#
#   /usr/bin/lxr                            the app
#   /usr/share/sndstation/apps/lxr.json     its manifest: the launcher lists it
#   /usr/share/lxr/fonts/                   its typefaces, Atkinson Hyperlegible, and the licences
#   /usr/lib/clap/lxr.clap                  the CLAP plugin, built from native/
#   /usr/share/doc/toilville-sndstation-lxr/copyright
#
# One package, one LXR, toilville-sndstation-lxr (the publisher and sndstation in
# every package name; the program and its paths stay lxr): the launcher lists the
# app under APPS and its plugin scan finds the plugin, for CLAP hosts. The plugin is built with CLAP alone
# (no VST3); configuring native/ downloads clap-wrapper unless
# CLAP_WRAPPER_ROOT names a checkout.
#
# and two empty, transitional packages, lxr_<version>_all.deb and
# lxr-sndstation_<version>_all.deb: the app's old names, so a unit that has
# either moves to toilville-sndstation-lxr on a normal update. They are marked
# Sndstation-Hide: yes, so SHOP does not list a second LXR.
#
#   sndstation/packaging/make-deb.sh --sndstation-dir DIR
#       --sndstation-dir DIR  the sndstation tree to build against (with its submodules)
#       --build-dir DIR       where to build (default: sndstation/build-deb)
#       --out DIR             where the .deb goes (default: sndstation/dist)
#       --revision R          the package revision: rebuilds of one version
#                             (default: 1). "auto" is when sndstation/ or
#                             native/ last changed, UTC YYYYMMDDHHMM, +local
#                             when uncommitted, for builds between versions
#       --needs-sndstation V  the oldest sndstation release it depends on
#                             (default: 0.19.1)
#       --no-tests            skip the tests
#       --quiet               no build output
#
# Build it where the platform's own release is built, so it installs where the
# platform does: arm64 Ubuntu 22.04 (sndstation's docs/project/release-process.md),
# which makes a package for Ubuntu 22.04 and later and Debian bookworm and later.
# What has to be installed there:
#
#   build-essential cmake pkg-config libsdl2-dev libsdl2-ttf-dev libsdl2-image-dev
#   libasound2-dev
#
# and cmake 3.27 or newer: the plugin's clap-wrapper asks for it, and 22.04's
# cmake is 3.22. pip has one: `python3 -m pip install 'cmake>=3.27'`, ahead of
# /usr/bin on PATH (.github/workflows/native-plugins.yml takes it from the
# distribution's backports instead).
#
# Then, on the unit: sudo apt install ./toilville-sndstation-lxr_<version>_arm64.deb
set -euo pipefail

here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)   # sndstation/ in the LXR repo
cd "$here"

PKG=toilville-sndstation-lxr
OLD=lxr-sndstation   # the name before 0.2.0~beta.3: a transitional package
OLD_NAME=lxr         # the name up to 0.2.0~beta.3: a transitional package
sndstation_dir=""
build_dir=build-deb
out_dir=dist
# -1 is the first build of a version, and a published version is never replaced
revision=1
# the oldest sndstation released to units (the platform archive's newest,
# 2026-12-12), 0.19.1; built against SDK 0.21.0, which is linked in statically
needs=0.19.1
tests=1
quiet=0
maintainer="LXR port contributors and Toilville <mayor@toilville.com>"

die() { printf 'make-deb: %s\n' "$*" >&2; exit 1; }
step() { printf '\n== %s\n' "$*"; }
note() { printf '  %s\n' "$*"; }

while [ $# -gt 0 ]; do
    case "$1" in
        --sndstation-dir) sndstation_dir=$2; shift 2 ;;
        --build-dir)      build_dir=$2; shift 2 ;;
        --out)            out_dir=$2; shift 2 ;;
        --revision)       revision=$2; shift 2 ;;
        --needs-sndstation) needs=$2; shift 2 ;;
        --no-tests)       tests=0; shift ;;
        --quiet)          quiet=1; shift ;;
        -h|--help)        sed -n '2,/^set -euo/p' "$0" | sed '$d' | sed 's/^# \{0,1\}//'; exit 0 ;;
        *)                die "unknown option $1" ;;
    esac
done
[ -n "$sndstation_dir" ] || die "--sndstation-dir names the sndstation tree to build against"
[ -f "$sndstation_dir/include/sndstation/sndstation.h" ] || die "$sndstation_dir is not a sndstation tree"

# Everything missing at once, not the first thing.
missing=()
for t in cmake c++ pkg-config dpkg-deb dpkg-shlibdeps readelf; do
    command -v "$t" >/dev/null || missing+=("$t")
done
if command -v pkg-config >/dev/null; then
    for p in sdl2 SDL2_ttf SDL2_image alsa; do pkg-config --exists "$p" || missing+=("$p (pkg-config)"); done
fi
[ ${#missing[@]} -eq 0 ] || die "missing: ${missing[*]}"

# ── version: the project's, and a revision that moves by itself ──
version=$(sed -n 's/^project(lxr VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
[ -n "$version" ] || die "could not read the version from CMakeLists.txt"
if [ "$revision" = auto ]; then
    revision=$(cd .. && TZ=UTC git log -1 --format=%cd --date=format-local:%Y%m%d%H%M -- sndstation native 2>/dev/null || true)
    if [ -z "$revision" ]; then
        revision=1
    elif [ -n "$(cd .. && git status --porcelain -- sndstation native 2>/dev/null)" ]; then
        revision="$revision+local"
    fi
fi
# A beta is semver's X.Y.Z-beta.N. In a .deb that is written X.Y.Z~beta.N,
# since apt sorts "~" below the release. Empty for a release.
prerelease=beta.5
full="$version${prerelease:+~$prerelease}-$revision"
# the old name's versions this package replaces: every one before the rename
oldfloor="$version${prerelease:+~$prerelease}"
plat_version=$(sed -n 's/^set(SNDSTATION_VERSION \([0-9.]*\)).*/\1/p' "$sndstation_dir/CMakeLists.txt")
[ -n "$plat_version" ] || die "could not read SNDSTATION_VERSION from $sndstation_dir/CMakeLists.txt"

# ── build, test, install into a stage ──
jobs=$(nproc 2>/dev/null || echo 2)
run() { if [ "$quiet" = 1 ]; then "$@" >/dev/null; else "$@"; fi; }
step "building $PKG $full against sndstation $plat_version (for $needs and later) in $build_dir/"
run cmake -S . -B "$build_dir" -DCMAKE_BUILD_TYPE=Release -DSNDSTATION_DIR="$sndstation_dir" \
    -DLXR_SNDSTATION_TESTS="$([ "$tests" = 1 ] && echo ON || echo OFF)"
run cmake --build "$build_dir" -j"$jobs"
step "building the CLAP plugin in $build_dir/clap/"
run cmake -S ../native -B "$build_dir/clap" -DCMAKE_BUILD_TYPE=Release -DLXR_PLUGIN_FORMATS=CLAP \
    ${CLAP_WRAPPER_ROOT:+-DCLAP_WRAPPER_ROOT="$CLAP_WRAPPER_ROOT"} \
    -DLXR_TESTS="$([ "$tests" = 1 ] && echo ON || echo OFF)"
run cmake --build "$build_dir/clap" -j"$jobs" --target lxr_clap $([ "$tests" = 1 ] && echo lxr_clap_test)
if [ "$tests" = 1 ]; then
    step "testing"
    ctest --test-dir "$build_dir" --output-on-failure
    ctest --test-dir "$build_dir/clap" --output-on-failure
fi

stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
chmod 0755 "$stage"   # the archive's root is the unit's /
DESTDIR="$stage" run cmake --install "$build_dir" --prefix /usr --strip
# clap-wrapper builds the plugin into plugins/ and installs nothing: placed by hand,
# in lib/clap, as the CLAP spec names it.
plugin="$stage/usr/lib/clap/lxr.clap"
[ -f "$build_dir/clap/plugins/LXR.clap" ] || die "the plugin build made no plugins/LXR.clap"
install -d -m 0755 "$stage/usr/lib/clap"
install -m 0644 "$build_dir/clap/plugins/LXR.clap" "$plugin"
strip --strip-unneeded "$plugin"
install -d -m 0755 "$stage/DEBIAN" "$stage/usr/share/doc/$PKG"
cat > "$stage/usr/share/doc/$PKG/copyright" <<'COPYRIGHT'
LXR for sndstation: the LXR V2 drum machine's sound engine and sequencer as an
app for sndstation handhelds and as a CLAP plugin.

Files: *
License: GPL-3.0-only (/usr/share/common-licenses/GPL-3)
 "LXR" and "Erica Synths" are trademarks of Erica Synths, which the GPL does
 not grant; this package is not made or endorsed by Erica Synths.

Files: usr/share/lxr/fonts/AtkinsonHyperlegibleNext-*
Copyright: 2020-2024 The Atkinson Hyperlegible Next Project Authors
License: OFL-1.1 (usr/share/lxr/fonts/OFL-AtkinsonHyperlegibleNext.txt)

Files: usr/share/lxr/fonts/AtkinsonHyperlegibleMono-*
Copyright: 2020-2024 The Atkinson Hyperlegible Mono Project Authors
License: OFL-1.1 (usr/share/lxr/fonts/OFL-AtkinsonHyperlegibleMono.txt)

Files: usr/lib/clap/lxr.clap, the parts from clap-wrapper (free-audio/clap-wrapper)
Copyright: 2022 defiantnerd and the clap-wrapper contributors
License: MIT

Files: usr/lib/clap/lxr.clap, the parts from fmt (fmtlib/fmt, in clap-wrapper)
Copyright: 2012 Victor Zverovich and the fmt contributors
License: MIT

Files: usr/lib/clap/lxr.clap, the CLAP headers (free-audio/clap)
Copyright: 2021 Alexandre Bique
License: MIT
COPYRIGHT
find "$stage/usr" -type d -exec chmod 0755 {} +
find "$stage/usr/share" -type f -exec chmod 0644 {} +

app="$stage/usr/bin/lxr"
[ -x "$app" ] || die "the install put no /usr/bin/lxr in the stage"

# ── architecture and dependencies, read off the binary ──
machine=$(readelf -h "$app" | sed -n 's/^ *Machine: *//p')
case "$machine" in
    *AArch64*) arch=arm64 ;;
    *X86-64*)  arch=amd64 ;;
    *)         die "cannot map ELF machine '$machine' to a dpkg architecture" ;;
esac
host_arch=$(dpkg --print-architecture)
[ "$arch" = "$host_arch" ] || die "built for $arch on $host_arch: dpkg-shlibdeps needs a native build"
sd=$(mktemp -d)
mkdir -p "$sd/debian"
printf 'Source: x\nPackage: x\nArchitecture: any\n' > "$sd/debian/control"
libs=$(cd "$sd" && dpkg-shlibdeps -O "$app" "$plugin" | sed -n 's/^shlibs:Depends=//p')
rm -rf "$sd"
[ -n "$libs" ] || die "dpkg-shlibdeps found no dependencies for $app"
# The platform: the launcher that lists it and the session that brings the
# launcher back when it exits. The SDK is linked in, so all it needs of the
# installed platform besides those is the config the SDK reads from
# /usr/share/sndstation/config. The floor is the oldest release checked for
# both, not the SDK's own version, which can be one not released yet.
depends="sndstation (>= $needs), $libs"

size=$(du -sk "$stage/usr" | cut -f1)
cat > "$stage/DEBIAN/control" <<CONTROL
Package: $PKG
Version: $full
Section: sound
Priority: optional
Architecture: $arch
Depends: $depends
Maintainer: $maintainer
Installed-Size: $size
Sndstation-Kind: app
Sndstation-Name: LXR
Replaces: $OLD_NAME (<< $full), $OLD (<< $oldfloor)
Breaks: $OLD_NAME (<< $full), $OLD (<< $oldfloor)
Provides: $OLD_NAME (= $full), $OLD (= $full)
Description: LXR drum machine for sndstation handhelds
 The LXR V2 drum machine's sound engine and sequencer, ported from its
 firmware: seven drum voices and an FX bus, 16 patterns of up to 64 steps
 with parameter locks, Euclid and shuffle, played from the handheld's buttons
 and from MIDI. Listed in the sndstation launcher.
 .
 The same engine as a CLAP plugin, /usr/lib/clap/lxr.clap, for any CLAP host
 on the unit.
 .
 Based on the LXR firmware by Erica Synths (Eduards, Janis Zaharans),
 ported to sndstation by Toilville. Not official Erica Synths software.
CONTROL

# ── the package ──
step "packaging"
mkdir -p "$out_dir"
deb="$out_dir/${PKG}_${full}_${arch}.deb"
dpkg-deb --build --root-owner-group "$stage" "$deb" >/dev/null

# What it holds, asserted: what makes it work, nothing outside its own places,
# and no JetBrains face anywhere.
contents=$(dpkg-deb -c "$deb" | awk '{print $NF}')
for want in ./usr/bin/lxr ./usr/share/sndstation/apps/lxr.json ./usr/lib/clap/lxr.clap \
            ./usr/share/lxr/fonts/AtkinsonHyperlegibleNext-Regular.ttf \
            ./usr/share/lxr/fonts/AtkinsonHyperlegibleNext-ExtraBold.ttf \
            ./usr/share/lxr/fonts/AtkinsonHyperlegibleMono-Regular.ttf \
            ./usr/share/lxr/fonts/OFL-AtkinsonHyperlegibleNext.txt \
            ./usr/share/lxr/fonts/OFL-AtkinsonHyperlegibleMono.txt \
            "./usr/share/doc/$PKG/copyright"; do
    printf '%s\n' "$contents" | grep -qx "$want" || die "$deb has no $want"
done
if printf '%s\n' "$contents" | grep -vE '^\./(usr/(bin/(lxr)?|lib/(clap/(lxr\.clap)?)?|share/(sndstation/(apps/(lxr\.json)?)?|lxr/(fonts/.*)?|doc/(toilville-sndstation-lxr/(copyright)?)?)?)?)?$'; then
    die "$deb holds something outside its own places (above)"
fi
if printf '%s\n' "$contents" | grep -qi jetbrains; then die "$deb names a JetBrains face"; fi
dpkg-deb -c "$deb" | awk '$NF == "./" && $1 != "drwxr-xr-x" {exit 1}' || die "the archive root is not 0755"
# Without the kind a unit's SETTINGS, Software packages will not install it
# from a file or list it as an app from a vendor's source.
[ "$(dpkg-deb -f "$deb" Sndstation-Kind)" = app ] || die "$deb has no Sndstation-Kind: app"

# ── the transitional packages: an old name, empty, depending on the new ──
# A unit that has lxr or lxr-sndstation gets one of these as its update, and with
# it toilville-sndstation-lxr, which Replaces and Breaks the old files. They carry
# no Sndstation-Kind and say Sndstation-Hide: yes, so SHOP neither lists nor counts
# them: LXR stays one row, the app's.
# transitional NAME LONG: builds NAME_<full>_all.deb into $out_dir, path in $tdeb.
tstages=()
trap 'rm -rf "$stage" "${tstages[@]}"' EXIT
transitional() {
    local old=$1 long=$2 tstage tcontents
    tstage=$(mktemp -d)
    tstages+=("$tstage")
    chmod 0755 "$tstage"
    install -d -m 0755 "$tstage/DEBIAN" "$tstage/usr" "$tstage/usr/share" "$tstage/usr/share/doc" "$tstage/usr/share/doc/$old"
    cat > "$tstage/usr/share/doc/$old/copyright" <<COPYRIGHT
Transitional package: LXR for sndstation is now the package "$PKG". This one
holds no files of its own and can be removed once $PKG is installed.

Files: *
License: GPL-3.0-only (/usr/share/common-licenses/GPL-3)
COPYRIGHT
    chmod 0644 "$tstage/usr/share/doc/$old/copyright"
    cat > "$tstage/DEBIAN/control" <<CONTROL
Package: $old
Version: $full
Section: oldlibs
Priority: optional
Architecture: all
Depends: $PKG (>= $full)
Maintainer: $maintainer
Installed-Size: $(du -sk "$tstage/usr" | cut -f1)
Sndstation-Hide: yes
Description: transitional package: LXR is now $PKG
$(printf '%s\n' "$long" | sed 's/^/ /')
 This empty package takes a unit with the old name to $PKG on an update,
 and can be removed afterwards.
CONTROL
    tdeb="$out_dir/${old}_${full}_all.deb"
    dpkg-deb --build --root-owner-group "$tstage" "$tdeb" >/dev/null
    tcontents=$(dpkg-deb -c "$tdeb" | awk '{print $NF}')
    if printf '%s\n' "$tcontents" | grep -vE "^\./(usr/(share/(doc/($old/(copyright)?)?)?)?)?$"; then
        die "$tdeb holds something besides its copyright (above)"
    fi
    [ -z "$(dpkg-deb -f "$tdeb" Sndstation-Kind)" ] || die "$tdeb has a Sndstation-Kind: SHOP would list a second LXR"
    [ "$(dpkg-deb -f "$tdeb" Sndstation-Hide)" = yes ] || die "$tdeb is not Sndstation-Hide: yes"
}
step "packaging the transitional $OLD_NAME and $OLD"
transitional "$OLD" "The app's package was called lxr-sndstation up to 0.2.0~beta.2; it is now $PKG."
odeb=$tdeb
transitional "$OLD_NAME" "The app's package was called lxr up to 0.2.0~beta.3; it is now $PKG."
if dpkg-deb -c "$deb" | grep -q "$OLD"; then die "$deb has a path with the old name"; fi

echo
echo "$deb"
note "version      $full"
note "architecture $arch ($machine)"
note "depends      $depends"
note "installed    $size KiB"
note "transitional $odeb"
note "transitional $tdeb"
note "glibc        $(readelf -V "$app" | grep -o 'GLIBC_[0-9.]*' | sort -uV | tail -1) at most"
echo
echo "  on the unit: sudo apt install ./$(basename "$deb")"
echo "  (a unit with $OLD_NAME: sudo apt install ./$(basename "$tdeb") ./$(basename "$deb"), or just update)"
echo "  (a unit with $OLD: sudo apt install ./$(basename "$odeb") ./$(basename "$deb"), or just update)"
