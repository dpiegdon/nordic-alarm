/* SPDX-License-Identifier: MIT */
/*
 * Seven-segment digits with 45 degree bevelled segment ends and a one
 * pixel diagonal gap between neighbouring segments.
 *
 *    aaa
 *   f   b
 *    ggg
 *   e   c
 *    ddd
 */
#include "seg7.h"

#include <stdint.h>

enum { SA = 1, SB = 2, SC = 4, SD = 8, SE = 16, SF = 32, SG = 64 };

static const uint8_t seg_map[10] = {
	SA | SB | SC | SD | SE | SF,            /* 0 */
	SB | SC,                                /* 1 */
	SA | SB | SG | SE | SD,                 /* 2 */
	SA | SB | SG | SC | SD,                 /* 3 */
	SF | SG | SB | SC,                      /* 4 */
	SA | SF | SG | SC | SD,                 /* 5 */
	SA | SF | SG | SE | SC | SD,            /* 6 (with top bar) */
	SA | SB | SC,                           /* 7 */
	SA | SB | SC | SD | SE | SF | SG,       /* 8 */
	SA | SB | SC | SD | SF | SG,            /* 9 (with tail) */
};

static int iabs(int v)
{
	return v < 0 ? -v : v;
}

/*
 * Horizontal segment centred on row yc between the column centres x0 < x1:
 * row yc + d covers x0 + |d| + 1 .. x1 - |d| - 1.
 */
static void hseg(struct fb *fb, int x0, int x1, int yc, int half)
{
	for (int d = -half; d <= half; d++) {
		int a = x0 + iabs(d) + 1, b = x1 - iabs(d) - 1;

		if (b >= a) {
			fb_hline(fb, a, yc + d, b - a + 1, true);
		}
	}
}

static void vseg(struct fb *fb, int xc, int y0, int y1, int half)
{
	for (int d = -half; d <= half; d++) {
		int a = y0 + iabs(d) + 1, b = y1 - iabs(d) - 1;

		if (b >= a) {
			fb_vline(fb, xc + d, a, b - a + 1, true);
		}
	}
}

void seg7_draw(struct fb *fb, int x, int y, const struct seg7_style *st, char c)
{
	int half = st->t / 2;
	int xl = x + half, xr = x + st->w - 1 - half;
	int yt = y + half, yb = y + st->h - 1 - half;
	int ym = y + (st->h - 1) / 2;
	uint8_t m;

	if (c == '-') {
		m = SG;
	} else if (c >= '0' && c <= '9') {
		m = seg_map[c - '0'];
	} else {
		return;
	}

	if (m & SA) {
		hseg(fb, xl, xr, yt, half);
	}
	if (m & SG) {
		hseg(fb, xl, xr, ym, half);
	}
	if (m & SD) {
		hseg(fb, xl, xr, yb, half);
	}
	if (m & SF) {
		vseg(fb, xl, yt, ym, half);
	}
	if (m & SB) {
		vseg(fb, xr, yt, ym, half);
	}
	if (m & SE) {
		vseg(fb, xl, ym, yb, half);
	}
	if (m & SC) {
		vseg(fb, xr, ym, yb, half);
	}
}
