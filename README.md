matter-ntw
==========

Matter-over-Thread firmware for the "NTW v1" board (nRF52840 / E73 module,
SSD1306 display, Si7020 temperature/humidity sensor, six buttons with LEDs).
Schematics and layout are in `hardware/`.

In Home Assistant the board shows up as one device with

 * a temperature and a humidity sensor,
 * one switch per LED ("Signal LED 1..6", status LEDs) and a drop-down for
   what it does while on: constant, blink, fade or heartbeat,
 * one event entity per button (triggers for automations),
 * two drop-down settings for the display: mode (off / on / sleep after
   30 s) and brightness (low / medium / full),
 * a number "Temperature setpoint": a value that Home Assistant writes and
   the display shows, e.g. the outdoor temperature,
 * with the MPU9250 motion sensor fitted: a motion sensor and a tap sensor
   (tap on the case).

The display shows the time (large) and below it the temperature (left), the
humidity (middle) and a number that Home Assistant writes, e.g. the outdoor
temperature (right). Without such a number it shows temperature and
humidity only. While the board has no connection, a network indicator is
shown in place of that number. For the first 5 s after power-up the display shows the device
name, the board's `NTW-XXXX` and the firmware version. While the device is
unpaired it shows the pairing QR code and the manual pairing code instead.

Two build variants:

| Board target           | Hardware assumed                                  | Matter endpoints |
|------------------------|---------------------------------------------------|------------------|
| `ntw/nrf52840`         | everything; the MPU9250 is detected at start      | 22 (20 without MPU9250) |
| `ntw/nrf52840/sensor`  | Si7020, OK button, OK LED. No display             | 7  |


Status
------

Running on four boards as sensors in Home Assistant. What is still unchecked is listed
under "Not yet verified on hardware".

The Matter server must accept development certificates, or commissioning
fails at the attestation step (matterjs-server: its test-net DCL option).


Building
--------

The firmware is built on nRF Connect SDK v3.4.3 (Zephyr). Everything needed
is downloaded into this repository, in directories git ignores:

    git clone --recursive <this repository> matter-ntw
    cd matter-ntw
    ./bootstrap.sh          # once; about 6 GB, needs x86-64 Linux

    . ./env.sh              # in every new shell
    west build -b ntw/nrf52840        --sysbuild -d build/full   .
    west build -b ntw/nrf52840/sensor --sysbuild -d build/sensor .

The images are `build/full/matter-ntw/zephyr/zephyr.hex` and
`build/sensor/matter-ntw/zephyr/zephyr.hex` (about 783 kB of the 992 kB
available).

Before flashing, build from scratch (`west build -p always ...`) whenever
`VERSION` or the git commit has changed. The version a build reports is
fixed when its directory is configured, and an incremental build does not
rebuild the Matter library that holds it. `tools/flash.sh` refuses a build
that reports another version than the current source would.

### Debug build

For trying out changes on a board on the desk. It is the same firmware
with a USB serial port on J4 (close JP1 so the chip sees VBUS) that carries
the log output and a shell:

    west build -b ntw/nrf52840 --sysbuild -d build/debug-full . -- \
        -Dmatter-ntw_EXTRA_CONF_FILE=debug/debug.conf \
        -Dmatter-ntw_EXTRA_DTC_OVERLAY_FILE=debug/debug.overlay
    tools/flash.sh debug-full

The board shows up as a USB device with its short ID as product name
(`lsusb -v -d 1209:0001`) and as a serial port, e.g. `/dev/ttyACM0`. While
the board is unpaired, the USB serial number is its manual pairing code;
afterwards it is the board's serial number.

| Command | Use |
|---------|-----|
| `matter onboardingcodes`, `matter config`, `matter device factoryreset` | pairing codes, reset |
| `ot state`, `ot neighbor table`, `ot counters mac`, `ot ping ...` | OpenThread's command line |
| `kernel thread list`, `kernel thread stacks` | threads and how much of their stacks they used |
| `kernel uptime`, `kernel reboot`, `device list`, `hwinfo reset_cause` | |

Do not leave it on a board in use: the shell asks for no password, and
`ot dataset active` prints the Thread network key. The UART header is
silent in this build, and what is logged before a terminal opens the port
is lost. It reports its version with the suffix `-debug`, e.g.
`0.6.0+1a2b3c4-debug`, and uses about 878 kB of flash. The USB IDs are pid.codes' test IDs.

The release build has neither the shell nor USB.

