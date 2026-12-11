#!/usr/bin/env python3
"""Checks tools/pairing_code.py against the firmware's C derivation
(src/identity_derive.c, compiled for the host) and, when its dependencies are
installed, against the Matter SDK's own setup payload generator.

    python3 tests/host/identity/test_identity.py [path/to/modules/lib/matter]
"""

import ctypes
import hashlib
import importlib.util
import os
import random
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", ".."))

spec = importlib.util.spec_from_file_location("pairing_code", os.path.join(ROOT, "tools", "pairing_code.py"))
pc = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pc)


class Identity(ctypes.Structure):
    _fields_ = [("short_id", ctypes.c_char * 9), ("serial_number", ctypes.c_char * 17),
                ("discriminator", ctypes.c_uint16), ("passcode", ctypes.c_uint32),
                ("salt", ctypes.c_uint8 * 16)]


def main():
    checks = failures = 0

    def check(ok, what):
        nonlocal checks, failures
        checks += 1
        if not ok:
            failures += 1
            print("FAIL:", what)

    with tempfile.TemporaryDirectory() as tmp:
        lib_path = os.path.join(tmp, "identity.so")
        subprocess.check_call(["cc", "-shared", "-fPIC", "-Wall", "-Wextra", "-Werror", "-o", lib_path,
                               os.path.join(ROOT, "src", "identity_derive.c")])
        lib = ctypes.CDLL(lib_path)
        lib.ntw_identity_passcode_valid.restype = ctypes.c_bool
        lib.ntw_identity_passcode_valid.argtypes = [ctypes.c_uint32]

        rng = random.Random(1)
        ids = [(0, 0), (0xFFFFFFFF, 0xFFFFFFFF), (0x12345678, 0x9ABCDEF0)]
        ids += [(rng.getrandbits(32), rng.getrandbits(32)) for _ in range(20000)]
        for d0, d1 in ids:
            ident = pc.derive(d0, d1)
            digest = hashlib.sha256(pc.DOMAIN + d1.to_bytes(4, "big") + d0.to_bytes(4, "big")).digest()
            c_ident = Identity()
            lib.ntw_identity_derive(digest, ctypes.byref(c_ident))
            check(c_ident.short_id.decode() == ident["short_id"], "short id %x %x" % (d0, d1))
            check(c_ident.serial_number.decode() == ident["serial_number"], "serial %x %x" % (d0, d1))
            check(c_ident.discriminator == ident["discriminator"], "discriminator %x %x" % (d0, d1))
            check(c_ident.passcode == ident["passcode"], "passcode %x %x" % (d0, d1))
            check(bytes(c_ident.salt) == ident["salt"], "salt %x %x" % (d0, d1))
            check(pc.passcode_valid(ident["passcode"]), "passcode valid %x %x" % (d0, d1))

        for passcode in [0, 1, 11111111, 22222222, 88888888, 12345678, 87654321, 99999998, 99999999,
                         20202021, 0xFFFFFFFF] + [rng.getrandbits(27) for _ in range(5000)]:
            check(lib.ntw_identity_passcode_valid(passcode) == pc.passcode_valid(passcode), "valid %d" % passcode)

    # Known answers from the Matter specification / SDK documentation.
    check(pc.verhoeff("236") == "3", "verhoeff")
    check(pc.manual_code(0xF00, 20202021) == "34970112332", "manual code of the SDK test device")
    check(pc.qr_code(3840, 20202021, 0xFFF1, 0x8000, discovery=2) == "MT:Y.K9042C00KA0648G00",
          "QR code of the SDK test device")

    # Optional: compare with the SDK implementation.
    sdk = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "..", "modules", "lib", "matter")
    sdk_dir = os.path.join(sdk, "src", "setup_payload", "python")
    compared = 0
    try:
        sys.path.insert(0, sdk_dir)
        from SetupPayload import SetupPayload  # noqa: E402
    except Exception as exc:  # missing SDK or its python dependencies
        print("note: SDK comparison skipped (%s)" % exc)
    else:
        rng = random.Random(2)
        for _ in range(3000):
            disc, pin = rng.getrandbits(12), rng.randrange(1, 99999999)
            pid = rng.choice(list(pc.PRODUCT_IDS.values()))
            ref = SetupPayload(disc, pin, rendezvous=2, vid=pc.VENDOR_ID, pid=pid)
            check(ref.generate_qrcode() == pc.qr_code(disc, pin, pc.VENDOR_ID, pid), "sdk qr %d %d" % (disc, pin))
            check(ref.generate_manualcode() == pc.manual_code(disc, pin), "sdk manual %d %d" % (disc, pin))
            compared += 1

    print("%s: %d checks, %d failures (%d codes compared with the SDK)"
          % ("OK" if not failures else "FAILED", checks, failures, compared))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
