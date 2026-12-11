#!/usr/bin/env python3
"""Convert binary PBM (P4) files to upscaled PNGs (stdlib only).

Usage: pbm2png.py SCALE file.pbm...   -> file.png next to each input.
PBM black (1) is drawn as an unlit OLED pixel (near black), white as lit.
A 1 px darker grid between pixels mimics the OLED pixel gap at scale >= 4.
"""
import struct
import sys
import zlib

LIT = (235, 245, 255)
OFF = (12, 12, 16)
GAP = (0, 0, 0)


def read_pbm(path):
    data = open(path, 'rb').read()
    parts = []
    pos = 0
    while len(parts) < 3:
        while data[pos:pos + 1].isspace():
            pos += 1
        if data[pos:pos + 1] == b'#':
            pos = data.index(b'\n', pos)
            continue
        end = pos
        while not data[end:end + 1].isspace():
            end += 1
        parts.append(data[pos:end])
        pos = end
    pos += 1
    assert parts[0] == b'P4', path
    w, h = int(parts[1]), int(parts[2])
    stride = (w + 7) // 8
    px = []
    for y in range(h):
        row = data[pos + y * stride:pos + (y + 1) * stride]
        px.append([not (row[x // 8] >> (7 - x % 8)) & 1 for x in range(w)])
    return w, h, px


def write_png(path, w, h, rows):
    def chunk(tag, body):
        c = tag + body
        return struct.pack('>I', len(body)) + c + struct.pack('>I', zlib.crc32(c) & 0xffffffff)
    raw = b''.join(b'\x00' + bytes(r) for r in rows)
    png = b'\x89PNG\r\n\x1a\n'
    png += chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0))
    png += chunk(b'IDAT', zlib.compress(raw, 9))
    png += chunk(b'IEND', b'')
    open(path, 'wb').write(png)


def main():
    scale = int(sys.argv[1])
    for path in sys.argv[2:]:
        w, h, px = read_pbm(path)
        rows = []
        for y in range(h * scale):
            r = bytearray()
            for x in range(w * scale):
                if scale >= 4 and (x % scale == scale - 1 or y % scale == scale - 1):
                    c = GAP if not px[y // scale][x // scale] else (200, 210, 220)
                else:
                    c = LIT if px[y // scale][x // scale] else OFF
                r += bytes(c)
            rows.append(r)
        out = path[:-4] + '.png'
        write_png(out, w * scale, h * scale, rows)
        print(out)


if __name__ == '__main__':
    main()