| Directory | Content | Created by |
|-----------|---------|------------|
| `deps/`   | SDK sources, compiler (`deps/toolchain`), gn (`deps/tools`) | `bootstrap.sh` |
| `.venv/`  | Python environment with west | `bootstrap.sh` |
| `.west/`  | west configuration | `bootstrap.sh` |
| `build/`  | build output | `west build` |

All four can be deleted at any time and recreated. The SDK version is pinned
in `west.yml`. After changing it, run `./bootstrap.sh` again. The repository
is its own west workspace, which `west init` cannot set up, so use the script.

### Flashing

There is no bootloader and no over-the-air update (the board has no external
flash for a second image), so firmware goes in over SWD:

    west flash -d build/full                        # J-Link (default runner)
    west flash -d build/full -r blackmagicprobe
    west flash -d build/full -r pyocd

With a J-Link, `tools/flash.sh [full|sensor] [-ip <address>]` flashes the
build and prints the board's name and pairing codes in one go.

Flashing with a chip erase also erases the pairing. A normal `west flash`
keeps the settings area (last 32 kB of flash).

### Useful options (`prj.conf` or `-DCONFIG_...=...`)

| Option | Default | Meaning |
|--------|---------|---------|
| `CONFIG_NTW_SENSOR_INTERVAL_S` | 10 | sampling interval |
| `CONFIG_NTW_DISPLAY_CONTRAST` | 56 | 0..255, brightness setting "medium" |
| `CONFIG_NTW_BUTTON_LONG_PRESS_MS` | 800 | hold time for a long press |
| `CONFIG_NTW_BUTTON_MULTI_PRESS_WINDOW_MS` | 350 | max. pause inside a double/triple press |
| `CONFIG_NTW_FACTORY_RESET_S` | 5 | hold time at power-up, see "Factory reset" |
| `CONFIG_NTW_TZ_FALLBACK_OFFSET_MIN`, `CONFIG_NTW_TZ_FALLBACK_EU_DST` | 60, y | time zone used until the controller sets one |

If the display is upside down, add `segment-remap;` and `com-invdir;` to the
`oled` node in `boards/dpiegdon/ntw/ntw_common.dtsi`.


Pairing
-------

Requirements: a Thread border router (e.g. the `openthread/otbr` container
with the Thread USB dongle) known to Home Assistant, and a phone with the
Home Assistant app, because commissioning starts over Bluetooth LE.

An unpaired device advertises for 60 minutes after power-up. To restart
that, switch its power off and on. In the Home Assistant app: *Settings → Devices & services →
Add device → Add Matter device*, then scan the QR code or type the manual code.

Where to get the code:

 * **Display:** shown while unpaired.
 * **Serial console** (UART, TX on P0.10, 115200 8N1): logged at boot as
   `Pairing: NTW-XXXX  manual code ...  QR MT:...`.
 * **USB, debug build only:** the USB serial number of an unpaired board.
 * **From the chip ID, e.g. while flashing:** every board derives its name,
   serial number, discriminator and passcode from the nRF52840's factory
   device ID. Read the two words at `0x10000060` over SWD and feed them to the
   script:

       pyocd cmd -t nrf52840 -c "read32 0x10000060 8"
       nrfjprog --memrd 0x10000060 --n 8
       (gdb, Black Magic Probe)  x/2xw 0x10000060

       tools/pairing_code.py 0x12345678 0x9abcdef0            # full variant
       tools/pairing_code.py --sensor 0x12345678 0x9abcdef0   # sensor variant

   It prints name, serial number, manual code and QR payload. The code is
   fixed for the life of the chip, so it can go on a label.

The sensor variant flashes its LED briefly every two seconds while it waits
for pairing.

### Several boards

Each board has its own name `NTW-XXXX` (also its Bluetooth name while
pairing), serial number and pairing code, and Matter gives every node its own
ID, so any number can share a network. The name you give the device in Home
Assistant is not written back to the device. The start-up screen shows the
Matter *NodeLabel* if a controller has set it (`tools/set_name.py`), and
always `NTW-XXXX`.

### Factory reset

To put a paired device back into pairing mode, hold OK **while powering it
on** and keep it held for 5 s (display progress bar, fast blinking OK LED).
The device then erases its pairing and reboots. Releasing earlier cancels.
OK cannot reset the device during normal operation. Removing the device in
Home Assistant has the same effect as the reset.

The pairing uses the Matter SDK's development certificates and test vendor
ID 0xFFF1. Home Assistant accepts those. Apple/Google/Amazon ecosystems
mostly do not.


Using it in Home Assistant
--------------------------

