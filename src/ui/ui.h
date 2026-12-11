/* SPDX-License-Identifier: MIT */
/*
 * Screen rendering for the 128x64 SSD1306 OLED.
 *
 * Every ui_draw_*() call clears the framebuffer and renders a complete
 * screen. Pure computation: no hardware access, no allocation, no floats.
 * Not re-entrant (the pairing screen uses static QR scratch buffers).
 */
#ifndef UI_UI_H_
#define UI_UI_H_

#include <stdbool.h>
#include <stdint.h>

#include "fb.h"

#ifdef __cplusplus
extern "C" {
#endif

enum ui_net_state {
	UI_NET_UNPAIRED,
	UI_NET_CONNECTING,
	UI_NET_ONLINE,
};

struct ui_clock_view {
	bool time_valid;            /* false: show "--:--" */
	uint8_t hour, minute, second;
	bool temp_valid;            /* false: show "--.-" */
	int16_t temp_centi_c;       /* 0.01 degC, may be negative */
	bool hum_valid;
	uint16_t hum_centi_pct;     /* 0.01 %RH */
	enum ui_net_state net;
	int8_t shift_x, shift_y;    /* burn-in protection, -2..+2 (clamped) */
	const char *name;           /* device name (Matter NodeLabel, <= 32 bytes
				     * read), NULL or "": none. Shown in the small
				     * font on a top line, truncated with ".." */
};

/*
 * Clock screen: big HH:MM (colon lit on even seconds), temperature and
 * humidity below, small network indicator between them (nothing when
 * online, animated dots when connecting, "!" box when unpaired).
 * With a name the digits get 10 px shorter to make room for the name row
 * and the network indicator moves to the top right corner.
 * Out of range values are clamped: hour/minute shown as "--:--" if
 * hour > 23 or minute > 59, temperature to -99.9..99.9, humidity 0..100.
 */
void ui_draw_clock(struct fb *fb, const struct ui_clock_view *v);

struct ui_pairing_view {
	const char *qr_payload;     /* Matter QR text, e.g. "MT:Y.K9042C00KA0648G00" */
	const char *manual_code;    /* decimal digits, normally 11, may be 21 */
	const char *device_id;      /* short board ID shown as caption, e.g.
				     * "NTW-A1B2" (<= 12 chars), NULL: "Pair code" */
};

/*
 * Pairing screen: QR code (dark modules on a lit 64x64 square) on the left,
 * manual pairing code on the right with device_id (or "Pair code") as
 * caption above it. Without a usable QR payload only the
 * manual code is drawn, centred.
 */
void ui_draw_pairing(struct fb *fb, const struct ui_pairing_view *v);

/*
 * Generic message screen: boot, errors, factory-reset countdown.
 * Any string may be NULL. progress_pct < 0: no bar, else 0..100 bar
 * (values above 100 are clamped).
 */
void ui_draw_message(struct fb *fb, const char *title, const char *line1,
		     const char *line2, int progress_pct);

#ifdef __cplusplus
}
#endif

#endif /* UI_UI_H_ */
