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
	bool temp_valid;            /* indoor; false: show "--.-°" */
	int16_t temp_centi_c;       /* 0.01 degC, may be negative */
	bool out_valid;             /* outdoor, sent by the controller; false: no outdoor
				     * value, humidity is shown in its place */
	int16_t out_centi_c;        /* 0.01 degC; drawn without a unit sign, so it can
				     * carry any number */
	bool hum_valid;
	uint16_t hum_centi_pct;     /* 0.01 %RH */
	enum ui_net_state net;
	int8_t shift_x, shift_y;    /* burn-in protection: shift_x is ignored (the bottom
				     * row uses the full width), shift_y -1..+1 (clamped) */
};

/*
 * Clock screen: big HH:MM (colon lit on even seconds), below it the indoor
 * temperature (left), the humidity (centred) and the outdoor temperature
 * (right, number only). While the device is not online the outdoor value
 * would be stale, so the network indicator is drawn in its place (animated
 * bars when connecting, "!" box when unpaired).
 * Without an outdoor value the humidity is shown on the right, and the
 * network indicator (when not online) between the two values.
 * Both temperatures have one decimal; it is dropped below -10 only if the
 * humidity would not fit otherwise.
 * Out of range values are clamped: hour/minute shown as "--:--" if
 * hour > 23 or minute > 59, temperatures to -99.9..99.9, humidity 0..99
 * (0..100 without an outdoor value).
 */
void ui_draw_clock(struct fb *fb, const struct ui_clock_view *v);

struct ui_boot_view {
	const char *name;       /* device name (Matter NodeLabel, UTF-8, <= 32 bytes
				 * read); NULL or "": none */
	const char *device_id;  /* short board ID, e.g. "NTW-A1B2"; may be NULL */
	const char *version;    /* firmware version, e.g. "0.5.2+4fe8727-dirty-debug";
				 * may be NULL */
};

/*
 * Start-up screen: identifies the board for a few seconds after power-up.
 * Headline is the name (medium font, small font if too wide, truncated with
 * ".." if still too wide) with the device_id below it; without a name the
 * device_id is the headline. The version follows on one or two lines.
 */
void ui_draw_boot(struct fb *fb, const struct ui_boot_view *v);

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
