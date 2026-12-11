#!/usr/bin/env python3
"""One-off helper that (re)creates tools/zap/fragments/*.json from the reference
.zap files of the nRF Connect SDK / Matter SDK checkout in the west workspace.

You do NOT need this to regenerate ntw.zap -- gen_zap.py only reads the checked-in
fragments. This script documents where every JSON block came from and exactly
which values were changed, and lets the fragments be refreshed after an SDK
update (review the resulting diff of tools/zap/fragments/ before committing).

The SDK is expected in deps/ of this repository (see bootstrap.sh).
Python 3 standard library only.
"""

import copy
import json
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
WS = REPO / "deps"
FRAG = HERE / "fragments"

REF_TEMPLATE = WS / "nrf/samples/matter/template/src/default_zap/template.zap"
REF_LIGHT_BULB = WS / "nrf/samples/matter/light_bulb/src/default_zap/light_bulb.zap"
REF_WEATHER = WS / "nrf/applications/matter_weather_station/src/default_zap/weather-station.zap"
REF_ALL_CLUSTERS = WS / "modules/lib/matter/examples/all-clusters-app/all-clusters-common/all-clusters-app.zap"
REF_CHEF_SWITCH = WS / "modules/lib/matter/examples/chef/devices/rootnode_genericswitch_2dfff6e516.zap"
REF_CHEF_OCCUPANCY = WS / "modules/lib/matter/examples/chef/devices/rootnode_occupancysensor_iHyVgifZuo.zap"

PROFILE_ID = 259  # 0x0103, Matter


def load(path):
    with open(path, encoding="utf-8") as f:
        return json.load(f)


def endpoint_type(zap, name):
    for et in zap["endpointTypes"]:
        if et["name"] == name:
            return et
    sys.exit(f"endpoint type {name!r} not found")


def cluster(et, name, side="server"):
    for c in et["clusters"]:
        if c["name"] == name and c["side"] == side:
            return copy.deepcopy(c)
    sys.exit(f"cluster {name!r}/{side} not found in endpoint type {et['name']!r}")


def attr(c, name):
    for a in c["attributes"]:
        if a["name"] == name:
            return a
    sys.exit(f"attribute {name!r} not found in cluster {c['name']!r}")


def keep_attrs(c, names):
    have = [a["name"] for a in c["attributes"]]
    missing = [n for n in names if n not in have]
    if missing:
        sys.exit(f"{c['name']}: attributes missing in reference: {missing}")
    c["attributes"] = [a for a in c["attributes"] if a["name"] in names]


def keep_commands(c, names):
    have = [x["name"] for x in c.get("commands", [])]
    missing = [n for n in names if n not in have]
    if missing:
        sys.exit(f"{c['name']}: commands missing in reference: {missing}")
    c["commands"] = [x for x in c["commands"] if x["name"] in names]


def keep_events(c, names):
    have = [x["name"] for x in c.get("events", [])]
    missing = [n for n in names if n not in have]
    if missing:
        sys.exit(f"{c['name']}: events missing in reference: {missing}")
    c["events"] = [x for x in c["events"] if x["name"] in names]


def set_ram(c, name, value):
    a = attr(c, name)
    a["storageOption"] = "RAM"
    a["defaultValue"] = value


def device_type_header(name, code, version):
    """Single device type endpoint header, same keys/order as ZAP writes them."""
    ref = {"code": code, "profileId": PROFILE_ID, "label": name, "name": name, "deviceTypeOrder": 0}
    return {
        "name": name,
        "deviceTypeRef": dict(ref),
        "deviceTypes": [dict(ref)],
        "deviceVersions": [version],
        "deviceIdentifiers": [code],
        "deviceTypeName": name,
        "deviceTypeCode": code,
        "deviceTypeProfileId": PROFILE_ID,
    }


def write(name, obj):
    FRAG.mkdir(exist_ok=True)
    with open(FRAG / name, "w", encoding="utf-8", newline="\n") as f:
        f.write(json.dumps(obj, indent=2, ensure_ascii=False) + "\n")
    print(f"wrote {FRAG / name}")


