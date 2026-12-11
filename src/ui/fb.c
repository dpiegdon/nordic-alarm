/* SPDX-License-Identifier: MIT */
#include "fb.h"

#include <stddef.h>
#include <string.h>

void fb_clear(struct fb *fb)
{
	memset(fb->data, 0, sizeof(fb->data));
}

void fb_set_pixel(struct fb *fb, int x, int y, bool on)
{
	uint8_t *p;

	if (x < 0 || y < 0 || x >= FB_WIDTH || y >= FB_HEIGHT) {
		return;
	}
	p = &fb->data[(y >> 3) * FB_WIDTH + x];
	if (on) {
		*p |= (uint8_t)(1u << (y & 7));
	} else {
		*p &= (uint8_t)~(1u << (y & 7));
	}
}

bool fb_get_pixel(const struct fb *fb, int x, int y)
{
	if (x < 0 || y < 0 || x >= FB_WIDTH || y >= FB_HEIGHT) {
		return false;
	}
	return (fb->data[(y >> 3) * FB_WIDTH + x] >> (y & 7)) & 1u;
}

/* Clip the half-open span [*a, *a + len) to [0, max); false if empty. */
static bool clip_span(int *a, int len, int max, int *out_len)
{
	/* 64 bit math so that a + len cannot overflow */
	int64_t lo = *a;
	int64_t hi = (int64_t)*a + len;

	if (len <= 0) {
		return false;
	}
	if (lo < 0) {
		lo = 0;
	}
	if (hi > max) {
		hi = max;
	}
	if (lo >= hi) {
		return false;
	}
	*a = (int)lo;
	*out_len = (int)(hi - lo);
	return true;
}

void fb_fill_rect(struct fb *fb, int x, int y, int w, int h, bool on)
{
	int cw, ch;

	if (!clip_span(&x, w, FB_WIDTH, &cw) || !clip_span(&y, h, FB_HEIGHT, &ch)) {
		return;
	}

	/* walk the affected pages, building one bit mask per page */
	for (int page = y >> 3; page <= (y + ch - 1) >> 3; page++) {
		int top = page * 8;
		int from = y > top ? y - top : 0;
		int to = (y + ch) < top + 8 ? (y + ch) - top : 8;
		uint8_t mask = (uint8_t)(((1u << to) - 1u) & ~((1u << from) - 1u));
		uint8_t *row = &fb->data[page * FB_WIDTH + x];

		for (int i = 0; i < cw; i++) {
			if (on) {
				row[i] |= mask;
			} else {
				row[i] &= (uint8_t)~mask;
			}
		}
	}
}

void fb_hline(struct fb *fb, int x, int y, int w, bool on)
{
	fb_fill_rect(fb, x, y, w, 1, on);
}

void fb_vline(struct fb *fb, int x, int y, int h, bool on)
{
	fb_fill_rect(fb, x, y, 1, h, on);
}

void fb_rect(struct fb *fb, int x, int y, int w, int h, bool on)
{
	if (w <= 0 || h <= 0) {
		return;
	}
	fb_hline(fb, x, y, w, on);
	fb_vline(fb, x, y, h, on);
	/* (int64) guards against overflow of x + w - 1 for absurd inputs */
	if ((int64_t)x + w - 1 < FB_WIDTH) {
		fb_vline(fb, x + w - 1, y, h, on);
	}
	if ((int64_t)y + h - 1 < FB_HEIGHT) {
		fb_hline(fb, x, y + h - 1, w, on);
	}
}

void fb_blit_rows(struct fb *fb, int x, int y, const uint8_t *bits, int w, int h, bool on)
{
	int stride = (w + 7) / 8;

	if (bits == NULL || w <= 0 || h <= 0) {
		return;
	}
	for (int r = 0; r < h; r++) {
		int64_t py = (int64_t)y + r;

		if (py < 0 || py >= FB_HEIGHT) {
			continue;
		}
		for (int c = 0; c < w; c++) {
			int64_t px = (int64_t)x + c;

			if (px < 0 || px >= FB_WIDTH) {
				continue;
			}
			if (bits[r * stride + c / 8] & (0x80u >> (c & 7))) {
				fb_set_pixel(fb, (int)px, (int)py, on);
			}
		}
	}
}

unsigned int fb_count_lit(const struct fb *fb)
{
	unsigned int n = 0;

	for (unsigned int i = 0; i < sizeof(fb->data); i++) {
		uint8_t b = fb->data[i];

		while (b) {
			b &= (uint8_t)(b - 1u);
			n++;
		}
	}
	return n;
}
