/* SPDX-License-Identifier: MIT */
#include "ui.h"

#include <stddef.h>
#include <string.h>

#include "font.h"
#include "seg7.h"
#include "ui_fmt.h"
#include "ui_qr.h"

#define DEG_C "\xc2\xb0" "C"

/* ---- small helpers ------------------------------------------------------ */

static int clampi(int v, int lo, int hi)
{
	return v < lo ? lo : (v > hi ? hi : v);
}

/* Append v (>= 0) in decimal with at least min_digits digits; returns new pos. */
static int put_uint(char *buf, int pos, unsigned int v, int min_digits)
{
	char tmp[10];
	int n = 0;

	do {
		tmp[n++] = (char)('0' + v % 10u);
		v /= 10u;
	} while (v != 0u && n < (int)sizeof(tmp));
	while (n < min_digits && n < (int)sizeof(tmp)) {
		tmp[n++] = '0';
	}
	while (n > 0) {
		buf[pos++] = tmp[--n];
	}
	return pos;
}

static int put_str(char *buf, int pos, const char *s)
{
	while (*s != '\0') {
		buf[pos++] = *s++;
	}
	return pos;
}

static bool has_text(const char *s)
{
	return s != NULL && s[0] != '\0';
}

/* Draw s horizontally centred on the span [x0, x0 + w). */
static void draw_centered(struct fb *fb, int x0, int w, int y, enum ui_font f, const char *s)
{
	text_draw(fb, x0 + (w - text_width(f, s)) / 2, y, f, s);
}

/*
 * Draw the first len bytes of s centred on the screen. If that is wider than
 * max_w, draw the longest prefix that leaves room for a trailing "..".
 */
static void draw_line_fit(struct fb *fb, int y, enum ui_font f, const char *s, int len, int max_w)
{
	int gap = f == UI_FONT_MEDIUM ? 2 : 1;   /* between prefix and ".." */
	int dots = text_width(f, "..");
	int w = text_width_n(f, s, len);
	int n, x;

	if (w <= max_w) {
		text_draw_n(fb, (FB_WIDTH - w) / 2, y, f, s, len);
		return;
	}
	n = text_fit_n(f, s, len, max_w - dots - gap);
	/* do not end on a space before the ellipsis */
	while (n > 0 && s[n - 1] == ' ') {
		n--;
	}
	w = text_width_n(f, s, n) + gap + dots;
	x = text_draw_n(fb, (FB_WIDTH - w) / 2, y, f, s, n);
	text_draw(fb, x, y, f, "..");
}

/* ---- clock screen -------------------------------------------------------- */

/*
 * Layout (unshifted), everything inside y 1..62 so that a vertical burn-in
 * shift of +-1 px never clips. The bottom row uses the full width, so there
 * is no horizontal shift.
 *
 *   big digits 25x43, stroke 5: x 2, 31 | colon 61..66 | 72, 101; y 1..43
 *   bottom row, medium font, y 49..62, with an outdoor value:
 *     indoor temperature   "21.4°", left edge at x 0
 *     outdoor temperature  "-3.5" without a unit, last column x 127
 *     humidity             "45%", centred between the two
 *   Unless online, the net icon replaces the outdoor temperature: it is
 *   centred in a 16 px wide area (x 112..127), and the humidity is centred
 *   between the indoor temperature and that area.
 *
 *   bottom row without an outdoor value:
 *     indoor temperature   as above
 *     humidity             "45%", last column x 127
 *     net icon             (unless online) centred between the two
 *
 *   The degree and percent signs are special glyphs sized between the two
 *   fonts, and the minus of negative numbers is narrower than in the font.
 */
