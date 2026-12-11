matter-ntw
==========

Matter-over-Thread firmware for the "NTW v1" board (nRF52840 / E73 module,
SSD1306 display, Si7020 temperature/humidity sensor, six buttons with LEDs).
Schematics and layout are in `hardware/`.

In Home Assistant the board shows up as one device with

 * a temperature and a humidity sensor,
 * one switchable light per LED (status LEDs),
 * one event entity per button (triggers for automations).

The display shows the time (large), temperature and humidity (small), the
device name and the network state. While the device is unpaired it shows the
pairing QR code and the manual pairing code instead.

Two build variants:

| Board target           | Hardware assumed                                  | Matter endpoints |
|------------------------|---------------------------------------------------|------------------|
| `ntw/nrf52840`         | everything except the MPU9250                     | 15 |
| `ntw/nrf52840/sensor`  | Si7020, OK button, OK LED. No display             | 5  |


Status
------

Both variants build, and the hardware-independent parts (button state
machine, display rendering incl. QR decoding, time zone fallback, pairing code
derivation) have host tests. **Nothing has been run on a board yet.** Things
to check on first power-up are listed under "Not yet verified on hardware".


Building
--------

The firmware is a west application on nRF Connect SDK v3.4.3. This repository
is the west manifest, so it has to sit directly inside the workspace:

    mkdir ncs && cd ncs
    git clone <this repository> matter-ntw
    west init -l matter-ntw
    west update --narrow -o=--depth=1
    pip install -r zephyr/scripts/requirements-base.txt \
                -r nrf/scripts/requirements-build.txt \
                -r modules/lib/matter/scripts/setup/requirements.build.txt \
                -r modules/lib/matter/scripts/setup/requirements.nrfconnect.txt

Also needed: the Zephyr SDK (arm-zephyr-eabi toolchain), `ninja`, and `gn` in
the version the Matter SDK pins (see `modules/lib/matter/scripts/setup/`;
newer gn releases reject the SDK's build files).

    west build -b ntw/nrf52840        --sysbuild -d build-full   matter-ntw
    west build -b ntw/nrf52840/sensor --sysbuild -d build-sensor matter-ntw

The image is `build-*/matter-ntw/zephyr/zephyr.hex` (about 770 kB of the
992 kB available).

### Flashing

There is no bootloader and no over-the-air update (the board has no external
flash for a second image), so firmware goes in over SWD:

    west flash -d build-full                        # J-Link (default runner)
    west flash -d build-full -r blackmagicprobe
    west flash -d build-full -r pyocd

Flashing with a chip erase also erases the pairing. A normal `west flash`
keeps the settings area (last 32 kB of flash).

### Useful options (`prj.conf` or `-DCONFIG_...=...`)

| Option | Default | Meaning |
|--------|---------|---------|
| `CONFIG_NTW_TEMPERATURE_OFFSET_CENTI` | 0 | added to the temperature, 1/100 °C. The LDO next to the sensor warms it, expect to need a negative value |
| `CONFIG_NTW_HUMIDITY_OFFSET_CENTI` | 0 | same for humidity, 1/100 % |
| `CONFIG_NTW_SENSOR_INTERVAL_S` | 10 | sampling interval |
| `CONFIG_NTW_DISPLAY_CONTRAST` | 96 | 0..255 |
| `CONFIG_NTW_DISPLAY_SHOW_NAME` | y | show the device name on the clock screen |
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
Assistant is not written back to the device. The display shows the Matter
*NodeLabel* if a controller sets it, otherwise `NTW-XXXX`.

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
| 3..8 | 3 | LEDs: Up, Down, Left, Right, OK, Cancel (sensor variant: OK) |
| 9..14 | 4 | buttons in the same order |

Home Assistant numbers the entities instead of naming them. Rename them once
by the order above.

Each button is an *event* entity with the event types `multi_press_1`
(single press), `multi_press_2`, `multi_press_3`, `long_press` and
`long_release`. Example automation trigger: entity state change of
`event.ntw_button_3`, with condition `attributes.event_type == multi_press_1`.
A single press is reported once the double-press window (350 ms) has passed.

The LEDs are plain on/off lights and stay off after a power cycle until
switched again. The OK LED is also used for pairing/reset indication, which
takes priority while active. Buttons do not drive their LEDs locally. That
is left to automations.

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

    boards/dpiegdon/ntw/   board definition, pin assignment (both variants)
    src/                   application
    src/buttons/           debounce + press detection (portable C)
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

The buttons have 10 nF hardware debouncing. The firmware adds a 10 ms
software debounce on top.

The files in the repository root from the earlier FreeRTOS firmware
(`alarm.cpp`, `Makefile`, the submodules, ...) are not used by this firmware.


Not yet verified on hardware
----------------------------

 * Anything at runtime: boot, Thread join, commissioning, sensor readings.
 * Display orientation and whether the QR code scans from the real panel
   (it decodes from the rendered image in the host test).
 * LED polarity (taken as active high) and button mapping, from the netlist.
 * The temperature offset.
 * RAM/stack head-room under load. The build uses 68 % of RAM statically.
