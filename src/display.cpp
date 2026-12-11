/*
 * OLED output, see display.h.
 */

#include "display.h"

#include <zephyr/device.h>
#include <zephyr/drivers/display.h>
#include <zephyr/logging/log.h>

#include <cstring>

LOG_MODULE_DECLARE(app, CONFIG_CHIP_APP_LOG_LEVEL);

namespace
{

const device *const sDevice = DEVICE_DT_GET(DT_CHOSEN(zephyr_display));

fb sFrame; /* what is being drawn */
fb sShown; /* what the display shows */
bool sShownValid;
bool sReady;
bool sPowered = true;

void Flush()
{
	if (!sReady || (sShownValid && memcmp(&sFrame, &sShown, sizeof(sFrame)) == 0)) {
		return;
	}

	const display_buffer_descriptor descriptor = {
		.buf_size = sizeof(sFrame.data),
		.width = FB_WIDTH,
		.height = FB_HEIGHT,
		.pitch = FB_WIDTH,
	};

	if (display_write(sDevice, 0, 0, &descriptor, sFrame.data) == 0) {
		sShown = sFrame;
		sShownValid = true;
	} else {
		/* Retry with the next frame, e.g. after an I2C glitch. */
		sShownValid = false;
	}
}

} /* namespace */

namespace Ntw::Display
{

bool Init()
{
	display_capabilities capabilities;

	if (!device_is_ready(sDevice)) {
		LOG_ERR("Display not found");
		return false;
	}

	display_get_capabilities(sDevice, &capabilities);
	if (capabilities.x_resolution != FB_WIDTH || capabilities.y_resolution != FB_HEIGHT ||
	    (capabilities.screen_info & SCREEN_INFO_MONO_VTILED) == 0 ||
	    (capabilities.screen_info & SCREEN_INFO_MONO_MSB_FIRST) != 0) {
		LOG_ERR("Unsupported display geometry");
		return false;
	}

	/* 1 = lit pixel */
	if (capabilities.current_pixel_format != PIXEL_FORMAT_MONO01 &&
	    display_set_pixel_format(sDevice, PIXEL_FORMAT_MONO01) != 0) {
		LOG_ERR("Cannot select the pixel format");
		return false;
	}

	display_set_contrast(sDevice, CONFIG_NTW_DISPLAY_CONTRAST);
	display_blanking_off(sDevice);
	sReady = true;
	return true;
}

void SetPower(bool on)
{
	if (!sReady || on == sPowered) {
		return;
	}
	if (on) {
		display_blanking_off(sDevice);
	} else {
		display_blanking_on(sDevice);
	}
	sPowered = on;
}

void ShowClock(const ui_clock_view &view)
{
	ui_draw_clock(&sFrame, &view);
	Flush();
}

void ShowPairing(const ui_pairing_view &view)
{
	ui_draw_pairing(&sFrame, &view);
	Flush();
}

void ShowMessage(const char *title, const char *line1, const char *line2, int progressPercent)
{
	ui_draw_message(&sFrame, title, line1, line2, progressPercent);
	Flush();
}

} /* namespace Ntw::Display */