#define CLK_SHIFT_MAX  1    /* vertical only */
#define CLK_DIGIT_X    2
#define CLK_DIGIT_Y    1
#define CLK_DIGIT_W    25
#define CLK_DIGIT_H    43
#define CLK_STROKE     5
#define CLK_DIGIT_GAP  4
#define CLK_COLON_GAP  5
#define CLK_COLON_W    6
#define CLK_ROW_Y      49
#define CLK_MINUS_W    5    /* narrow minus: 5x2 bar at the height of the font's "-" */
#define CLK_MINUS_Y    6
#define CLK_GLYPH_GAP  1    /* minus to digit, digit to unit sign */
#define CLK_ICON_AREA  16
#define CLK_HUM_SPACE  2    /* min. empty columns on each side of the humidity */

static const struct seg7_style clk_digit = {
	.w = CLK_DIGIT_W, .h = CLK_DIGIT_H, .t = CLK_STROKE,
};

#define DEGREE_W 5
#define DEGREE_H 5
static const uint8_t glyph_degree[DEGREE_H] = {
	0x70, /* .###. */
	0xd8, /* ##.## */
	0x88, /* #...# */
	0xd8, /* ##.## */
	0x70, /* .###. */
};

#define PERCENT_W 7
#define PERCENT_H 11
static const uint8_t glyph_percent[PERCENT_H] = {
	0xc6, /* ##...## */
	0xc6, /* ##...## */
	0x0c, /* ....##. */
	0x0c, /* ....##. */
	0x18, /* ...##.. */
	0x18, /* ...##.. */
	0x30, /* ..##... */
	0x30, /* ..##... */
	0x60, /* .##.... */
	0xc6, /* ##...## */
	0xc6, /* ##...## */
};

/* 7x7 "attention" box: device not commissioned */
static const uint8_t icon_unpaired[7] = {
	0x7c, /* .#####. */
	0x92, /* #..#..# */
	0x92, /* #..#..# */
	0x92, /* #..#..# */
	0x82, /* #.....# */
	0x92, /* #..#..# */
	0x7c, /* .#####. */
};

#define ICON_W 7
#define ICON_H 7

/* "-3.2°C", "--.-°C" */
void ui_fmt_temp(char buf[UI_FMT_TEMP_LEN], bool valid, int16_t centi)
{
	int pos = 0;

	if (!valid) {
		pos = put_str(buf, pos, "--.-" DEG_C);
	} else {
		int32_t c = centi;
		/* round half away from zero to tenths */
		int32_t t = c >= 0 ? (c + 5) / 10 : -((-c + 5) / 10);

		t = clampi((int)t, -999, 999);
		if (t < 0) {
			buf[pos++] = '-';
			t = -t;
		}
		pos = put_uint(buf, pos, (unsigned int)(t / 10), 1);
		buf[pos++] = '.';
		pos = put_uint(buf, pos, (unsigned int)(t % 10), 1);
		pos = put_str(buf, pos, DEG_C);
	}
	buf[pos] = '\0';
}

/* "21.4", "-9.9", "-12.3" or "-12" */
void ui_fmt_temp_short(char buf[UI_FMT_TEMP_SHORT_LEN], bool valid, int16_t centi, bool decimal)
{
	int32_t c = centi;
	unsigned int mag = (unsigned int)(c < 0 ? -c : c);
	unsigned int tenths = (mag + 5u) / 10u;   /* half away from zero */
	int pos = 0;

	if (!valid) {
		pos = put_str(buf, pos, "--.-");
		buf[pos] = '\0';
		return;
	}
	if (c < 0 && tenths > 0u) {
		buf[pos++] = '-';
	}
	if (!decimal && c < 0 && tenths >= 100u) {
		/* from the original value: rounding twice would turn -10.45 into -11 */
		unsigned int deg = (mag + 50u) / 100u;

		pos = put_uint(buf, pos, deg > 99u ? 99u : deg, 1);
	} else {
		if (tenths > 999u) {
			tenths = 999u;
		}
		pos = put_uint(buf, pos, tenths / 10u, 1);
		buf[pos++] = '.';
		pos = put_uint(buf, pos, tenths % 10u, 1);
	}
	buf[pos] = '\0';
}

