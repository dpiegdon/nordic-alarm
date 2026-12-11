/*
 * The LEDs inside the buttons.
 *
 * Each LED shows, in order of priority:
 *   1. the device-wide alert (factory-reset warning), on all LEDs
 *   2. Matter "identify" blinking of its endpoint (the system LED also
 *      blinks for the sensor endpoint, which has no LED of its own)
 *   3. the pairing hint (system LED only, boards without a display)
 *   4. its Matter On/Off state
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

bool Init();

/** Matter On/Off state of one LED. */
void SetOn(size_t led, bool on);

/** Matter identify of one LED endpoint. */
void SetIdentify(size_t led, bool active);

/** Lights the LED for a moment, on top of its normal state. */
void Pulse(size_t led, uint32_t ms);

/** Matter identify of the device as such: blinks the system LED. */
void SetDeviceIdentify(bool active);

/** Short flash every two seconds on the system LED: "ready to pair". */
void SetPairingHint(bool active);

void SetAlert(Alert alert);

} /* namespace Ntw::Leds */
