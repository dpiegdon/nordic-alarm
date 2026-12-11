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

/* Draw s horizontally centred on the span [x0, x0 + w). */
static void draw_centered(struct fb *fb, int x0, int w, int y, enum ui_font f, const char *s)
{
	text_draw(fb, x0 + (w - text_width(f, s)) / 2, y, f, s);
}

/* ---- clock screen -------------------------------------------------------- */

/*
 * Layout (unshifted), everything inside x 2..125, y 2..61 so that a
 * burn-in shift of +-2 px never clips.
 *
 * Without name:
 *   big digits 25x41, stroke 5: x 2, 31 | colon 61..66 | 72, 101; y 2..42
 *   bottom row medium font (cap 14): y 48..61, net icon between the values
 * With name:
 *   name row   small font, y 2..10 (incl. descenders), net icon at the right
 *   big digits 25x31, stroke 5: y 13..43
 *   bottom row unchanged
 */
#define CLK_MARGIN     2
#define CLK_DIGIT_W    25
#define CLK_STROKE     5
#define CLK_DIGIT_GAP  4
#define CLK_COLON_GAP  5
#define CLK_COLON_W    6
#define CLK_ROW_Y      48
#define CLK_NAME_MAX   32   /* Matter NodeLabel max length in bytes */
#define CLK_NAME_ICON  11   /* space reserved for the net icon right of the name */

struct clk_layout {
	int digit_y;
	struct seg7_style digit;
};

static const struct clk_layout clk_plain = {
	.digit_y = CLK_MARGIN,
	.digit = { .w = CLK_DIGIT_W, .h = 41, .t = CLK_STROKE },
};