void ui_fmt_hum(char buf[UI_FMT_HUM_LEN], bool valid, uint16_t centi, unsigned int max_pct)
{
	int pos = 0;

	if (!valid) {
		pos = put_str(buf, pos, "--");
	} else {
		unsigned int h = ((unsigned int)centi + 50u) / 100u;

		pos = put_uint(buf, pos, h > max_pct ? max_pct : h, 1);
	}
	buf[pos] = '\0';
}

/* A number that starts with a minus sign, as opposed to "--" for invalid. */
static bool is_negative(const char *num)
{
	return num[0] == '-' && num[1] != '-';
}

/* Width of a number on the clock's bottom row, see draw_num(). */
static int num_width(const char *num)
{
	if (is_negative(num)) {
		return CLK_MINUS_W + CLK_GLYPH_GAP + text_width(UI_FONT_MEDIUM, num + 1);
	}
	return text_width(UI_FONT_MEDIUM, num);
}

/* Number in the medium font, but with a narrow minus. */
static void draw_num(struct fb *fb, int x, int y, const char *num)
{
	if (is_negative(num)) {
		fb_fill_rect(fb, x, y + CLK_MINUS_Y, CLK_MINUS_W, 2, true);
		x += CLK_MINUS_W + CLK_GLYPH_GAP;
		num++;
	}
	text_draw(fb, x, y, UI_FONT_MEDIUM, num);
}

static int hum_width(const char *hum)
{
	return num_width(hum) + CLK_GLYPH_GAP + PERCENT_W;
}

/* Humidity with its percent sign on the baseline. */
static void draw_hum(struct fb *fb, int x, int y, const char *hum)
{
	draw_num(fb, x, y, hum);
	fb_blit_rows(fb, x + num_width(hum) + CLK_GLYPH_GAP,
		     y + text_cap_height(UI_FONT_MEDIUM) - PERCENT_H,
		     glyph_percent, PERCENT_W, PERCENT_H, true);
}

bool ui_fmt_clock_row(char in[UI_FMT_TEMP_SHORT_LEN], bool in_valid, int16_t in_centi,
		      char *out, int16_t out_centi, int max_w)
{
	/* step 0: both with a decimal, 1: outdoor value short, 2: both short */
	for (int step = 0; step < 3; step++) {
		int w;

		ui_fmt_temp_short(in, in_valid, in_centi, step < 2);
		w = num_width(in);
		if (out != NULL) {
			ui_fmt_temp_short(out, true, out_centi, step < 1);
			w += num_width(out);
		}
		if (w <= max_w) {
			return true;
		}
	}
	return false;
}

static void draw_net_icon(struct fb *fb, int cx, int cy, enum ui_net_state net, uint8_t second)
{
	int x = cx - ICON_W / 2, y = cy - ICON_H / 2;

	switch (net) {
	case UI_NET_UNPAIRED:
		fb_blit_rows(fb, x, y, icon_unpaired, ICON_W, ICON_H, true);
		break;
	case UI_NET_CONNECTING: {
		/* "searching" signal bars: 1..3 bars (3, 5, 7 px), steps with the seconds */
		int bars = second % 3 + 1;

		for (int i = 0; i < bars; i++) {
			fb_fill_rect(fb, x + 3 * i, y + ICON_H - (3 + 2 * i), 1, 3 + 2 * i, true);
		}
		break;
	}
	case UI_NET_ONLINE:
	default:
		break;
	}
}

