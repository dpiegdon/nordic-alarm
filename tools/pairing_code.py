#!/usr/bin/env python3
"""Compute the Matter pairing codes of an NTW board from its chip ID.

The firmware derives its identity (name, serial number, discriminator, setup
passcode) from the nRF52840's factory-programmed device ID, so the codes can
be computed without a display and before the board has ever booted.

Read the two FICR DEVICEID words over SWD, e.g.

    pyocd cmd -t nrf52840 -c "read32 0x10000060 8"
    nrfjprog --memrd 0x10000060 --n 8
    (gdb / Black Magic Probe)  x/2xw 0x10000060

and pass them in that order (DEVICEID[0], then DEVICEID[1]):

    tools/pairing_code.py 0x12345678 0x9abcdef0
    tools/pairing_code.py --sensor 0x12345678 0x9abcdef0

Only the Python standard library is needed. Anyone who knows the device ID
can compute the passcode - treat it like the label on a commercial device.
"""

import argparse
import hashlib
import sys

DOMAIN = b"matter-ntw identity v1\0"
VENDOR_ID = 0xFFF1
PRODUCT_IDS = {"full": 0x8011, "sensor": 0x8012}
DISCOVERY_BLE = 1 << 1
PASSCODE_MAX = 99999998

BASE38 = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ-."

VERHOEFF_D = [
    [0, 1, 2, 3, 4, 5, 6, 7, 8, 9], [1, 2, 3, 4, 0, 6, 7, 8, 9, 5],
    [2, 3, 4, 0, 1, 7, 8, 9, 5, 6], [3, 4, 0, 1, 2, 8, 9, 5, 6, 7],
    [4, 0, 1, 2, 3, 9, 5, 6, 7, 8], [5, 9, 8, 7, 6, 0, 4, 3, 2, 1],
    [6, 5, 9, 8, 7, 1, 0, 4, 3, 2], [7, 6, 5, 9, 8, 2, 1, 0, 4, 3],
    [8, 7, 6, 5, 9, 3, 2, 1, 0, 4], [9, 8, 7, 6, 5, 4, 3, 2, 1, 0],
]
VERHOEFF_P = [
    [0, 1, 2, 3, 4, 5, 6, 7, 8, 9], [1, 5, 7, 6, 2, 8, 3, 0, 9, 4],
    [5, 8, 0, 3, 7, 9, 6, 1, 4, 2], [8, 9, 1, 6, 0, 4, 3, 5, 2, 7],
    [9, 4, 5, 3, 1, 2, 6, 8, 7, 0], [4, 2, 8, 6, 5, 7, 3, 9, 0, 1],
    [2, 7, 9, 3, 8, 0, 6, 4, 1, 5], [7, 0, 4, 6, 9, 1, 3, 2, 5, 8],
]
VERHOEFF_INV = [0, 4, 3, 2, 1, 5, 6, 7, 8, 9]


def passcode_valid(passcode):
    if not 1 <= passcode <= PASSCODE_MAX:
        return False
    if passcode % 11111111 == 0:
        return False
    return passcode not in (12345678, 87654321)


def derive(deviceid0, deviceid1):
    """Mirror of src/identity.cpp + src/identity_derive.c."""
    device_id = deviceid1.to_bytes(4, "big") + deviceid0.to_bytes(4, "big")
    digest = hashlib.sha256(DOMAIN + device_id).digest()

    passcode = int.from_bytes(digest[12:16], "big") % PASSCODE_MAX + 1
    while not passcode_valid(passcode):
        passcode = passcode % PASSCODE_MAX + 1

    return {
        "short_id": "NTW-" + digest[0:2].hex().upper(),
        "serial_number": digest[2:10].hex().upper(),
        "discriminator": int.from_bytes(digest[10:12], "big") & 0x0FFF,
        "passcode": passcode,
        "salt": digest[16:32],
    }


def base38(data):
    out = ""
    for i in range(0, len(data), 3):
        chunk = data[i:i + 3]
        value = int.from_bytes(chunk, "little")
        for _ in range((2, 4, 5)[len(chunk) - 1]):
            out += BASE38[value % 38]
            value //= 38
    return out


def qr_code(discriminator, passcode, vendor_id, product_id, discovery=DISCOVERY_BLE):
    value = 0
    shift = 0
    for field, bits in ((0, 3), (vendor_id, 16), (product_id, 16), (0, 2),
                        (discovery, 8), (discriminator, 12), (passcode, 27), (0, 4)):
        value |= field << shift
        shift += bits
    return "MT:" + base38(value.to_bytes(shift // 8, "little"))


def verhoeff(digits):
    c = 0
    for i, ch in enumerate(reversed(digits)):
        c = VERHOEFF_D[c][VERHOEFF_P[(i + 1) % 8][int(ch)]]
    return str(VERHOEFF_INV[c])


def manual_code(discriminator, passcode):
    short = discriminator >> 8
    digits = "%01d%05d%04d" % (short >> 2, ((short & 3) << 14) | (passcode & 0x3FFF), passcode >> 14)
    return digits + verhoeff(digits)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("deviceid0", type=lambda s: int(s, 16), help="FICR DEVICEID[0] (0x10000060), hex")
    parser.add_argument("deviceid1", type=lambda s: int(s, 16), help="FICR DEVICEID[1] (0x10000064), hex")
    parser.add_argument("--sensor", action="store_true", help="board runs the ntw/nrf52840/sensor firmware")
    parser.add_argument("--raw", action="store_true", help="machine readable output for the tests")
    args = parser.parse_args()

    for word in (args.deviceid0, args.deviceid1):
        if not 0 <= word <= 0xFFFFFFFF:
            parser.error("device ID words are 32 bit")

    ident = derive(args.deviceid0, args.deviceid1)
    product_id = PRODUCT_IDS["sensor" if args.sensor else "full"]
    qr = qr_code(ident["discriminator"], ident["passcode"], VENDOR_ID, product_id)
    manual = manual_code(ident["discriminator"], ident["passcode"])

    if args.raw:
        print(ident["short_id"], ident["serial_number"], ident["discriminator"], ident["passcode"],
              ident["salt"].hex(), qr, manual)
        return 0

    print("Device name:    %s" % ident["short_id"])
    print("Serial number:  %s" % ident["serial_number"])
    print("Discriminator:  %d (0x%03X)" % (ident["discriminator"], ident["discriminator"]))
    print("Passcode:       %08d" % ident["passcode"])
    print("Manual code:    %s-%s-%s" % (manual[0:4], manual[4:7], manual[7:11]))
    print("QR payload:     %s" % qr)
    print("QR image:       https://project-chip.github.io/connectedhomeip/qrcode.html?data=%s"
          % qr.replace(":", "%3A"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