def main():
    template = load(REF_TEMPLATE)
    light_bulb = load(REF_LIGHT_BULB)
    weather = load(REF_WEATHER)
    all_clusters = load(REF_ALL_CLUSTERS)
    chef_switch = load(REF_CHEF_SWITCH)

    # ---- file header (everything except endpointTypes/endpoints) -------------
    header = {k: copy.deepcopy(v) for k, v in template.items() if k not in ("endpointTypes", "endpoints")}
    for p in header["package"]:
        # gen_zap.py replaces @MATTER_SDK@ by the path relative to the output .zap
        p["path"] = "@MATTER_SDK@/" + p["path"].split("modules/lib/matter/", 1)[1]
    write("file_header.json", header)

    # ---- endpoint 0: root node -------------------------------------------------
    t_root = endpoint_type(template, "MA-rootdevice")
    root = device_type_header("MA-rootdevice", 0x0016, 4)  # Root Node rev 4 (template.zap, data_model/1.5)
    clusters = []
    for c in t_root["clusters"]:
        if c["name"].startswith("OTA Software Update"):
            continue  # no OTA on this board (no secondary slot)
        clusters.append(copy.deepcopy(c))

    # Thread Network Diagnostics exactly as light_bulb has it.
    tnd = cluster(endpoint_type(light_bulb, "MA-rootdevice"), "Thread Network Diagnostics")

    # Time Synchronization from all-clusters-app, reduced to the TZ feature only.
    ts = cluster(endpoint_type(all_clusters, "MA-rootdevice"), "Time Synchronization")
    keep_attrs(ts, ["UTCTime", "Granularity", "TimeSource", "TimeZone", "DSTOffset", "LocalTime",
                    "TimeZoneDatabase", "TimeZoneListMaxSize", "DSTOffsetListMaxSize",
                    "GeneratedCommandList", "AcceptedCommandList", "AttributeList",
                    "FeatureMap", "ClusterRevision"])
    keep_commands(ts, ["SetUTCTime", "SetTimeZone", "SetTimeZoneResponse", "SetDSTOffset"])
    keep_events(ts, ["DSTTableEmpty", "DSTStatus", "TimeZoneStatus", "TimeFailure"])
    attr(ts, "FeatureMap")["defaultValue"] = "1"          # TZ only (all-clusters: 0x0B)
    attr(ts, "TimeZoneDatabase")["defaultValue"] = "2"    # None: no tz database on the device (all-clusters: 0)
    assert attr(ts, "ClusterRevision")["defaultValue"] == "2"

    # keep clusters ordered by cluster id, as ZAP does
    clusters += [tnd, ts]
    clusters.sort(key=lambda c: (c["code"], c["side"]))
    root["clusters"] = clusters
    write("ep_root.json", root)

    # ---- descriptor of a non-root endpoint (light_bulb endpoint 1) -----------
    lb_ep = endpoint_type(light_bulb, "MA-dimmablelight")
    descriptor = cluster(lb_ep, "Descriptor")

    # ---- endpoint 1: temperature sensor (weather station endpoint 1) ---------
    w_temp = endpoint_type(weather, "MA-tempsensor")
    temp = device_type_header("MA-tempsensor", 0x0302, 3)  # rev 3 per data_model/1.5 (weather station: 2)
    tm = cluster(w_temp, "Temperature Measurement")
    attr(tm, "MaxMeasuredValue")["defaultValue"] = "12500"  # Si7020: -40..125 C
    assert attr(tm, "MinMeasuredValue")["defaultValue"] == "-4000"
    assert attr(tm, "MeasuredValue")["defaultValue"] is None
    # Identify: the weather station has it on this endpoint, but with the Identify command
    # only; use light_bulb's block (Identify + TriggerEffect), which the Temperature Sensor
    # device type requires (ZAP compliance check). Identify is code-driven, all External.
    temp["clusters"] = [cluster(lb_ep, "Identify"), cluster(w_temp, "Descriptor"), tm]
    write("ep_temperature.json", temp)

    # ---- endpoint 2: humidity sensor (weather station endpoint 2, no Identify)
    w_hum = endpoint_type(weather, "MA-humiditysensor")
    hum = device_type_header("MA-humiditysensor", 0x0307, 2)
    rh = cluster(w_hum, "Relative Humidity Measurement")
    assert attr(rh, "MinMeasuredValue")["defaultValue"] == "0"
    assert attr(rh, "MaxMeasuredValue")["defaultValue"] == "10000"
    assert attr(rh, "MeasuredValue")["defaultValue"] is None
    hum["clusters"] = [cluster(w_hum, "Descriptor"), rh]
    write("ep_humidity.json", hum)

    # ---- LED: On/Off Light, lean (light_bulb endpoint 1) ----------------------
    led = device_type_header("MA-onofflight", 0x0100, 3)  # rev 3 per data_model/1.5
    identify = cluster(lb_ep, "Identify")  # Identify + TriggerEffect, code-driven (External)
    onoff = cluster(lb_ep, "On/Off")
    keep_commands(onoff, ["Off", "On", "Toggle"])
    keep_attrs(onoff, ["OnOff", "GeneratedCommandList", "AcceptedCommandList", "AttributeList",
                       "FeatureMap", "ClusterRevision"])
    set_ram(onoff, "OnOff", "0x00")             # light_bulb: NVM
    attr(onoff, "FeatureMap")["defaultValue"] = "0"  # no Lighting feature (light_bulb: 1)
    assert attr(onoff, "ClusterRevision")["defaultValue"] == "6"
    led["clusters"] = [identify, onoff, copy.deepcopy(descriptor)]
    write("ep_led.json", led)

    # ---- button: Generic Switch ---------------------------------------------
    btn = device_type_header("MA-genericswitch", 0x000F, 3)  # rev 3 per data_model/1.5
    sw = cluster(endpoint_type(chef_switch, "Anonymous Endpoint Type"), "Switch")
    ac_sw = None
    for et in all_clusters["endpointTypes"]:
        for c in et["clusters"]:
            if c["name"] == "Switch" and any(a["name"] == "MultiPressMax" for a in c["attributes"]):
                ac_sw = c
                break
        if ac_sw:
            break
    mpm = copy.deepcopy(attr(ac_sw, "MultiPressMax"))
    mpm.update({"minInterval": 1, "maxInterval": 65534})  # same reporting defaults as the chef block
    idx = [a["name"] for a in sw["attributes"]].index("CurrentPosition") + 1
    sw["attributes"].insert(idx, mpm)
    set_ram(sw, "NumberOfPositions", "2")
    set_ram(sw, "CurrentPosition", "0")
    set_ram(sw, "MultiPressMax", "3")
    attr(sw, "FeatureMap")["defaultValue"] = "0x1E"  # MS | MSR | MSL | MSM
    assert attr(sw, "ClusterRevision")["defaultValue"] == "2"
    ev_tmpl = sw["events"][0]
    names = {5: "MultiPressOngoing", 6: "MultiPressComplete"}
    for code, name in names.items():
        if not any(e["name"] == name for e in sw["events"]):
            e = dict(ev_tmpl)
            e.update({"name": name, "code": code})
            sw["events"].append(e)
    keep_events(sw, ["InitialPress", "LongPress", "ShortRelease", "LongRelease",
                     "MultiPressOngoing", "MultiPressComplete"])
    btn["clusters"] = [copy.deepcopy(descriptor), sw]
    write("ep_button.json", btn)

    # ---- tap sensor: Generic Switch without long press, double tap at most ----
    tap = device_type_header("MA-genericswitch", 0x000F, 3)
    tap_sw = copy.deepcopy(sw)
    set_ram(tap_sw, "MultiPressMax", "2")
    attr(tap_sw, "FeatureMap")["defaultValue"] = "0x16"  # MS | MSR | MSM
    keep_events(tap_sw, ["InitialPress", "ShortRelease", "MultiPressOngoing", "MultiPressComplete"])
    tap["clusters"] = [copy.deepcopy(descriptor), tap_sw]
    write("ep_tap.json", tap)

    # ---- motion: Occupancy Sensor (chef occupancy sensor endpoint 1) -----------
    occ = device_type_header("MA-occupancysensor", 0x0107, 4)  # rev 4 per data_model/1.5
    os_cluster = cluster(endpoint_type(load(REF_CHEF_OCCUPANCY), "Anonymous Endpoint Type"), "Occupancy Sensing")
    keep_attrs(os_cluster, ["Occupancy", "OccupancySensorType", "OccupancySensorTypeBitmap",
                            "GeneratedCommandList", "AcceptedCommandList", "AttributeList",
                            "FeatureMap", "ClusterRevision"])
    assert attr(os_cluster, "Occupancy")["storageOption"] == "RAM"
    assert attr(os_cluster, "FeatureMap")["storageOption"] == "External"  # from the cluster's Instance
    occ["clusters"] = [copy.deepcopy(descriptor), os_cluster]
    write("ep_occupancy.json", occ)

    # ---- setting switch: On/Off Plug-in Unit that survives a restart ----------
    plug = device_type_header("MA-onoffpluginunit", 0x010A, 4)  # rev 4 per data_model/1.5
    plug_onoff = copy.deepcopy(onoff)
    a = attr(plug_onoff, "OnOff")
    a["storageOption"] = "NVM"  # as light_bulb has it
    a["defaultValue"] = "0x00"
    plug["clusters"] = [plug_onoff, copy.deepcopy(descriptor)]
    write("ep_setting.json", plug)


if __name__ == "__main__":
    main()