void ui_draw_clock(struct fb *fb, const struct ui_clock_view *v)
{
	char digits[4] = { '-', '-', '-', '-' };
	char in[UI_FMT_TEMP_SHORT_LEN], out[UI_FMT_TEMP_SHORT_LEN], hum[UI_FMT_HUM_LEN];
	int sy, x, y, hw, gap_l, gap_r, icon_y, room;
	bool colon, online, hum_fits;

	if (fb == NULL) {
		return;
	}
	fb_clear(fb);
	if (v == NULL) {
		return;
	}

	sy = clampi(v->shift_y, -CLK_SHIFT_MAX, CLK_SHIFT_MAX);

	if (v->time_valid && v->hour < 24 && v->minute < 60) {
		digits[0] = (char)('0' + v->hour / 10);
		digits[1] = (char)('0' + v->hour % 10);
		digits[2] = (char)('0' + v->minute / 10);
		digits[3] = (char)('0' + v->minute % 10);
		colon = (v->second % 2) == 0;
	} else {
		colon = true;   /* steady colon on "--:--" */
	}

	x = CLK_DIGIT_X;
	y = CLK_DIGIT_Y + sy;
	for (int i = 0; i < 4; i++) {
		seg7_draw(fb, x, y, &clk_digit, digits[i]);
		x += CLK_DIGIT_W + (i == 1 ? 2 * CLK_COLON_GAP + CLK_COLON_W : CLK_DIGIT_GAP);
	}
	if (colon) {
		/* dots centred between the segment rows */
		int cx = CLK_DIGIT_X + 2 * CLK_DIGIT_W + CLK_DIGIT_GAP + CLK_COLON_GAP;
		int top = y + CLK_STROKE / 2;
		int mid = y + (CLK_DIGIT_H - 1) / 2;
		int bot = y + CLK_DIGIT_H - 1 - CLK_STROKE / 2;
		int y1 = (top + mid) / 2 - CLK_COLON_W / 2 + 1;
		int y2 = (mid + bot) / 2 - CLK_COLON_W / 2 + 1;

		fb_fill_rect(fb, cx, y1, CLK_COLON_W, CLK_COLON_W, true);
		fb_fill_rect(fb, cx, y2, CLK_COLON_W, CLK_COLON_W, true);
	}

	y = CLK_ROW_Y + sy;
	icon_y = y + text_cap_height(UI_FONT_MEDIUM) / 2;
	online = v->net == UI_NET_ONLINE;

	/* 100 % is only possible without an outdoor value */
	ui_fmt_hum(hum, v->hum_valid, v->hum_centi_pct, v->out_valid ? 99 : 100);
	hw = hum_width(hum);

	/* choose the number formats: what is left for the two numbers? */
	room = FB_WIDTH - CLK_GLYPH_GAP - DEGREE_W - hw - 2 * CLK_HUM_SPACE;
	if (v->out_valid && !online) {
		room -= CLK_ICON_AREA;
	}
	hum_fits = ui_fmt_clock_row(in, v->temp_valid, v->temp_centi_c,
				    v->out_valid && online ? out : NULL, v->out_centi_c, room);

	draw_num(fb, 0, y, in);
	gap_l = num_width(in) + CLK_GLYPH_GAP;
	fb_blit_rows(fb, gap_l, y, glyph_degree, DEGREE_W, DEGREE_H, true);
	gap_l += DEGREE_W;

	if (!v->out_valid) {
		/* two values: humidity on the right, net icon between them */
		gap_r = FB_WIDTH - hw;
		draw_hum(fb, gap_r, y, hum);
		draw_net_icon(fb, (gap_l + gap_r) / 2, icon_y, v->net, v->second);
		return;
	}

	if (online) {
		gap_r = FB_WIDTH - num_width(out);
		draw_num(fb, gap_r, y, out);
	} else {
		gap_r = FB_WIDTH - CLK_ICON_AREA;
		draw_net_icon(fb, gap_r + CLK_ICON_AREA / 2, icon_y, v->net, v->second);
	}

	/* humidity in the free space; never overlapping */
	if (hum_fits) {
		draw_hum(fb, gap_l + (gap_r - gap_l - hw) / 2, y, hum);
	}
}

/* ---- start-up screen ----------------------------------------------------- */

