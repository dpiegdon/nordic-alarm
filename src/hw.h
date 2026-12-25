/*
 * Board description shared by the application modules: which LEDs and
 * buttons exist (taken from the devicetree of the selected board variant)
 * and which Matter endpoint each of them is.
 *
 * Endpoint layout (must match the .zap file of the variant):
 *   0                root node
 *   1                temperature sensor
 *   2                humidity sensor
 *   3 ...            one On/Off Plug-in Unit per LED, in devicetree order
 *   3 + LEDs ...     one Generic Switch per button, in devicetree order
 * and, on boards with the motion sensor, after the buttons:
 *   + 0              motion (Occupancy Sensor)
 *   + 1              tap (Generic Switch, momentary)
 *   + 2              display mode: off / on / sleep (Mode Select)
 *   + 3              display brightness (Mode Select)
 * and last, on all boards:
 *   + 0              brightness of the LEDs (Mode Select)
 *   + 1              setting "button press feedback" (Mode Select: off / on)
 * and on boards with a display:
 *   + 2              outdoor temperature, written by the controller
 *                    (Temperature Control)
 */

#pragma once

#include <zephyr/devicetree.h>

#include <cstddef>
#include <cstdint>

#define NTW_LEDS_NODE DT_PATH(leds)
#define NTW_BUTTONS_NODE DT_PATH(buttons)

namespace Ntw
{

constexpr size_t kLedCount = DT_CHILD_NUM_STATUS_OKAY(NTW_LEDS_NODE);
constexpr size_t kButtonCount = DT_CHILD_NUM_STATUS_OKAY(NTW_BUTTONS_NODE);

/* The OK button and its LED double as the device's own controls:
 * long hold = pairing / factory reset, LED = status when there is no display. */
constexpr size_t kSystemLed = DT_NODE_CHILD_IDX(DT_ALIAS(sys_led));
constexpr size_t kSystemButton = DT_NODE_CHILD_IDX(DT_ALIAS(sys_button));

constexpr uint16_t kEndpointTemperature = 1;
constexpr uint16_t kEndpointHumidity = 2;
constexpr uint16_t kEndpointFirstLed = 3;
constexpr uint16_t kEndpointFirstButton = kEndpointFirstLed + kLedCount;
constexpr uint16_t kEndpointAfterButtons = kEndpointFirstButton + kButtonCount;
#ifdef CONFIG_NTW_MOTION
constexpr uint16_t kEndpointMotion = kEndpointAfterButtons;
constexpr uint16_t kEndpointTap = kEndpointAfterButtons + 1;
constexpr uint16_t kEndpointDisplayMode = kEndpointAfterButtons + 2;
constexpr uint16_t kEndpointDisplayBrightness = kEndpointAfterButtons + 3;
constexpr uint16_t kEndpointAfterMotion = kEndpointAfterButtons + 4;
#else
constexpr uint16_t kEndpointAfterMotion = kEndpointAfterButtons;
#endif
constexpr uint16_t kEndpointLedBrightness = kEndpointAfterMotion;
constexpr uint16_t kEndpointPressFeedback = kEndpointAfterMotion + 1;
#ifdef CONFIG_NTW_DISPLAY
/* A temperature that the controller writes and the display shows. */
constexpr uint16_t kEndpointOutdoorTemperature = kEndpointAfterMotion + 2;
constexpr uint16_t kEndpointCount = kEndpointAfterMotion + 3;
#else
constexpr uint16_t kEndpointCount = kEndpointAfterMotion + 2;
#endif

constexpr uint16_t LedEndpoint(size_t led)
{
	return static_cast<uint16_t>(kEndpointFirstLed + led);
}

constexpr uint16_t ButtonEndpoint(size_t button)
{
	return static_cast<uint16_t>(kEndpointFirstButton + button);
}

constexpr bool IsLedEndpoint(uint16_t endpoint)
{
	return endpoint >= kEndpointFirstLed && endpoint < kEndpointFirstButton;
}

} /* namespace Ntw */
