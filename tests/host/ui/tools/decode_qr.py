#!/usr/bin/env python3
"""Decode the QR codes in rendered pairing screens with a real decoder.

For every OUT/*.qr.txt the matching OUT/*.pbm is decoded with zxing-cpp
(python package `zxingcpp`, see `make venv`) and compared to the expected
payload. If zxingcpp is not installed the check is skipped (exit 0).
"""
import glob
import os
import sys
sys.dont_write_bytecode = True

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pbm2png import read_pbm  # noqa: E402


def main():
    out = sys.argv[1]
    try:
        import zxingcpp
    except ImportError:
        print('qr decode: SKIPPED (python module zxingcpp not available; run `make venv`)')
        return 0
    fails = 0
    files = sorted(glob.glob(os.path.join(out, '*.qr.txt')))
    for exp_path in files:
        expected = open(exp_path).read()
        w, h, px = read_pbm(exp_path[:-7] + '.pbm')
        scale = 4
        # grayscale, upscaled, with an extra dark border like the real panel
        rows = []
        for y in range(h * scale):
            rows.append(bytes(255 if px[y // scale][x // scale] else 0 for x in range(w * scale)))
        buf = memoryview(b''.join(rows)).cast('B', (h * scale, w * scale))
        res = zxingcpp.read_barcodes(buf, formats=zxingcpp.BarcodeFormat.QRCode)
        texts = [r.text for r in res]
        ok = expected in texts
        fails += not ok
        print('qr decode: %s %s' % ('OK  ' if ok else 'FAIL', os.path.basename(exp_path[:-7])),
              '' if ok else 'got %r' % texts)
    print('qr decode: %d images, %d failures' % (len(files), fails))
    return 1 if fails or not files else 0


if __name__ == '__main__':
    sys.exit(main())
