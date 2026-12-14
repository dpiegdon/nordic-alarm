/* SPDX-License-Identifier: MIT */
#include "font.h"

#include <stdbool.h>
#include <stddef.h>

#define MAX_TEXT_LEN 256 /* hard bound for any string walk */

int text_cap_height(enum ui_font f)
{
	return f == UI_FONT_MEDIUM ? 14 : 7;
}

int text_line_height(enum ui_font f)
{
	return f == UI_FONT_MEDIUM ? 19 : 10;
}

/*
 * Decode one character at s[*i] into a glyph index and advance *i.
 * Returns -1 at the end of the string.
 */
static int next_glyph(const char *s, int *i, int n)
{
	unsigned char c;

	if (*i >= n || s[*i] == '\0') {
		return -1;
	}
	c = (unsigned char)s[(*i)++];
	if (c >= 0x20 && c < 0x7f) {
		return c - 0x20;
	}
	if (c == 0xb0) {
		return FONT_GLYPH_DEGREE; /* Latin-1 */
	}
	if (c >= 0xc0 && c < 0xf8) {
		/* UTF-8 lead byte: take its continuation bytes along, so
		 * that an unknown character is one '?' and not several. */
		int more = c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3;
		int first = -1;

		while (more-- > 0 && *i < n && ((unsigned char)s[*i] & 0xc0) == 0x80) {
			if (first < 0) {
				first = (unsigned char)s[*i];
			}
			(*i)++;
		}
		if (c == 0xc2 && first == 0xb0) {
			return FONT_GLYPH_DEGREE;
		}
		if (c == 0xc3) {
			switch (first) {
			case 0xa4:
				return FONT_GLYPH_A_UMLAUT_LC;
			case 0xb6:
				return FONT_GLYPH_O_UMLAUT_LC;
			case 0xbc:
				return FONT_GLYPH_U_UMLAUT_LC;
			case 0x84:
				return FONT_GLYPH_A_UMLAUT_UC;
			case 0x96:
				return FONT_GLYPH_O_UMLAUT_UC;
			case 0x9c:
				return FONT_GLYPH_U_UMLAUT_UC;
			case 0x9f:
				return FONT_GLYPH_SHARP_S;
			default:
				break;
			}
		}
	}
	return '?' - 0x20;
}

static int limit(const char *s, int n)
{
	if (s == NULL) {
		return 0;
	}
	return (n < 0 || n > MAX_TEXT_LEN) ? MAX_TEXT_LEN : n;
}

static int glyph_advance(enum ui_font f, int gi)
{
	int w = font_small_glyphs[gi].width;

	return f == UI_FONT_MEDIUM ? 2 * w + 2 : w + 1;
}

int text_width_n(enum ui_font f, const char *s, int n)
{
	int i = 0, w = 0, gi;

	n = limit(s, n);
	while ((gi = next_glyph(s, &i, n)) >= 0) {
		w += glyph_advance(f, gi);
	}
	/* no trailing inter-character gap */
	return w > 0 ? w - (f == UI_FONT_MEDIUM ? 2 : 1) : 0;
}

int text_width(enum ui_font f, const char *s)
{
	return text_width_n(f, s, -1);
}

int text_fit_n(enum ui_font f, const char *s, int n, int max_w)
{
	int i = 0, last = 0, w = 0, gi;
	int gap = f == UI_FONT_MEDIUM ? 2 : 1;

	n = limit(s, n);

	while ((gi = next_glyph(s, &i, n)) >= 0) {
		w += glyph_advance(f, gi);
		if (w - gap > max_w) {
			break;
		}
		last = i;
	}
	return last;
}

int text_fit(enum ui_font f, const char *s, int max_w)
{
	return text_fit_n(f, s, -1, max_w);
}

static bool src_px(const struct font_glyph *g, int x, int y)
{
	if (x < 0 || y < 0 || x >= g->width || y >= FONT_SMALL_ROWS) {
		return false;
	}
	return (g->rows[y] >> (7 - x)) & 1u;
}

/*
 * Scale2x (AdvMAME2x): every source pixel P becomes 2x2 pixels; a corner
 * takes the colour of its two edge neighbours when they agree, which turns
 * staircases into smooth 45 degree lines.
 */
static bool scale2x_px(const struct font_glyph *g, int x, int y)
{
	int sx = x >> 1, sy = y >> 1;
	bool p = src_px(g, sx, sy);
	bool a = src_px(g, sx, sy - 1);  /* up */
	bool b = src_px(g, sx + 1, sy);  /* right */
	bool c = src_px(g, sx - 1, sy);  /* left */
	bool d = src_px(g, sx, sy + 1);  /* down */
	bool right = x & 1, bottom = y & 1;

	if (!bottom && !right) {
		return (c == a && c != d && a != b) ? a : p;
	}
	if (!bottom && right) {
		return (a == b && a != c && b != d) ? b : p;
	}
	if (bottom && !right) {
		return (d == c && d != b && c != a) ? c : p;
	}
	return (b == d && b != a && d != c) ? d : p;
}

static void draw_glyph(struct fb *fb, int x, int y, enum ui_font f, int gi)
{
	const struct font_glyph *g = &font_small_glyphs[gi];

	if (f == UI_FONT_MEDIUM) {
		for (int r = 0; r < 2 * FONT_SMALL_ROWS; r++) {
			for (int c = 0; c < 2 * g->width; c++) {
				if (scale2x_px(g, c, r)) {
					fb_set_pixel(fb, x + c, y + r, true);
				}
			}
		}
	} else {
		for (int r = 0; r < FONT_SMALL_ROWS; r++) {
			for (int c = 0; c < g->width; c++) {
				if (src_px(g, c, r)) {
					fb_set_pixel(fb, x + c, y + r, true);
				}
			}
		}
	}
}

int text_draw_n(struct fb *fb, int x, int y, enum ui_font f, const char *s, int n)
{
	int i = 0, gi;

	n = limit(s, n);
	/* keep coordinates far from INT limits; anything that far is invisible */
	if (x < -4096 || x > 4096 || y < -4096 || y > 4096) {
		return x;
	}
	while ((gi = next_glyph(s, &i, n)) >= 0) {
		draw_glyph(fb, x, y, f, gi);
		x += glyph_advance(f, gi);
	}
	return x;
}

int text_draw(struct fb *fb, int x, int y, enum ui_font f, const char *s)
{
	return text_draw_n(fb, x, y, f, s, -1);
}
