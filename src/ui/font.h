/* SPDX-License-Identifier: MIT */
/*
 * Internal text rendering API of the UI library (not for application use).
 *
 * Two fonts share one glyph table:
 *  - UI_FONT_SMALL:  proportional 5x7 (cap height 7, descent 2)
 *  - UI_FONT_MEDIUM: the small font upscaled 2x with Scale2x edge smoothing
 *                    (cap height 14, descent 4)
 * Strings are UTF-8. Beyond ASCII there are glyphs for the degree sign
 * (also as Latin-1 0xb0) and the German umlauts and sharp s; any other
 * character renders as one '?'.
 */
#ifndef UI_FONT_H_
#define UI_FONT_H_

#include <stdint.h>

#include "fb.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FONT_SMALL_ROWS        9
#define FONT_SMALL_NUM_GLYPHS  103  /* 0x20..0x7e, then the extras */
#define FONT_GLYPH_DEGREE      95
#define FONT_GLYPH_A_UMLAUT_LC 96
#define FONT_GLYPH_O_UMLAUT_LC 97
#define FONT_GLYPH_U_UMLAUT_LC 98
#define FONT_GLYPH_A_UMLAUT_UC 99
#define FONT_GLYPH_O_UMLAUT_UC 100
#define FONT_GLYPH_U_UMLAUT_UC 101
#define FONT_GLYPH_SHARP_S     102

struct font_glyph {
	uint8_t width;                  /* in pixels, <= 8 */
	uint8_t rows[FONT_SMALL_ROWS];  /* row-major, MSB = leftmost pixel */
};

extern const struct font_glyph font_small_glyphs[FONT_SMALL_NUM_GLYPHS];

enum ui_font {
	UI_FONT_SMALL,
	UI_FONT_MEDIUM,
};

/* Height of capitals/digits above the baseline. */
int text_cap_height(enum ui_font f);
/* Recommended line pitch including descenders. */
int text_line_height(enum ui_font f);
/* Width in pixels of the first n bytes of s (n < 0: whole string). */
int text_width_n(enum ui_font f, const char *s, int n);
int text_width(enum ui_font f, const char *s);
/*
 * Draw string s with the top of the capitals at row y. Returns the x
 * position after the last glyph. NULL strings draw nothing.
 */
int text_draw_n(struct fb *fb, int x, int y, enum ui_font f, const char *s, int n);
int text_draw(struct fb *fb, int x, int y, enum ui_font f, const char *s);
/* Number of leading bytes of s (at most n, n < 0: whole string) that fit
 * into max_w pixels; never splits a multi-byte character. */
int text_fit_n(enum ui_font f, const char *s, int n, int max_w);
int text_fit(enum ui_font f, const char *s, int max_w);

#ifdef __cplusplus
}
#endif

#endif /* UI_FONT_H_ */