| Endpoint (full) | Endpoint (sensor) | What |
|-----------------|-------------------|------|
| 1 | 1 | temperature |
| 2 | 2 | humidity |
| 3..8 | 3 | LEDs 1..6 (sensor variant: the one LED) |
| 9..14 | 4 | buttons 1..6 (sensor variant: the one button) |
| 15 | – | motion (occupancy sensor) |
| 16 | – | taps (event entity) |
| 17 | – | setting: display mode (drop-down) |
| 18 | – | setting: display brightness (drop-down) |
| 19 | 5 | setting: LED brightness (drop-down) |
| 20 | 6 | setting: button press feedback (drop-down) |
| 21 | – | outdoor temperature, written by Home Assistant (number) |

Buttons and their LEDs are numbered. The names printed on the PCB are not
used towards Home Assistant:

| Number | PCB marking | | Number | PCB marking |
|--------|-------------|-|--------|-------------|
| 1 | LEFT | | 4 | RIGHT |
| 2 | UP   | | 5 | OK (also the system button) |
| 3 | DOWN | | 6 | CANCEL |

Each endpoint carries a label that Home Assistant puts behind the entity
name: "Switch (Signal LED 1)" .. "(Signal LED 6)", "Button (1)" .. "Button (6)",
"Button (Tap)", "Occupancy (Motion)". The two display settings are named
"Display" and "Display brightness". Home
Assistant only does this for the test vendor ID with product ID 0x8000,
which is why both variants use that product ID.

Each button is an *event* entity with the event types `multi_press_1`
(single press), `multi_press_2`, `multi_press_3`, `long_press` and
`long_release`. Example automation trigger: entity state change of
`event.ntw_button_3`, with condition `attributes.event_type == multi_press_1`.
A single press is reported once the double-press window (350 ms) has passed.

The LEDs are plain on/off switches and stay off after a power cycle until
switched again. Each also has a drop-down "Signal LED n mode" that says
what the LED does while it is switched on, remembered across restarts:

| Mode | |
|------|-|
| Constant | steadily lit (the default) |
| Blink | 1 Hz, half on, half off |
| Fade | brightens and dims over 3 s, never quite dark |
| Heartbeat | two quick beats every 1.2 s |

One more drop-down, "Signal LED brightness" (low / medium / full, default
full), dims all LEDs, for example at night. The setting "Button press
feedback" (a drop-down with off / on, so that Home Assistant lists it under
configuration; on by default) makes a button's own LED flash for a moment when
the button is pressed: lit if the LED is off, dark if it is on.

LEDs in the same mode move in step. The patterns are made on the board
(hardware PWM), so an automation only switches the LED on and off. The OK LED is also used for pairing/reset indication, which
takes priority while active. Buttons do not drive their LEDs locally. That
is left to automations.

### Motion sensor

Boards with the MPU9250 on J7 offer two more entities. Use the ones you
want per device and disable the others in Home Assistant. Boards without the
chip do not show them.

 * **Motion** (binary sensor): on when the board is moved, bumped or its
   surface vibrates, and for 30 s after the last motion.
 * **Tap** (event entity): `initial_press` for a tap or knock on the case,
   at most one every 0.5 s. There is no double tap. A tap also counts as
   motion. Jolts from pressing a button are not taps, and neither is
   picking the board up.

### Display settings

Two drop-down lists (Mode Select endpoints), both remembered across
restarts and reset by a factory reset:

 * **Display**: "Off", "On" or "Sleep after 30 s". In sleep mode the
   display goes dark 30 s after the last tap or key press and comes back
   with the next one, which also protects the OLED from burn-in. Until a
   mode is chosen, boards with a working motion sensor sleep and the
   others stay on (without the sensor only a key press wakes the display).
   The pairing screen follows the same rule: tap the board or press a key
   to see the code. The factory reset screens are always shown.
 * **Display brightness**: "Low", "Medium" (default) or "Full".

### Outdoor temperature

The number entity "Temperature setpoint" (a Temperature Control cluster)
takes -100 .. 99.9 in steps of 0.01. Home Assistant treats it as a
temperature in °C, but the display shows it as a plain number without a
unit, so it can carry anything: to one decimal, and without the decimal at
-10 and below. The value -100 stands for "no value": the display then shows
only temperature and humidity. The board does not store the value, so after
a restart the entity is back at -100 until Home Assistant writes again. An
automation that copies a sensor:

```yaml
triggers:
  - trigger: state
    entity_id: sensor.outdoor_temperature
  - trigger: state            # the board is back after a power cut
    entity_id: number.ntw_temperature_setpoint_outdoor
    from: unavailable
conditions:
  - condition: numeric_state
    entity_id: sensor.outdoor_temperature
    above: -100
    below: 100
actions:
  - action: number.set_value
    target:
      entity_id: number.ntw_temperature_setpoint_outdoor
    data:
      value: "{{ states('sensor.outdoor_temperature') | float }}"
```

