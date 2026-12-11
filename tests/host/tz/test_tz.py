#!/usr/bin/env python3
"""Host test for src/tz_fallback.c: compare against Python's zoneinfo (Europe/Berlin)."""
import ctypes
import datetime
import pathlib
import subprocess
import sys
import tempfile
import zoneinfo

here = pathlib.Path(__file__).resolve().parent
src = here.parents[2] / "src" / "tz_fallback.c"

with tempfile.TemporaryDirectory() as tmp:
    lib_path = pathlib.Path(tmp) / "libtz.so"
    subprocess.run(["gcc", "-std=c11", "-Wall", "-Wextra", "-Wshadow", "-Werror", "-O1", "-shared", "-fPIC",
                    "-o", str(lib_path), str(src)], check=True)
    lib = ctypes.CDLL(str(lib_path))
    lib.ntw_tz_fallback_local.restype = ctypes.c_int64
    lib.ntw_tz_fallback_local.argtypes = [ctypes.c_int64, ctypes.c_int32, ctypes.c_bool]

    berlin = zoneinfo.ZoneInfo("Europe/Berlin")
    utc = datetime.timezone.utc
    checks = 0
    failures = 0

    def check(ts):
        global checks, failures
        want = datetime.datetime.fromtimestamp(ts, utc).astimezone(berlin).utcoffset().total_seconds()
        got = lib.ntw_tz_fallback_local(ts, 60, True) - ts
        checks += 1
        if want != got:
            failures += 1
            if failures < 10:
                print(f"FAIL ts={ts} {datetime.datetime.fromtimestamp(ts, utc)} want {want} got {got}")

    # every 6 hours from 1996 (current EU rule) to 2099, plus the seconds around every transition
    start = int(datetime.datetime(1996, 1, 1, tzinfo=utc).timestamp())
    end = int(datetime.datetime(2100, 1, 1, tzinfo=utc).timestamp())
    for ts in range(start, end, 6 * 3600):
        check(ts)
    for year in range(1996, 2100):
        for month in (3, 10):
            day = max(d for d in range(25, 32) if datetime.date(year, month, d).weekday() == 6)
            edge = int(datetime.datetime(year, month, day, 1, 0, 0, tzinfo=utc).timestamp())
            for delta in (-3601, -1, 0, 1, 3599, 3600):
                check(edge + delta)

    # fixed offset without DST
    for ts in (0, 1_700_000_000, 1_720_000_000):
        checks += 1
        if lib.ntw_tz_fallback_local(ts, -300, False) != ts - 300 * 60:
            failures += 1

    print(f"{'OK' if failures == 0 else 'FAILED'}: {checks} checks, {failures} failures")
    sys.exit(1 if failures else 0)
