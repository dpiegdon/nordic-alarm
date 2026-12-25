# Matter data model (ZAP) for NTW v1

The `.zap` files are **generated** - do not edit `src/zap_*/ntw.zap` by hand or
with `west zap-gui`; change the script or its fragments and regenerate.

| Path | What |
|------|------|
| `tools/zap/gen_zap.py` | writes `src/zap_<variant>/ntw.zap` for every variant (stdlib Python 3) |
| `tools/zap/fragments/*.json` | one ZAP endpoint type per file (root, temperature, humidity, LED, button, occupancy, tap, display mode, display brightness, LED brightness, press feedback, outdoor temperature) plus the file header |
| `tools/zap/extract_fragments.py` | one-off helper that created the fragments from the NCS / Matter SDK reference `.zap` files; documents every changed value. Not needed for normal regeneration |
| `src/zap_<variant>/ntw.matter`, `src/zap_<variant>/zap-generated/` | output of `west zap-generate`, checked in like in Nordic's samples |

Endpoint layout (contiguous IDs): 0 root, 1 temperature, 2 humidity,
3.. one On/Off Plug-in Unit per LED (a plain switch, so that controllers do
not treat the signal LEDs as room lighting; plus a Mode Select cluster for the
LED's pattern), then one Generic Switch per button; with
`"motion": True` followed by an Occupancy Sensor, a Generic Switch for taps
and two Mode Select endpoints for the display mode and brightness. Then two
Mode Select endpoints for the LED brightness and the button press feedback,
and with `"display": True` a Temperature Controlled Cabinet whose Temperature
Control cluster holds the outdoor temperature (a number that the controller
writes).

## Regenerate

From the repository root, after `./bootstrap.sh` and `. ./env.sh`:

```sh
python3 tools/zap/gen_zap.py                  # all variants (or: gen_zap.py full)
west zap-generate -z src/zap_full/ntw.zap
west zap-generate -z src/zap_sensor/ntw.zap
```

`python3 tools/zap/gen_zap.py --check` exits 1 if a checked-in `.zap` is stale.
Do not pass `--full` to `west zap-generate`; it is only needed for custom
clusters. `zap-generate` prints ZAP "compliance" warnings; the expected ones are
listed below - anything else is new.

The `.zap` files reference the Matter SDK as `../../deps/modules/lib/matter`,
which is where `bootstrap.sh` puts it.

Formatting of the generated C++ depends on the `clang-format` found in `PATH`
and on the nearest `.clang-format` above `src/zap_*`; content does not.

## Change the number of LEDs / buttons / add a variant

Edit `VARIANTS` at the top of `gen_zap.py`:

```python
VARIANTS = {
    "full":   {"leds": 6, "buttons": 6, "motion": True,  "display": True,  "zap": "src/zap_full/ntw.zap"},
    "sensor": {"leds": 1, "buttons": 1, "motion": False, "display": False, "zap": "src/zap_sensor/ntw.zap"},
}
```

then regenerate as above. Every endpoint gets its own ZAP endpoint type on
purpose: with a shared endpoint type the bundled zap-cli computes
`MATTER_DM_<CLUSTER>_CLUSTER_SERVER_ENDPOINT_COUNT` per endpoint *type*
(e.g. On/Off = 1 for 6 LEDs), which undersizes the cluster servers.

## Expected zap-generate compliance warnings

* Basic Information `ConfigurationVersion`, Thread Network Diagnostics
  `ExtAddress`/`Rloc16`: provisional attributes, not enabled in any NCS sample
  (light_bulb emits the same warnings).
* On/Off Light: no Groups/Scenes, no Lighting feature (status LEDs, by design).
* Humidity Sensor and Generic Switch endpoints: no Identify cluster (by design).
