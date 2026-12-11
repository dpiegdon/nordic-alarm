#!/usr/bin/env python3
"""Checks src/humidity_correct.c (compiled for the host) against an
independent calculation via dew point.

    python3 tests/host/humidity/test_humidity.py
"""

import ctypes
import math
import os
import subprocess
import sys
import tempfile

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", ".."))


def reference(rh, t_sensor, t_room):
    """RH at t_room for air that has rh at t_sensor, via the dew point."""
    b, c = 17.62, 243.12
    gamma = math.log(rh / 100.0) + b * t_sensor / (c + t_sensor)
    dew = c * gamma / (b - gamma)
    return 100.0 * math.exp(b * dew / (c + dew) - b * t_room / (c + t_room))


def main():
    checks = failures = 0

    def check(ok, what):
        nonlocal checks, failures
        checks += 1
        if not ok:
            failures += 1
            print("FAIL:", what)

    with tempfile.TemporaryDirectory() as tmp:
        lib_path = os.path.join(tmp, "humidity.so")
        subprocess.check_call(["cc", "-shared", "-fPIC", "-Wall", "-Wextra", "-Werror", "-o", lib_path,
                               os.path.join(ROOT, "src", "humidity_correct.c"), "-lm"])
        lib = ctypes.CDLL(lib_path)
        f = lib.ntw_humidity_correct
        f.restype = ctypes.c_int32
        f.argtypes = [ctypes.c_int32] * 3

        # no temperature correction: unchanged, but clamped
        for rh in (0, 1, 4750, 10000):
            check(f(rh, 2345, 2345) == rh, "identity %d" % rh)
        check(f(-5, 2000, 2000) == 0 and f(12000, 2000, 2000) == 10000, "clamp without correction")

        # known value: 47.5 % at 23.5 C is about 59.6 % at 19.8 C
        check(abs(f(4750, 2350, 1980) - 5958) <= 15, "desk example: %d" % f(4750, 2350, 1980))

        for t_sensor in range(-2000, 6001, 250):
            for offset in (-1500, -700, -370, -100, -1, 1, 250, 800):
                t_room = t_sensor + offset
                for rh in range(100, 10001, 450):
                    got = f(rh, t_sensor, t_room)
                    want = min(100.0, reference(rh / 100.0, t_sensor / 100.0, t_room / 100.0))
                    check(0 <= got <= 10000, "range")
                    check(abs(got - want * 100.0) <= 1.0, "rh=%d ts=%d tr=%d: %d vs %.2f"
                          % (rh, t_sensor, t_room, got, want * 100))
                    # cooler room -> higher relative humidity, and the other way round
                    check((got >= rh) if offset < 0 else (got <= rh), "direction")
        check(f(0, 2500, 2000) == 0, "zero stays zero")
        check(f(9000, 3000, 2000) == 10000, "saturates at 100 %")

    print("%s: %d checks, %d failures" % ("OK" if not failures else "FAILED", checks, failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