#define BOOT_NAME_MAX  32   /* Matter NodeLabel max length in bytes */
#define BOOT_MAX_W     124  /* small text; a medium headline may use all 128 px */
#define BOOT_GAP       4    /* between headline, ID and version (below descenders) */
#define BOOT_LINE_GAP  3    /* between the two version lines */

/* Row height including descenders. */
static int boot_row_h(enum ui_font f)
{
	return text_cap_height(f) + (f == UI_FONT_MEDIUM ? 4 : 2);
}

/* Bytes of the name to show: at most BOOT_NAME_MAX, whole characters only. */
static int boot_name_len(const char *s)
{
	int len = 0, i;
	unsigned char c;

	while (len < BOOT_NAME_MAX && s[len] != '\0') {
		len++;
	}
	if (len < BOOT_NAME_MAX) {
		return len;
	}
	/* the limit may have cut the last character: find its lead byte */
	i = len - 1;
	while (i > len - 4 && ((unsigned char)s[i] & 0xc0) == 0x80) {
		i--;
	}
	c = (unsigned char)s[i];
	if (c >= 0xc0 && c < 0xf8 && i + (c < 0xe0 ? 2 : c < 0xf0 ? 3 : 4) > len) {
		len = i;
	}
	return len;
}

void ui_draw_boot(struct fb *fb, const struct ui_boot_view *v)
{
	enum ui_font hf = UI_FONT_MEDIUM;
	const char *head = NULL, *id = NULL, *ver = NULL;
	int head_len = 0, ver_len = 0, ver_cut = 0;
	int small_h = boot_row_h(UI_FONT_SMALL);
	int h = 0, y;

	if (fb == NULL) {
		return;
	}
	fb_clear(fb);
	if (v == NULL) {
		return;
	}

	if (has_text(v->name)) {
		head = v->name;
		head_len = boot_name_len(head);
		id = has_text(v->device_id) ? v->device_id : NULL;
	} else if (has_text(v->device_id)) {
		head = v->device_id;
		head_len = (int)strlen(head);
	}
	if (has_text(v->version)) {
		ver = v->version;
		ver_len = (int)strlen(ver);
		ver_cut = text_fit_n(UI_FONT_SMALL, ver, ver_len, BOOT_MAX_W);
		if (ver_cut < ver_len) {
			/* rather break before the "+commit" or "-debug" part */
			for (int i = ver_cut; i > 0; i--) {
				if (ver[i] == '-' || ver[i] == '+') {
					ver_cut = i;
					break;
				}
			}
		}
	}

	/* centre the block of rows vertically */
	if (head != NULL) {
		if (text_width_n(hf, head, head_len) > FB_WIDTH) {
			hf = UI_FONT_SMALL;
		}
		h += boot_row_h(hf) + BOOT_GAP;
	}
	if (id != NULL) {
		h += small_h + BOOT_GAP;
	}
	if (ver != NULL) {
		h += small_h + (ver_cut < ver_len ? BOOT_LINE_GAP + small_h : 0) + BOOT_GAP;
	}
	y = (FB_HEIGHT - (h - BOOT_GAP)) / 2;

	if (head != NULL) {
		draw_line_fit(fb, y, hf, head, head_len,
			      hf == UI_FONT_MEDIUM ? FB_WIDTH : BOOT_MAX_W);
		y += boot_row_h(hf) + BOOT_GAP;
	}
	if (id != NULL) {
		draw_line_fit(fb, y, UI_FONT_SMALL, id, -1, BOOT_MAX_W);
		y += small_h + BOOT_GAP;
	}
	if (ver != NULL) {
		draw_line_fit(fb, y, UI_FONT_SMALL, ver, ver_cut, BOOT_MAX_W);
		if (ver_cut < ver_len) {
			y += small_h + BOOT_LINE_GAP;
			draw_line_fit(fb, y, UI_FONT_SMALL, ver + ver_cut, ver_len - ver_cut,
				      BOOT_MAX_W);
		}
	}
}

