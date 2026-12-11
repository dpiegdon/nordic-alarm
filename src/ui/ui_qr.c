/* SPDX-License-Identifier: MIT */
#include "ui_qr.h"

#include <stddef.h>
#include <stdint.h>

#include "../third_party/qrcodegen/qrcodegen.h"

#define QR_BUF_LEN qrcodegen_BUFFER_LEN_FOR_VERSION(UI_QR_MAX_VERSION)

/*
 * Static rather than on the stack (2 x 212 bytes): drawing is not
 * re-entrant anyway since it renders into a caller-owned framebuffer that
 * is pushed to a single display.
 */
static uint8_t qr_code[QR_BUF_LEN];
static uint8_t qr_temp[QR_BUF_LEN];

static int bounded_len(const char *s, int max)
{
	int n = 0;

	while (n <= max && s[n] != '\0') {
		n++;
	}
	return n;
}

/* Largest integer scale for a symbol of version v in a box of box pixels. */
static int scale_for(int version, int box)
{
	return box / (4 * version + 17 + 2 * UI_QR_MIN_QUIET);
}

static int max_version_for_scale(int scale, int box)
{
	int v = 0;

	while (v < UI_QR_MAX_VERSION && scale_for(v + 1, box) >= scale) {
		v++;
	}
	return v;
}

static bool encode(const char *payload, int box, int *ecl_used)
{
	static const enum qrcodegen_Ecc order[] = { qrcodegen_Ecc_MEDIUM, qrcodegen_Ecc_LOW };
	int top = scale_for(1, box);

	/* try each scale from the largest down; within a scale prefer M, then L */
	for (int scale = top; scale >= 1; scale--) {
		int vmax = max_version_for_scale(scale, box);

		if (vmax < 1) {
			continue;
		}
		for (size_t i = 0; i < sizeof(order) / sizeof(order[0]); i++) {
			if (qrcodegen_encodeText(payload, qr_temp, qr_code, order[i],
						 1, vmax, qrcodegen_Mask_AUTO, true)) {
				*ecl_used = (int)order[i];
				return true;
			}
		}
	}
	return false;
}

bool ui_qr_draw(struct fb *fb, const char *payload, int x, int y, int box,
		struct ui_qr_info *info)
{
	int size, scale, ox, oy, ecl = 0, len;

	if (payload == NULL || box <= 0 || box > 4 * FB_WIDTH) {
		return false;
	}
	len = bounded_len(payload, UI_QR_MAX_PAYLOAD);
	if (len == 0 || len > UI_QR_MAX_PAYLOAD) {
		return false;
	}
	if (!encode(payload, box, &ecl)) {
		return false;
	}

	size = qrcodegen_getSize(qr_code);
	scale = box / (size + 2 * UI_QR_MIN_QUIET);
	if (scale < 1) {
		return false;
	}
	ox = x + (box - size * scale) / 2;
	oy = y + (box - size * scale) / 2;

	fb_fill_rect(fb, x, y, box, box, true);
	for (int my = 0; my < size; my++) {
		for (int mx = 0; mx < size; mx++) {
			if (qrcodegen_getModule(qr_code, mx, my)) {
				fb_fill_rect(fb, ox + mx * scale, oy + my * scale,
					     scale, scale, false);
			}
		}
	}

	if (info != NULL) {
		info->version = (size - 17) / 4;
		info->size = size;
		info->scale = scale;
		info->ecl = ecl;   /* requested level; boosting may raise it */
		info->x = ox;
		info->y = oy;
	}
	return true;
}
