#!/usr/bin/env python3
"""Generate the Matter data model files (src/zap_<variant>/ntw.zap) for all
hardware variants of the NTW v1 board.

Edit VARIANTS below to change the number of LEDs / buttons, then run

    python3 tools/zap/gen_zap.py

and regenerate the C++ code with `west zap-generate` (see tools/zap/README.md).

The endpoint layout is contiguous:
    0                 Root Node (+ Time Synchronization, Thread Network Diagnostics)
    1                 Temperature Sensor
    2                 Humidity Sensor
    3 .. 3+L-1        On/Off Light, one per LED
    3+L .. 3+L+B-1    Generic Switch, one per button

The JSON for every endpoint type lives in tools/zap/fragments/ (lifted from
Nordic / Matter SDK reference .zap files, see extract_fragments.py).

Every endpoint gets its own endpointTypes entry (LEDs/buttons are copies of the
same fragment). Sharing one endpoint type between several endpoints is valid
ZAP, but the zap-cli bundled with this SDK then counts clusters per endpoint
*type* in gen_config.h (e.g. MATTER_DM_ON_OFF_CLUSTER_SERVER_ENDPOINT_COUNT = 1
for 6 LED endpoints), which undersizes the cluster servers' per-endpoint state.
endpoint_config.h is identical either way, so there is nothing to gain.

Output is deterministic: same fragments + same VARIANTS -> byte-identical .zap.
Python 3 standard library only.
"""

import argparse
import json
import posixpath
import sys
from pathlib import Path

# --------------------------------------------------------------------------
# Declarative description of the variants. Paths are relative to the repo root.
# --------------------------------------------------------------------------
VARIANTS = {
    "full": {"leds": 6, "buttons": 6, "motion": True, "display": True, "zap": "src/zap_full/ntw.zap"},
    "sensor": {"leds": 1, "buttons": 1, "motion": False, "display": False, "zap": "src/zap_sensor/ntw.zap"},
}

# Matter SDK location relative to the repository root. The repository is expected
# is its own west workspace, with the SDK in deps/ (see bootstrap.sh).
MATTER_SDK_FROM_REPO = "deps/modules/lib/matter"

PROFILE_ID = 259  # 0x0103
HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
FRAGMENTS = HERE / "fragments"


def load_fragment(name):
    with open(FRAGMENTS / name, encoding="utf-8") as f:
        return json.load(f)


def matter_sdk_relative_to(zap_rel_path):
    """Lexical path from the directory of the .zap file to the Matter SDK, e.g.
    src/zap_full/ntw.zap -> ../../deps/modules/lib/matter. Independent of where
    the repository is checked out and of its directory name."""
    zap_dir = posixpath.dirname(zap_rel_path)
    return posixpath.relpath(MATTER_SDK_FROM_REPO, zap_dir or ".")


def build(variant):
    cfg = VARIANTS[variant]
    leds, buttons = cfg["leds"], cfg["buttons"]
    if leds < 0 or buttons < 0:
        sys.exit("number of LEDs/buttons must be >= 0")

    # (fragment, number of endpoints, endpoint type name suffix) in endpoint ID order
    layout = [("ep_root.json", 1, None), ("ep_temperature.json", 1, None),
              ("ep_humidity.json", 1, None),
              ("ep_led.json", leds, "led"), ("ep_button.json", buttons, "button")]
    if cfg.get("motion"):
        # motion sensor, tap sensor, display mode and brightness (src/hw.h)
        layout += [("ep_occupancy.json", 1, "motion"), ("ep_tap.json", 1, "tap"),
                   ("ep_display_mode.json", 1, "displaymode"),
                   ("ep_display_brightness.json", 1, "displaybrightness")]
    # settings of the LEDs, last so that they do not move the other endpoints
    layout += [("ep_led_brightness.json", 1, "ledbrightness"),
               ("ep_press_feedback.json", 1, "pressfeedback")]
    if cfg.get("display"):
        # a temperature that the controller writes, for the display
        layout += [("ep_outdoor_temperature.json", 1, "outdoor")]

    doc = load_fragment("file_header.json")
    sdk = matter_sdk_relative_to(cfg["zap"])
    for p in doc["package"]:
        p["path"] = p["path"].replace("@MATTER_SDK@", sdk)

    endpoint_types = []
    endpoints = []
    next_endpoint_id = 0
    for frag_name, count, suffix in layout:
        frag = load_fragment(frag_name)
        for n in range(count):
            type_index = len(endpoint_types)
            name = frag["name"] if suffix is None else f"{frag['name']}-{suffix}{n + 1}"
            # "@N@" in a fragment is the number of the endpoint within its kind
            numbered = json.loads(json.dumps(frag).replace("@N@", str(n + 1)))
            endpoint_types.append({"id": type_index + 1, **numbered, "name": name})
            endpoints.append({
                "endpointTypeName": name,
                "endpointTypeIndex": type_index,
                "profileId": PROFILE_ID,
                "endpointId": next_endpoint_id,
                "networkId": 0,
                "parentEndpointIdentifier": None,
            })
            next_endpoint_id += 1

    names = [et["name"] for et in endpoint_types]
    if len(set(names)) != len(names):
        sys.exit(f"duplicate endpoint type names: {names}")

    doc["endpointTypes"] = endpoint_types
    doc["endpoints"] = endpoints
    return json.dumps(doc, indent=2, ensure_ascii=False) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("variants", nargs="*", metavar="VARIANT",
                        help=f"variants to generate: {', '.join(sorted(VARIANTS))} (default: all)")
    parser.add_argument("--check", action="store_true",
                        help="do not write, exit 1 if a .zap file is not up to date")
    args = parser.parse_args()

    unknown = [v for v in args.variants if v not in VARIANTS]
    if unknown:
        parser.error(f"unknown variant(s): {', '.join(unknown)}")

    stale = False
    for variant in args.variants or sorted(VARIANTS):
        out = REPO / VARIANTS[variant]["zap"]
        text = build(variant)
        current = out.read_text(encoding="utf-8") if out.exists() else None
        if args.check:
            if current != text:
                print(f"{out.relative_to(REPO)}: out of date")
                stale = True
            continue
        if current == text:
            print(f"{out.relative_to(REPO)}: unchanged")
            continue
        out.parent.mkdir(parents=True, exist_ok=True)
        with open(out, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
        print(f"{out.relative_to(REPO)}: written")
    return 1 if stale else 0


if __name__ == "__main__":
    sys.exit(main())
