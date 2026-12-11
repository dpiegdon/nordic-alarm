#!/usr/bin/env python3
"""Tile several PBM screens into one PNG (2 columns) for quick review.

Usage: contact_sheet.py SCALE out.png a.pbm b.pbm ...
"""
import sys
sys.dont_write_bytecode = True
import os

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pbm2png import read_pbm, write_png  # noqa: E402


def main():
    scale, out, files = int(sys.argv[1]), sys.argv[2], sys.argv[3:]
    cols, pad = 2, 8
    imgs = [read_pbm(f) for f in files]
    w, h = 128 * scale, 64 * scale
    nrows = (len(imgs) + cols - 1) // cols
    W, H = cols * (w + pad) + pad, nrows * (h + pad) + pad
    canvas = [bytearray(b'\x60\x60\x70' * W) for _ in range(H)]
    for i, (_, _, px) in enumerate(imgs):
        ox, oy = pad + (i % cols) * (w + pad), pad + (i // cols) * (h + pad)
        for y in range(h):
            row = canvas[oy + y]
            for x in range(w):
                c = b'\xeb\xf5\xff' if px[y // scale][x // scale] else b'\x0c\x0c\x10'
                row[(ox + x) * 3:(ox + x) * 3 + 3] = c
    write_png(out, W, H, canvas)
    print(out)


if __name__ == '__main__':
    main()