Thresholds and times are build options (`CONFIG_NTW_MOTION_THRESHOLD_MG`,
`CONFIG_NTW_MOTION_HOLD_S`, `CONFIG_NTW_TAP_THRESHOLD_MG`,
`CONFIG_NTW_MOTION_COOLDOWN_MS`, `CONFIG_NTW_DISPLAY_SLEEP_S`).
`CONFIG_NTW_MOTION_LED_FEEDBACK=y` builds a test firmware that shows what
was recognised on the LEDs.

### Signal strength

The board measures every 30 s (`CONFIG_NTW_RSSI_INTERVAL_S`) how well it
hears the Thread network: its parent's signal as an end device, the
strongest neighbour's as a router. Matter has no attribute for this that
controllers show, so the value is published as the RSSI of the Wi-Fi
diagnostics cluster. In Home Assistant it is the diagnostic sensor "Signal
strength", which is disabled by default.

### Firmware version

The number is set in the file `VERSION`. What a board reports to Home
Assistant (device page, "Firmware") also says which source it was built
from; `tools/version.sh` prints it:

| Reported | Built from |
|----------|------------|
| `0.6.0+0` | the commit tagged `v0.6.0`, nothing changed: a release |
| `0.6.0+1a2b3c4` | any other commit |
| `0.6.0+1a2b3c4-dirty` | that commit with uncommitted changes |
| `...-debug` | the debug build of any of these |

So a release is tagged first and built afterwards. The start-up log also
names the git commit.

### Time

The device has no battery-backed clock. It shows `--:--` until a controller
sets the time through the Matter Time Synchronization cluster.

 * `python-matter-server` (the classic Home Assistant Matter add-on/container)
   does **not** do that.
 * Its successor `matterjs-server` does, with `--enable-time-sync`: UTC, time
   zone and DST, again on every reconnect and every 24 h.

Until a time zone has been set the firmware uses CET/CEST.


Layout of the sources
---------------------

    bootstrap.sh, env.sh   build environment setup
    boards/dpiegdon/ntw/   board definition, pin assignment (both variants)
    src/                   application
    src/buttons/           debounce + press detection (portable C)
    src/motion/            motion + tap detection (portable C)
    src/ui/                display rendering (portable C), own 5x7 font
    src/third_party/       QR code generator (Nayuki, MIT)
    src/zap_full/, src/zap_sensor/   Matter data model, generated
    tools/zap/             generator for the data model, see its README
    tools/pairing_code.py  pairing code from chip ID
    tests/host/            tests that run on the PC

Host tests:

    make -C tests/host/buttons test
    make -C tests/host/ui test          # `make images` renders the screens to PNG
    python3 tests/host/tz/test_tz.py
    python3 tests/host/identity/test_identity.py
    make -C tests/host/motion test

The buttons have 10 nF hardware debouncing. The firmware adds a 10 ms
software debounce on top.

The earlier FreeRTOS firmware for this board is in the history of this
repository (branch `alarm`).


Not yet verified on hardware
----------------------------

Checked with firmware 0.3.0: pairing by QR code, all buttons and LEDs and
their numbering, entity names, motion, tap, display sleep, time, signal
strength and the power-on factory reset. Checked with 0.4.1: display mode
and brightness, a firmware update keeping the pairing (Home Assistant
picked up the changed entities by itself), and naming with
`tools/set_name.py`. Still open:

 * RAM/stack head-room under load. The build uses 69 % of RAM statically.
 * The sensor variant: it builds, but has never run on a board.


Thread radio for a border router (optional)
-------------------------------------------

A board can also serve as the Thread radio (radio co-processor, RCP) of an
OpenThread border router, connected with its USB port. This is Nordic's
co-processor sample with the two files in `rcp/`:

    west build -b ntw/nrf52840 --sysbuild -d build/rcp \
        deps/nrf/samples/openthread/coprocessor -- \
        -DBOARD_ROOT=$PWD \
        -DEXTRA_CONF_FILE=$PWD/rcp/ntw.conf \
        -DEXTRA_DTC_OVERLAY_FILE=$PWD/rcp/ntw.overlay

Flash `build/rcp/coprocessor/zephyr/zephyr.hex` with J-Link (`loadfile`).
The board then shows up as a USB serial device "NTW Thread Co-Processor"
(`/dev/ttyACM*`); give that to the border router as
`spinel+hdlc+uart:///dev/ttyACM0`. Display, LEDs and buttons are unused.

Works with the `openthread/border-router` container.