/* ---- pairing screen ------------------------------------------------------ */

#define CODE_MAX_LEN   32
#define CODE_MAX_ROWS  6
#define CODE_ROW_CHARS (CODE_MAX_LEN + 8)
#define QR_BOX         64

struct code_layout {
	enum ui_font font;
	int nrows;
	char rows[CODE_MAX_ROWS][CODE_ROW_CHARS];
};

static int row_gap(enum ui_font f)
{
	(void)f;
	return 3;
}

static int block_height(enum ui_font f, int nrows)
{
	return nrows * text_cap_height(f) + (nrows - 1) * row_gap(f);
}

/* Matter grouping: 11 digits 4-3-4, 21 digits 4-3-4-5-4, else groups of 4. */
static int code_groups(int len, int *glen, int max_groups)
{
	static const int g11[] = { 4, 3, 4 };
	static const int g21[] = { 4, 3, 4, 5, 4 };
	int n = 0;

	if (len == 11 || len == 21) {
		const int *g = len == 11 ? g11 : g21;
		int cnt = len == 11 ? 3 : 5;

		for (n = 0; n < cnt; n++) {
			glen[n] = g[n];
		}
		return n;
	}
	while (len > 0 && n < max_groups) {
		glen[n] = len > 4 ? 4 : len;
		len -= glen[n++];
	}
	return n;
}

/*
 * Pack the groups into rows: one group per row, or (greedy) as many
 * dash-joined groups per row as fit. Returns false if it does not fit.
 */
static bool pack_rows(const char *code, const int *glen, int ngroups, enum ui_font f,
		      bool greedy, int maxw, int maxh, struct code_layout *out)
{
	int pos = 0;

	out->font = f;
	out->nrows = 0;
	for (int g = 0; g < ngroups; g++) {
		char *row;
		int rl;

		if (out->nrows > 0 && greedy) {
			/* try to append "-group" to the current row */
			char tmp[CODE_ROW_CHARS];
			int tl;

			row = out->rows[out->nrows - 1];
			tl = (int)strlen(row);
			memcpy(tmp, row, (size_t)tl);
			tmp[tl++] = '-';
			memcpy(&tmp[tl], &code[pos], (size_t)glen[g]);
			tl += glen[g];
			tmp[tl] = '\0';
			if (text_width(f, tmp) <= maxw) {
				memcpy(row, tmp, (size_t)tl + 1);
				pos += glen[g];
				continue;
			}
		}
		if (out->nrows >= CODE_MAX_ROWS) {
			return false;
		}
		row = out->rows[out->nrows++];
		memcpy(row, &code[pos], (size_t)glen[g]);
		row[glen[g]] = '\0';
		pos += glen[g];
		rl = text_width(f, row);
		if (rl > maxw) {
			return false;
		}
	}
	return block_height(f, out->nrows) <= maxh;
}

/* Last resort: small font, wrap at whatever fits, drop rows that do not fit. */
static void wrap_rows(const char *code, int len, int maxw, int maxh, struct code_layout *out)
{
	int pos = 0;

	out->font = UI_FONT_SMALL;
	out->nrows = 0;
	while (pos < len && out->nrows < CODE_MAX_ROWS &&
	       block_height(UI_FONT_SMALL, out->nrows + 1) <= maxh) {
		char *row = out->rows[out->nrows];
		int n = text_fit_n(UI_FONT_SMALL, &code[pos], len - pos, maxw);

		if (n <= 0) {
			break;
		}
		if (n > len - pos) {
			n = len - pos;
		}
		memcpy(row, &code[pos], (size_t)n);
		row[n] = '\0';
		pos += n;
		out->nrows++;
	}
}

