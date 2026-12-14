/*
 * The LEDs inside the buttons.
 *
 * Each LED shows, in order of priority:
 *   1. the device-wide alert (factory-reset warning), on all LEDs
 *   2. Matter "identify" blinking of its endpoint (the system LED also
 *      blinks for the sensor endpoint, which has no LED of its own)
 *   3. the pairing hint (system LED only, boards without a display)
 *   4. its Matter On/Off state; while on, it shows its mode (steady, blink,
 *      fade or heartbeat)
 *
 * All functions may be called from any thread.
 */

#pragma once

#include <cstddef>
#include <cstdint>

namespace Ntw::Leds
{

enum class Alert {
	None,
	/** Fast blink on all LEDs: factory reset is about to happen. */
	ResetWarning,
	/** All LEDs steadily on: factory reset in progress. */
	Resetting,
};

/* The values are the mode numbers of the Matter endpoints. */
enum class Mode : uint8_t { Constant = 0, Blink = 1, Fade = 2, Heartbeat = 3 };

bool Init();

/** Matter On/Off state of one LED. */
void SetOn(size_t led, bool on);

/** Brightness of all LEDs: 0 = low, 1 = medium, 2 = full (the default).
 * Alerts and identify blinking are always shown at full brightness. */
void SetBrightness(uint8_t level);

/** What one LED does while it is on. */
void SetMode(size_t led, Mode mode);

/** Matter identify of one LED endpoint. */
void SetIdentify(size_t led, bool active);

/** Flashes the LED for a moment: lit if it is off, dark if it is on. */
void Pulse(size_t led, uint32_t ms);

/** Matter identify of the device as such: blinks the system LED. */
void SetDeviceIdentify(bool active);

/** Short flash every two seconds on the system LED: "ready to pair". */
void SetPairingHint(bool active);

void SetAlert(Alert alert);

} /* namespace Ntw::Leds */
