#!/usr/bin/env python3
"""Compare two 320x240 frames.

Raw files are little-endian ARGB, 320*240*4 bytes, as written by
`arcadeport --demo --dump frame.raw`. PNG files are accepted when Pillow
is installed. The script reports how many pixels differ and exits 1 when
any do. It does not know about MAME's bezel or snapshot border.
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

W, H = 320, 240


def load(path: Path) -> bytes:
    data = path.read_bytes()
    if data.startswith(b"P6"):
        header, _, rest = data.partition(b"\n255\n")
        if not header.startswith(b"P6\n320 240") or len(rest) != W * H * 3:
            sys.exit(f"{path} is not a 320x240 P6 PPM")
        raw = bytearray()
        for i in range(0, len(rest), 3):
            raw += bytes((rest[i + 2], rest[i + 1], rest[i], 255))
        return bytes(raw)
    if data.startswith(b"\x89PNG"):
        try:
            from PIL import Image
        except ImportError:
            sys.exit("PNG compare needs Pillow (python3 -m pip install pillow)")
        im = Image.open(path).convert("RGBA")
        if im.size != (W, H):
            sys.exit(f"{path} is {im.size[0]}x{im.size[1]}, expected {W}x{H}")
        raw = bytearray()
        for r, g, b, a in im.getdata():
            raw += bytes((b, g, r, a))
        return bytes(raw)
    if len(data) != W * H * 4:
        sys.exit(f"{path} is {len(data)} bytes, expected {W * H * 4}")
    return data


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("left")
    parser.add_argument("right")
    args = parser.parse_args()
    a = load(Path(args.left))
    b = load(Path(args.right))
    diff = 0
    for i in range(0, len(a), 4):
        if a[i:i + 4] != b[i:i + 4]:
            diff += 1
    print(f"differing pixels: {diff} / {W * H}")
    return 1 if diff else 0


if __name__ == "__main__":
    raise SystemExit(main())