static const struct clk_layout clk_named = {
	.digit_y = 13,
	.digit = { .w = CLK_DIGIT_W, .h = 31, .t = CLK_STROKE },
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
#define CLK_ICON_SPACE 4   /* min. empty columns around the bottom row icon */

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

void ui_fmt_hum(char buf[UI_FMT_HUM_LEN], bool valid, uint16_t centi)
{
	int pos = 0;

	if (!valid) {
		pos = put_str(buf, pos, "--%");
	} else {
		unsigned int h = ((unsigned int)centi + 50u) / 100u;

		if (h > 100u) {
			h = 100u;
		}
		pos = put_uint(buf, pos, h, 1);
		buf[pos++] = '%';
	}
	buf[pos] = '\0';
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

/* Name, truncated with ".." to max_w pixels, top of capitals at y. */
static void draw_name(struct fb *fb, int x, int y, int max_w, const char *name)
{
	int len = 0, n;

	while (len < CLK_NAME_MAX && name[len] != '\0') {
		len++;
	}
	if (text_width_n(UI_FONT_SMALL, name, len) <= max_w) {
		text_draw_n(fb, x, y, UI_FONT_SMALL, name, len);
		return;
	}
	n = 0;
	/* longest prefix that leaves room for ".." */
	{
		int room = max_w - text_width(UI_FONT_SMALL, "..") - 1;
		n = text_fit_n(UI_FONT_SMALL, name, len, room);
	}
	/* do not end on a space before the ellipsis */
	while (n > 0 && name[n - 1] == ' ') {
		n--;
	}
	x = text_draw_n(fb, x, y, UI_FONT_SMALL, name, n);
	text_draw(fb, x, y, UI_FONT_SMALL, "..");
}

void ui_draw_clock(struct fb *fb, const struct ui_clock_view *v)
{
	char digits[4] = { '-', '-', '-', '-' };
	char temp[UI_FMT_TEMP_LEN], hum[UI_FMT_HUM_LEN];
	const struct clk_layout *lay;
	int sx, sy, x, y, tw, hw, gap_l, gap_r;
	bool colon, named;

	if (fb == NULL) {
		return;
	}
	fb_clear(fb);
	if (v == NULL) {
		return;
	}

	sx = clampi(v->shift_x, -CLK_MARGIN, CLK_MARGIN);
	sy = clampi(v->shift_y, -CLK_MARGIN, CLK_MARGIN);
	named = v->name != NULL && v->name[0] != '\0';
	lay = named ? &clk_named : &clk_plain;

	if (v->time_valid && v->hour < 24 && v->minute < 60) {
		digits[0] = (char)('0' + v->hour / 10);
		digits[1] = (char)('0' + v->hour % 10);
		digits[2] = (char)('0' + v->minute / 10);
		digits[3] = (char)('0' + v->minute % 10);
		colon = (v->second % 2) == 0;
	} else {
		colon = true;   /* steady colon on "--:--" */
	}

	x = CLK_MARGIN + sx;
	y = lay->digit_y + sy;
	for (int i = 0; i < 4; i++) {
		seg7_draw(fb, x, y, &lay->digit, digits[i]);
		x += CLK_DIGIT_W + (i == 1 ? 2 * CLK_COLON_GAP + CLK_COLON_W : CLK_DIGIT_GAP);
	}
	if (colon) {
		/* dots centred between the segment rows */
		int cx = CLK_MARGIN + sx + 2 * CLK_DIGIT_W + CLK_DIGIT_GAP + CLK_COLON_GAP;
		int top = y + CLK_STROKE / 2;
		int mid = y + (lay->digit.h - 1) / 2;
		int bot = y + lay->digit.h - 1 - CLK_STROKE / 2;
		int y1 = (top + mid) / 2 - CLK_COLON_W / 2 + 1;
		int y2 = (mid + bot) / 2 - CLK_COLON_W / 2 + 1;

		fb_fill_rect(fb, cx, y1, CLK_COLON_W, CLK_COLON_W, true);
		fb_fill_rect(fb, cx, y2, CLK_COLON_W, CLK_COLON_W, true);
	}

	ui_fmt_temp(temp, v->temp_valid, v->temp_centi_c);
	ui_fmt_hum(hum, v->hum_valid, v->hum_centi_pct);
	tw = text_width(UI_FONT_MEDIUM, temp);
	hw = text_width(UI_FONT_MEDIUM, hum);
	if (!named && v->net != UI_NET_ONLINE &&
	    FB_WIDTH - 2 * CLK_MARGIN - tw - hw < ICON_W + 2 * CLK_ICON_SPACE) {
		/* e.g. "-12.3°C" + "100%": drop the "C" to make room for the icon */
		temp[strlen(temp) - 1] = '\0';
		tw = text_width(UI_FONT_MEDIUM, temp);
	}

	text_draw(fb, CLK_MARGIN + sx, CLK_ROW_Y + sy, UI_FONT_MEDIUM, temp);
	text_draw(fb, FB_WIDTH - CLK_MARGIN - hw + sx, CLK_ROW_Y + sy, UI_FONT_MEDIUM, hum);

	if (named) {
		/* name top left, network indicator in the top right corner */
		draw_name(fb, CLK_MARGIN + sx, CLK_MARGIN + sy,
			  FB_WIDTH - 2 * CLK_MARGIN - CLK_NAME_ICON, v->name);
		draw_net_icon(fb, FB_WIDTH - CLK_MARGIN - 1 - ICON_W / 2 + sx,
			      CLK_MARGIN + ICON_H / 2 + sy, v->net, v->second);
	} else {
		/* network indicator centred in the space between the two values */
		gap_l = CLK_MARGIN + tw;
		gap_r = FB_WIDTH - CLK_MARGIN - hw;
		draw_net_icon(fb, (gap_l + gap_r) / 2 + sx,
			      CLK_ROW_Y + text_cap_height(UI_FONT_MEDIUM) / 2 + sy,
			      v->net, v->second);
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
#define MSG_BAR_H    8
#define MSG_GAP      5   /* between title and text lines */
#define MSG_LINE_GAP 3   /* between the two small lines */

/* Draw one line centred; too long lines are truncated and end in "..". */
static void msg_line(struct fb *fb, int y, enum ui_font f, const char *s)
{
	int maxw = FB_WIDTH - 2 * MSG_MARGIN;
	int n, w, x;

	if (text_width(f, s) <= maxw) {
		draw_centered(fb, 0, FB_WIDTH, y, f, s);
		return;
	}
	n = text_fit(f, s, maxw - text_width(f, "..") - (f == UI_FONT_MEDIUM ? 2 : 1));
	while (n > 0 && s[n - 1] == ' ') {
		n--;
	}
	w = text_width_n(f, s, n) + (f == UI_FONT_MEDIUM ? 2 : 1) + text_width(f, "..");
	x = text_draw_n(fb, (FB_WIDTH - w) / 2, y, f, s, n);
	text_draw(fb, x, y, f, "..");
}

static bool has_text(const char *s)
{
	return s != NULL && s[0] != '\0';
}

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
	if (has_text(title) && text_width(UI_FONT_MEDIUM, title) > FB_WIDTH - 2 * MSG_MARGIN) {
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
		msg_line(fb, y, tf, title);
		y += text_line_height(tf) - 2 + MSG_GAP;
	}
	for (int i = 0; i < nlines; i++) {
		msg_line(fb, y, UI_FONT_SMALL, lines[i]);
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
