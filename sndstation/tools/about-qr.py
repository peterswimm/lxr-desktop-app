#!/usr/bin/env python3
"""The QR code on LXR's ABOUT screen, made once and kept in the source.

    sndstation/tools/about-qr.py           make it (needs qrencode: apt install qrencode)
    sndstation/tools/about-qr.py --check   check it: python3 alone (ctest: lxr-about-qr)

The address is LXR_MANUAL_URL in sndstation/CMakeLists.txt, the one place it is
written. This writes sndstation/src/AboutQr.hpp: the address and the code's
modules, one string a row, '#' dark and '.' light, with no quiet zone (the
screen draws that). The handheld has no QR encoder and the app no image
loader; the screen draws each module as a square of whole pixels, as the
launcher draws a vendor's QR (sndstation's tools/vendor-qr.py).

--check stops when the header is missing, names another address than the
CMake file, or is not a QR's shape (square, 21 + 4k modules, the three finder
patterns in their corners). With qrencode on the PATH it also encodes the
address again and stops when the modules differ.
"""
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..")
CMAKE = os.path.join(ROOT, "CMakeLists.txt")
HEADER = os.path.join(ROOT, "src", "AboutQr.hpp")
LEVEL = "M"


def manual_url():
    with open(CMAKE, encoding="utf-8") as f:
        m = re.search(r'^set\(LXR_MANUAL_URL\s+"([^"]+)"\)', f.read(), re.M)
    if not m:
        sys.exit("about-qr: no set(LXR_MANUAL_URL \"...\") in sndstation/CMakeLists.txt")
    return m.group(1)


def encode(url):
    """The modules, '#' and '.', from qrencode's text output without a margin."""
    out = subprocess.run(["qrencode", "-t", "ASCII", "-m", "0", "-l", LEVEL, url],
                         check=True, capture_output=True, text=True).stdout
    rows = []
    for line in out.splitlines():
        if not line.strip():
            continue
        line = line.ljust(len(out.splitlines()[0]))
        rows.append("".join("#" if line[i] == "#" else "." for i in range(0, len(line), 2)))
    return rows


def write(url, rows):
    body = "\n".join('\t"%s",' % r for r in rows)
    text = (
        "// Made by sndstation/tools/about-qr.py with qrencode (level %s): do not edit.\n"
        "// The ABOUT screen's QR, '#' a dark module, no quiet zone.\n"
        "#pragma once\n\n"
        "namespace lxrapp::aboutqr {\n\n"
        'constexpr const char* kUrl = "%s";\n'
        "constexpr int kSize = %d;\n"
        "constexpr const char* kRows[kSize] = {\n%s\n};\n\n"
        "} // namespace lxrapp::aboutqr\n" % (LEVEL, url, len(rows), body))
    with open(HEADER, "w", encoding="utf-8") as f:
        f.write(text)


def read():
    """(url, rows) from the header, or (None, [])."""
    if not os.path.exists(HEADER):
        return None, []
    with open(HEADER, encoding="utf-8") as f:
        text = f.read()
    m = re.search(r'kUrl = "([^"]*)"', text)
    rows = re.findall(r'^\t"([#.]+)",$', text, re.M)
    return (m.group(1) if m else None), rows


def shape_problems(rows):
    n = len(rows)
    if n < 21 or (n - 21) % 4:
        return ["%d rows, not 21 + 4k" % n]
    if any(len(r) != n for r in rows):
        return ["the rows are not all %d modules long" % n]
    finder = ["#######", "#.....#", "#.###.#", "#.###.#", "#.###.#", "#.....#", "#######"]
    bad = []
    for name, (y, x) in {"top left": (0, 0), "top right": (0, n - 7), "bottom left": (n - 7, 0)}.items():
        if [rows[y + i][x:x + 7] for i in range(7)] != finder:
            bad.append("no finder pattern at the " + name)
    return bad


def main():
    url = manual_url()
    if "--check" not in sys.argv[1:]:
        if not shutil.which("qrencode"):
            sys.exit("about-qr: needs qrencode (apt install qrencode, brew install qrencode)")
        write(url, encode(url))
        print("about-qr: %s: %s" % (os.path.relpath(HEADER, ROOT), url))
        return 0
    have, rows = read()
    bad = []
    if have is None:
        bad.append("src/AboutQr.hpp is missing: run sndstation/tools/about-qr.py")
    elif have != url:
        bad.append("src/AboutQr.hpp encodes %s, LXR_MANUAL_URL is %s: run sndstation/tools/about-qr.py" % (have, url))
    else:
        bad += shape_problems(rows)
        if shutil.which("qrencode") and encode(url) != rows:
            bad.append("src/AboutQr.hpp's modules are not qrencode's for %s: run sndstation/tools/about-qr.py" % url)
    for b in bad:
        print("about-qr: " + b)
    if not bad:
        print("about-qr: ok, %d x %d modules for %s" % (len(rows), len(rows), url))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
