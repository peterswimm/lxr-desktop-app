#!/bin/sh
# The pictures in sndstation/docs/shots/: every screen the app draws, from a
# build's `lxr --shots`, as PNG. Run it after a change to how a screen looks
# and for every release; lxr-docs (ctest) checks each screen has one.
#
#   sndstation/tools/docs-shots.sh [BUILD_DIR]     (default sndstation/build)
#
# HOME and the XDG folders are a fresh temporary folder, as in the lxr-shots
# test, so no session, project or font of yours is in the pictures. The BMPs
# are written as PNG by python3 alone.
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
build=${1:-$here/build}
app=$build/lxr
[ -x "$app" ] || { echo "docs-shots: no $app; build first" >&2; exit 1; }
tmp=$(mktemp -d "${TMPDIR:-/tmp}/lxr-docs-shots.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/home" "$tmp/out"
HOME=$tmp/home XDG_CONFIG_HOME=$tmp/home/.config XDG_DATA_HOME=$tmp/home/.local/share \
    "$app" --shots "$tmp/out" >/dev/null
out=$here/docs/shots
mkdir -p "$out"
rm -f "$out"/lxr-*.png
python3 -I - "$out" "$tmp"/out/lxr-*.bmp <<'PY'
import os, struct, sys, zlib
out = sys.argv[1]
for bmp in sys.argv[2:]:
    d = open(bmp, "rb").read()
    off, = struct.unpack_from("<I", d, 10)
    w, h, _, bpp = struct.unpack_from("<iiHH", d, 18)
    step = (w * bpp // 8 + 3) & ~3
    rows = []
    for y in range(abs(h)):
        src = y if h < 0 else abs(h) - 1 - y
        line = d[off + src * step: off + src * step + w * bpp // 8]
        px = bpp // 8
        rows.append(b"\0" + b"".join(bytes((line[i + 2], line[i + 1], line[i])) for i in range(0, len(line), px)))
    def chunk(k, b):
        return struct.pack(">I", len(b)) + k + b + struct.pack(">I", zlib.crc32(k + b))
    png = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, abs(h), 8, 2, 0, 0, 0))
           + chunk(b"IDAT", zlib.compress(b"".join(rows), 9)) + chunk(b"IEND", b""))
    name = os.path.join(out, os.path.basename(bmp)[:-4] + ".png")
    open(name, "wb").write(png)
    print("docs-shots: " + name)
PY