static void layout_code(const char *code, int maxw, int maxh, struct code_layout *out)
{
	static const enum ui_font fonts[] = { UI_FONT_MEDIUM, UI_FONT_SMALL };
	int glen[CODE_MAX_LEN];
	int len = 0, ngroups;

	while (len < CODE_MAX_LEN && code[len] != '\0') {
		len++;
	}
	ngroups = code_groups(len, glen, CODE_MAX_LEN);

	for (size_t fi = 0; fi < sizeof(fonts) / sizeof(fonts[0]); fi++) {
		if (pack_rows(code, glen, ngroups, fonts[fi], false, maxw, maxh, out) ||
		    pack_rows(code, glen, ngroups, fonts[fi], true, maxw, maxh, out)) {
			return;
		}
	}
	wrap_rows(code, len, maxw, maxh, out);
}

#define CAPTION       "Pair code"
#define CAPTION_GAP   4    /* caption to code */
#define CAPTION_LGAP  2    /* between two caption lines */
#define ID_MAX_LEN    16   /* device_id bytes read at most */

struct caption {
	int nlines;
	int len[2];
	const char *line[2];
};

/*
 * Caption: the device ID on one line if it fits, otherwise split in two
 * (after the last '-' that makes the first part fit, else at the width
 * limit). Without an ID: "Pair code".
 */
static void make_caption(const char *id, int maxw, struct caption *c)
{
	int len = 0, cut, fit;

	if (id == NULL || id[0] == '\0') {
		id = CAPTION;
	}
	while (len < ID_MAX_LEN && id[len] != '\0') {
		len++;
	}
	c->line[0] = id;
	c->len[0] = len;
	c->nlines = 1;
	if (text_width_n(UI_FONT_SMALL, id, len) <= maxw) {
		return;
	}
	fit = text_fit_n(UI_FONT_SMALL, id, len, maxw);
	cut = fit;
	for (int i = fit; i > 0; i--) {
		if (id[i - 1] == '-') {
			cut = i;
			break;
		}
	}
	if (cut <= 0) {
		cut = fit > 0 ? fit : 1;
	}
	c->len[0] = cut;
	c->line[1] = id + cut;
	c->len[1] = len - cut;
	fit = text_fit_n(UI_FONT_SMALL, c->line[1], c->len[1], maxw);
	if (c->len[1] > fit) {
		c->len[1] = fit;   /* only for absurd IDs; normal ones fit */
	}
	c->nlines = c->len[1] > 0 ? 2 : 1;
}

static int caption_height(const struct caption *c)
{
	return c->nlines * text_cap_height(UI_FONT_SMALL) + (c->nlines - 1) * CAPTION_LGAP +
	       CAPTION_GAP;
}

/* Draw the manual code under its caption, centred in a panel. */
static void draw_code_panel(struct fb *fb, int px, int pw, const char *code, const char *id)
{
	struct code_layout lay;
	struct caption cap;
	int maxw = pw - 4, maxh = FB_HEIGHT - 4;
	int h, y, cap_h;
	bool with_id = id != NULL && id[0] != '\0';
	bool show_cap = true;

	make_caption(id, maxw, &cap);
	cap_h = caption_height(&cap);
	layout_code(code, maxw, maxh - cap_h, &lay);
	if (!with_id) {
		/* the generic caption is optional: drop it if it costs font size */
		struct code_layout big;

		layout_code(code, maxw, maxh, &big);
		if (lay.nrows == 0 || (big.font == UI_FONT_MEDIUM && lay.font != UI_FONT_MEDIUM)) {
			lay = big;
			show_cap = false;
		}
		if (lay.nrows == 0) {
			return;
		}
	}
	h = lay.nrows > 0 ? block_height(lay.font, lay.nrows) : -CAPTION_GAP;
	if (show_cap) {
		h += cap_h;
	}
	y = (FB_HEIGHT - h) / 2;
	if (show_cap) {
		for (int i = 0; i < cap.nlines; i++) {
			int w = text_width_n(UI_FONT_SMALL, cap.line[i], cap.len[i]);

			text_draw_n(fb, px + (pw - w) / 2, y, UI_FONT_SMALL, cap.line[i], cap.len[i]);
			y += text_cap_height(UI_FONT_SMALL) + CAPTION_LGAP;
		}
		y += CAPTION_GAP - CAPTION_LGAP;
	}
	for (int r = 0; r < lay.nrows; r++) {
		draw_centered(fb, px, pw, y, lay.font, lay.rows[r]);
		y += text_cap_height(lay.font) + row_gap(lay.font);
	}
}

void ui_draw_pairing(struct fb *fb, const struct ui_pairing_view *v)
{
	const char *code;
	bool have_qr;

	if (fb == NULL) {
		return;
	}
	fb_clear(fb);
	if (v == NULL) {
		return;
	}
	code = v->manual_code != NULL ? v->manual_code : "";

	have_qr = ui_qr_draw(fb, v->qr_payload, 0, 0, QR_BOX, NULL);
	if (have_qr) {
		draw_code_panel(fb, QR_BOX, FB_WIDTH - QR_BOX, code, v->device_id);
	} else {
		draw_code_panel(fb, 0, FB_WIDTH, code, v->device_id);
	}
}

/* ---- message screen ------------------------------------------------------ */

#define MSG_MARGIN   2
#define MSG_MAX_W    (FB_WIDTH - 2 * MSG_MARGIN)
#define MSG_BAR_H    8
#define MSG_GAP      5   /* between title and text lines */
#define MSG_LINE_GAP 3   /* between the two small lines */

void ui_draw_message(struct fb *fb, const char *title, const char *line1,
		     const char *line2, int progress_pct)
{
	enum ui_font tf = UI_FONT_MEDIUM;
	int area_top = MSG_MARGIN, area_bot = FB_HEIGHT - MSG_MARGIN;
	int h = 0, y, nlines = 0;
	const char *lines[2];

	if (fb == NULL) {
		return;
	}
	fb_clear(fb);

	if (has_text(line1)) {
		lines[nlines++] = line1;
	}
	if (has_text(line2)) {
		lines[nlines++] = line2;
	}
	if (progress_pct >= 0) {
		area_bot -= MSG_BAR_H + 4;
	}
	/* a title too wide for the medium font is shown in the small font */
	if (has_text(title) && text_width(UI_FONT_MEDIUM, title) > MSG_MAX_W) {
		tf = UI_FONT_SMALL;
	}

	/* block height: title cap + descender room, lines likewise */
	if (has_text(title)) {
		h += text_line_height(tf) - 2;
	}
	if (nlines > 0) {
		if (has_text(title)) {
			h += MSG_GAP;
		}
		h += nlines * (text_cap_height(UI_FONT_SMALL) + 2) + (nlines - 1) * MSG_LINE_GAP;
	}
	y = area_top + (area_bot - area_top - h) / 2;
	if (y < area_top) {
		y = area_top;
	}

	if (has_text(title)) {
		draw_line_fit(fb, y, tf, title, -1, MSG_MAX_W);
		y += text_line_height(tf) - 2 + MSG_GAP;
	}
	for (int i = 0; i < nlines; i++) {
		draw_line_fit(fb, y, UI_FONT_SMALL, lines[i], -1, MSG_MAX_W);
		y += text_cap_height(UI_FONT_SMALL) + 2 + MSG_LINE_GAP;
	}

	if (progress_pct >= 0) {
		int pct = clampi(progress_pct, 0, 100);
		int bx = 4, bw = FB_WIDTH - 8;
		int by = FB_HEIGHT - MSG_MARGIN - MSG_BAR_H;
		int inner = bw - 4;

		fb_rect(fb, bx, by, bw, MSG_BAR_H, true);
		fb_fill_rect(fb, bx + 2, by + 2, inner * pct / 100, MSG_BAR_H - 4, true);
	}
}
