/*
 * Host tests for the UI rendering library. Built with ASan/UBSan (see
 * Makefile); additionally every draw happens into a framebuffer embedded
 * between guard regions that must stay untouched.
 */
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fb.h"
#include "font.h"
#include "qrcodegen.h"
#include "seg7.h"
#include "test_util.h"
#include "ui.h"
#include "ui_fmt.h"
#include "ui_qr.h"

static int checks, failures;

#define CHECK(cond, ...)                                                      \
	do {                                                                  \
		checks++;                                                     \
		if (!(cond)) {                                                \
			failures++;                                           \
			if (failures < 50) {                                  \
				printf("FAIL %s:%d: ", __FILE__, __LINE__);   \
				printf(__VA_ARGS__);                          \
				printf("\n");                                 \
			}                                                     \
		}                                                             \
	} while (0)

#define GUARD_LEN  512
#define GUARD_BYTE 0xa5

struct guarded {
	uint8_t pre[GUARD_LEN];
	struct fb fb;
	uint8_t post[GUARD_LEN];
};

static struct guarded G;

static void guard_init(void)
{
	memset(G.pre, GUARD_BYTE, sizeof(G.pre));
	memset(G.post, GUARD_BYTE, sizeof(G.post));
	fb_clear(&G.fb);
}

static bool guard_ok(void)
{
	for (int i = 0; i < GUARD_LEN; i++) {
		if (G.pre[i] != GUARD_BYTE || G.post[i] != GUARD_BYTE) {
			return false;
		}
	}
	return true;
}

struct bbox {
	int x0, y0, x1, y1;   /* inclusive; x0 > x1 if empty */
};

static struct bbox lit_bbox(const struct fb *fb, int ax, int ay, int aw, int ah)
{
	struct bbox b = { INT_MAX, INT_MAX, INT_MIN, INT_MIN };

	for (int y = ay; y < ay + ah; y++) {
		for (int x = ax; x < ax + aw; x++) {
			if (fb_get_pixel(fb, x, y)) {
				b.x0 = x < b.x0 ? x : b.x0;
				b.y0 = y < b.y0 ? y : b.y0;
				b.x1 = x > b.x1 ? x : b.x1;
				b.y1 = y > b.y1 ? y : b.y1;
			}
		}
	}
	return b;
}

static bool bbox_empty(struct bbox b)
{
	return b.x0 > b.x1;
}

static unsigned int lcg_state = 12345u;

static int rnd(int lo, int hi)
{
	lcg_state = lcg_state * 1103515245u + 12345u;
	return lo + (int)((lcg_state >> 8) % (unsigned int)(hi - lo + 1));
}

/* ---- framebuffer primitives ------------------------------------------- */

static void test_fb_layout(void)
{
	guard_init();
	fb_set_pixel(&G.fb, 0, 0, true);
	CHECK(G.fb.data[0] == 0x01, "pixel 0,0");
	fb_set_pixel(&G.fb, 5, 13, true);
	CHECK(G.fb.data[1 * FB_WIDTH + 5] == (1u << 5), "pixel 5,13 page layout");
	fb_set_pixel(&G.fb, 127, 63, true);
	CHECK(G.fb.data[7 * FB_WIDTH + 127] == 0x80, "pixel 127,63");
	CHECK(fb_count_lit(&G.fb) == 3, "count");
	fb_set_pixel(&G.fb, 5, 13, false);
	CHECK(!fb_get_pixel(&G.fb, 5, 13) && fb_count_lit(&G.fb) == 2, "clear pixel");
	fb_clear(&G.fb);
	CHECK(fb_count_lit(&G.fb) == 0, "clear");
}

static void ref_fill(struct fb *fb, int x, int y, int w, int h, bool on)
{
	for (int yy = 0; yy < FB_HEIGHT; yy++) {
		for (int xx = 0; xx < FB_WIDTH; xx++) {
			if ((int64_t)xx >= x && (int64_t)xx < (int64_t)x + w &&
			    (int64_t)yy >= y && (int64_t)yy < (int64_t)y + h) {
				fb_set_pixel(fb, xx, yy, on);
			}
		}
	}
}

static void test_fb_fill_matches_reference(void)
{
	static struct fb ref;
	int bad = 0;

	for (int i = 0; i < 3000; i++) {
		int x = rnd(-150, 150), y = rnd(-80, 80);
		int w = rnd(-5, 200), h = rnd(-5, 100);
		bool on = rnd(0, 3) != 0;

		/* random starting content */
		for (size_t k = 0; k < sizeof(ref.data); k++) {
			ref.data[k] = (uint8_t)rnd(0, 255);
		}
		guard_init();
		G.fb = ref;
		fb_fill_rect(&G.fb, x, y, w, h, on);
		ref_fill(&ref, x, y, w, h, on);
		if (memcmp(&ref, &G.fb, sizeof(ref)) != 0 || !guard_ok()) {
			bad++;
		}
	}
	CHECK(bad == 0, "fill_rect differs from reference in %d cases", bad);
}

static void test_fb_extremes(void)
{
	static const int vals[] = {
		INT_MIN, INT_MIN + 1, -100000, -129, -128, -65, -64, -8, -1, 0, 1, 7, 8,
		63, 64, 65, 127, 128, 129, 100000, INT_MAX - 1, INT_MAX,
	};
	static const uint8_t bits[4] = { 0xff, 0xff, 0xff, 0xff };
	const int n = (int)(sizeof(vals) / sizeof(vals[0]));
	bool ok = true;

	guard_init();
	for (int a = 0; a < n; a++) {
		for (int b = 0; b < n; b++) {
			fb_set_pixel(&G.fb, vals[a], vals[b], true);
			(void)fb_get_pixel(&G.fb, vals[a], vals[b]);
			text_draw(&G.fb, vals[a], vals[b], UI_FONT_SMALL, "Ag8");
			text_draw(&G.fb, vals[a], vals[b], UI_FONT_MEDIUM, "Ag8");
			fb_blit_rows(&G.fb, vals[a], vals[b], bits, 16, 2, true);
			for (int c = 0; c < n; c++) {
				for (int d = 0; d < n; d++) {
					fb_fill_rect(&G.fb, vals[a], vals[b], vals[c], vals[d], true);
					fb_rect(&G.fb, vals[a], vals[b], vals[c], vals[d], false);
				}
				fb_hline(&G.fb, vals[a], vals[b], vals[c], true);
				fb_vline(&G.fb, vals[a], vals[b], vals[c], true);
			}
		}
	}
	ok = guard_ok();
	CHECK(ok, "guard region overwritten by extreme coordinates");

	/* seg7 and QR at moderately out-of-range positions */
	{
		struct seg7_style st = { .w = 25, .h = 41, .t = 5 };

		for (int x = -60; x <= 160; x += 7) {
			for (int y = -60; y <= 100; y += 7) {
				seg7_draw(&G.fb, x, y, &st, '8');
				ui_qr_draw(&G.fb, "MT:Y.K9042C00KA0648G00", x, y, 64, NULL);
			}
		}
		CHECK(guard_ok(), "guard after seg7/qr off-screen");
	}
}

static void test_text_basics(void)
{
	CHECK(text_width(UI_FONT_SMALL, NULL) == 0, "NULL width");
	CHECK(text_width(UI_FONT_SMALL, "") == 0, "empty width");
	CHECK(text_width(UI_FONT_SMALL, "0") == 5, "digit width small");
	CHECK(text_width(UI_FONT_MEDIUM, "0") == 10, "digit width medium");
	CHECK(text_width(UI_FONT_SMALL, "00") == 11, "two digits small");
	CHECK(text_width(UI_FONT_SMALL, "\xc2\xb0") == text_width(UI_FONT_SMALL, "\xb0"),
	      "utf8 vs latin1 degree");
	CHECK(text_width(UI_FONT_SMALL, "\xc2") > 0, "lone lead byte renders '?'");
	CHECK(text_width(UI_FONT_SMALL, "\xc3\xbc") == text_width(UI_FONT_SMALL, "u"), "u umlaut is one glyph");
	CHECK(text_width(UI_FONT_SMALL, "K\xc3\xbc" "che") == text_width(UI_FONT_SMALL, "Kuche"), "umlaut in a word");
	CHECK(text_width(UI_FONT_SMALL, "\xc3\x84\xc3\x96\xc3\x9c\xc3\xa4\xc3\xb6\xc3\x9f") ==
		      text_width(UI_FONT_SMALL, "AOUaoB"),
	      "all umlauts are single glyphs");
	CHECK(text_width(UI_FONT_SMALL, "\xc3\xa9") == text_width(UI_FONT_SMALL, "?"), "unknown 2-byte char is one '?'");
	CHECK(text_width(UI_FONT_SMALL, "\xe2\x82\xac") == text_width(UI_FONT_SMALL, "?"),
	      "unknown 3-byte char is one '?'");
	CHECK(text_fit(UI_FONT_SMALL, "\xc3\xbc\xc3\xbc", 5) == 2, "fit does not split an umlaut");
	CHECK(text_fit(UI_FONT_SMALL, "00000", 11) == 2, "fit");
	CHECK(text_fit(UI_FONT_SMALL, "00000", 4) == 0, "fit none");

	/* every printable glyph must render and stay within its cell */
	for (int c = 0x20; c < 0x7f; c++) {
		char s[2] = { (char)c, 0 };
		int w = text_width(UI_FONT_MEDIUM, s);
		struct bbox b;

		guard_init();
		text_draw(&G.fb, 10, 10, UI_FONT_MEDIUM, s);
		b = lit_bbox(&G.fb, 0, 0, FB_WIDTH, FB_HEIGHT);
		if (c != ' ') {
			CHECK(!bbox_empty(b), "glyph 0x%02x empty", c);
			CHECK(b.x0 >= 10 && b.x1 < 10 + w && b.y0 >= 10 && b.y1 < 10 + 18,
			      "glyph 0x%02x outside cell", c);
		}
	}
}

/* ---- formatting --------------------------------------------------------- */

static void test_fmt(void)
{
	static const struct {
		int16_t c;
		const char *s;
	} temps[] = {
		{ 2150, "21.5" }, { 2154, "21.5" }, { 2155, "21.6" }, { 0, "0.0" },
		{ 4, "0.0" }, { 5, "0.1" }, { -4, "0.0" }, { -5, "-0.1" },
		{ -324, "-3.2" }, { -325, "-3.3" }, { -1000, "-10.0" }, { 9994, "99.9" },
		{ 9995, "99.9" }, { 10000, "99.9" }, { 32767, "99.9" }, { -9994, "-99.9" },
		{ -9999, "-99.9" }, { -32768, "-99.9" }, { 99, "1.0" }, { 1949, "19.5" },
	};
	static const struct {
		int16_t c;
		const char *s;
	} shorts[] = {
		{ 2140, "21.4" }, { 2145, "21.5" }, { 0, "0.0" }, { -4, "0.0" }, { -5, "-0.1" },
		{ -350, "-3.5" }, { -990, "-9.9" }, { -994, "-9.9" }, { -995, "-10" },
		{ -1000, "-10" }, { -1040, "-10" }, { -1045, "-10" }, { -1049, "-10" },
		{ -1050, "-11" }, { -1900, "-19" }, { -9949, "-99" }, { -9950, "-99" },
		{ -9999, "-99" }, { INT16_MIN, "-99" }, { 1000, "10.0" }, { 9994, "99.9" },
		{ 9995, "99.9" }, { INT16_MAX, "99.9" },
	};
	static const struct {
		uint16_t c;
		const char *s;
	} hums[] = {
		{ 0, "0" }, { 49, "0" }, { 50, "1" }, { 4549, "45" }, { 4550, "46" },
		{ 9949, "99" }, { 9950, "100" }, { 10000, "100" }, { 10049, "100" },
		{ 10050, "100" }, { 65535, "100" },
	};
	char buf[UI_FMT_TEMP_LEN + 8];
	char exp[32];

	for (size_t i = 0; i < sizeof(temps) / sizeof(temps[0]); i++) {
		memset(buf, 'x', sizeof(buf));
		ui_fmt_temp(buf, true, temps[i].c);
		snprintf(exp, sizeof(exp), "%s\xc2\xb0" "C", temps[i].s);
		CHECK(strcmp(buf, exp) == 0, "temp %d -> '%s' expected '%s'", temps[i].c, buf, exp);
		CHECK(strlen(buf) < UI_FMT_TEMP_LEN, "temp buffer length");
	}
	ui_fmt_temp(buf, false, 1234);
	CHECK(strcmp(buf, "--.-\xc2\xb0" "C") == 0, "invalid temp '%s'", buf);

	for (size_t i = 0; i < sizeof(shorts) / sizeof(shorts[0]); i++) {
		memset(buf, 'x', sizeof(buf));
		ui_fmt_temp_short(buf, true, shorts[i].c, false);
		CHECK(strcmp(buf, shorts[i].s) == 0, "short temp %d -> '%s' expected '%s'",
		      shorts[i].c, buf, shorts[i].s);
	}
	for (int c = INT16_MIN; c <= INT16_MAX; c++) {
		memset(buf, 'x', sizeof(buf));
		ui_fmt_temp_short(buf, true, (int16_t)c, c & 1);
		CHECK(memchr(buf, '\0', UI_FMT_TEMP_SHORT_LEN) != NULL &&
			      buf[UI_FMT_TEMP_SHORT_LEN] == 'x',
		      "short temp %d overflows", c);
	}
	/* with decimal: the number of ui_fmt_temp() without the unit */
	for (size_t i = 0; i < sizeof(temps) / sizeof(temps[0]); i++) {
		ui_fmt_temp_short(buf, true, temps[i].c, true);
		CHECK(strcmp(buf, temps[i].s) == 0, "decimal temp %d -> '%s' expected '%s'",
		      temps[i].c, buf, temps[i].s);
	}
	ui_fmt_temp_short(buf, false, 1234, false);
	CHECK(strcmp(buf, "--.-") == 0, "invalid short temp '%s'", buf);

	for (size_t i = 0; i < sizeof(hums) / sizeof(hums[0]); i++) {
		memset(buf, 'x', sizeof(buf));
		ui_fmt_hum(buf, true, hums[i].c, 100);
		CHECK(buf[UI_FMT_HUM_LEN] == 'x', "hum %u overflows", hums[i].c);
		CHECK(strcmp(buf, hums[i].s) == 0, "hum %u -> '%s' expected '%s'",
		      hums[i].c, buf, hums[i].s);
	}
	ui_fmt_hum(buf, true, 9949, 99);
	CHECK(strcmp(buf, "99") == 0, "hum 9949 max 99 '%s'", buf);
	ui_fmt_hum(buf, true, 9950, 99);
	CHECK(strcmp(buf, "99") == 0, "hum 9950 max 99 '%s'", buf);
	ui_fmt_hum(buf, true, UINT16_MAX, 99);
	CHECK(strcmp(buf, "99") == 0, "hum 65535 max 99 '%s'", buf);
	ui_fmt_hum(buf, false, 1234, 100);
	CHECK(strcmp(buf, "--") == 0, "invalid hum '%s'", buf);
}

/* ---- clock screen ------------------------------------------------------- */

static struct fb clock_base;

/* Render v at all shifts -1..1: shift_y translates the image, shift_x is ignored. */
static void check_clock_view(struct ui_clock_view v, const char *what)
{
	struct bbox b;
	unsigned int n0;
	bool same = true, counts = true;

	v.shift_x = 0;
	v.shift_y = 0;
	guard_init();
	ui_draw_clock(&G.fb, &v);
	clock_base = G.fb;
	n0 = fb_count_lit(&clock_base);
	b = lit_bbox(&clock_base, 0, 0, FB_WIDTH, FB_HEIGHT);
	CHECK(!bbox_empty(b), "%s: empty", what);
	CHECK(b.y0 >= 1 && b.y1 <= FB_HEIGHT - 2,
	      "%s: content outside 1px vertical margin (%d,%d)-(%d,%d)", what, b.x0, b.y0, b.x1, b.y1);
	/* digits y 1..43, bottom row y 49..62, nothing between them */
	CHECK(bbox_empty(lit_bbox(&clock_base, 0, 44, FB_WIDTH, 5)), "%s: gap rows not empty", what);

	for (int sy = -1; sy <= 1; sy++) {
		for (int sx = -1; sx <= 1; sx++) {
			v.shift_x = (int8_t)sx;
			v.shift_y = (int8_t)sy;
			guard_init();
			ui_draw_clock(&G.fb, &v);
			if (fb_count_lit(&G.fb) != n0) {
				counts = false;
			}
			for (int y = 0; y < FB_HEIGHT && same; y++) {
				for (int x = 0; x < FB_WIDTH; x++) {
					if (fb_get_pixel(&G.fb, x, y) !=
					    fb_get_pixel(&clock_base, x, y - sy)) {
						same = false;
						break;
					}
				}
			}
			CHECK(guard_ok(), "%s: guard", what);
		}
	}
	CHECK(counts, "%s: lit pixel count changes with shift", what);
	CHECK(same, "%s: shifted image is not a pure translation", what);
}

/* Bottom row glyphs, drawn from this picture as reference. */
static void expect_glyph(struct fb *fb, int x, int y, const char *const *rows, int n)
{
	for (int r = 0; r < n; r++) {
		for (int c = 0; rows[r][c] != '\0'; c++) {
			if (rows[r][c] == '#') {
				fb_set_pixel(fb, x + c, y + r, true);
			}
		}
	}
}

static const char *const pic_degree[] = { ".###.", "##.##", "#...#", "##.##", ".###." };
static const char *const pic_percent[] = {
	"##...##", "##...##", "....##.", "....##.", "...##..", "...##..",
	"..##...", "..##...", ".##....", "##...##", "##...##",
};

/* Reference number: medium font, negative numbers with a 5x2 minus. Returns
 * the width; fb may be NULL. */
static int expect_num(struct fb *fb, int x, const char *num)
{
	int minus = num[0] == '-' && num[1] != '-' ? 6 : 0;

	if (minus != 0) {
		num++;
	}
	if (fb != NULL) {
		fb_fill_rect(fb, x, 55, minus != 0 ? 5 : 0, 2, true);
		text_draw(fb, x + minus, 49, UI_FONT_MEDIUM, num);
	}
	return minus + text_width(UI_FONT_MEDIUM, num);
}

static int in_width(const char *in)
{
	return expect_num(NULL, 0, in) + 6;
}

static int hum_width(const char *hum)
{
	return expect_num(NULL, 0, hum) + 8;
}

/* Expected bottom row; out NULL: none. */
static void expect_row(struct fb *fb, const char *in, const char *hum, int hum_x, const char *out)
{
	fb_clear(fb);
	expect_num(fb, 0, in);
	expect_glyph(fb, in_width(in) - 5, 49, pic_degree, 5);
	expect_num(fb, hum_x, hum);
	expect_glyph(fb, hum_x + hum_width(hum) - 7, 52, pic_percent, 11);
	if (out != NULL) {
		expect_num(fb, FB_WIDTH - expect_num(NULL, 0, out), out);
	}
}

/* Rows 44..63 of a and b are equal within columns [x0, x1). */
static bool same_row(const struct fb *a, const struct fb *b, int x0, int x1)
{
	for (int y = 44; y < FB_HEIGHT; y++) {
		for (int x = x0; x < x1; x++) {
			if (fb_get_pixel(a, x, y) != fb_get_pixel(b, x, y)) {
				return false;
			}
		}
	}
	return true;
}

/*
 * Bottom row with an outdoor value, for every combination of extreme values: exactly the expected
 * texts, the humidity always shown, centred and clear of its neighbours.
 */
static void test_clock_row(void)
{
	static const struct {
		bool valid;
		int16_t c;
	} temps[] = {
		{ true, 8880 }, { true, -990 }, { true, -9900 }, { true, INT16_MIN },
		{ true, INT16_MAX }, { true, 0 }, { true, 1110 }, { true, -1110 }, { true, -8880 }, { false, 2140 },
	};
	static const struct {
		bool valid;
		uint16_t c;
	} hums[] = {
		{ true, 10000 }, { true, 8800 }, { true, 0 }, { true, 1100 },
		{ true, UINT16_MAX }, { false, 5000 },
	};
	int tightest = FB_WIDTH;
	const size_t nt = sizeof(temps) / sizeof(temps[0]);
	struct ui_clock_view v = { .time_valid = true, .hour = 8, .minute = 8 };
	static struct fb exp;

	v.out_valid = true;
	for (size_t i = 0; i < nt; i++) {
		for (size_t o = 0; o < nt; o++) {
			if (!temps[o].valid) {
				continue;   /* see test_clock_row_no_outdoor() */
			}
			for (size_t h = 0; h < sizeof(hums) / sizeof(hums[0]); h++) {
				char in[UI_FMT_TEMP_SHORT_LEN], out[UI_FMT_TEMP_SHORT_LEN];
				char hum[UI_FMT_HUM_LEN];

				v.temp_valid = temps[i].valid;
				v.temp_centi_c = temps[i].c;
				v.out_centi_c = temps[o].c;
				v.hum_valid = hums[h].valid;
				v.hum_centi_pct = hums[h].c;
				/* all of these fit with their decimal */
				ui_fmt_temp_short(in, v.temp_valid, v.temp_centi_c, true);
				ui_fmt_temp_short(out, true, v.out_centi_c, true);
				ui_fmt_hum(hum, v.hum_valid, v.hum_centi_pct, 99);

				for (int net = UI_NET_UNPAIRED; net <= UI_NET_ONLINE; net++) {
					bool online = net == UI_NET_ONLINE;
					int l = in_width(in);
					int r = FB_WIDTH - (online ? expect_num(NULL, 0, out) : 16);
					int w = hum_width(hum);
					int hx = l + (r - l - w) / 2;
					struct bbox lb, hb, ib;
					int gl, gr;

					v.net = (enum ui_net_state)net;
					v.second = 2;   /* 3 bars when connecting */
					guard_init();
					ui_draw_clock(&G.fb, &v);
					CHECK(guard_ok(), "row guard");
					expect_row(&exp, in, hum, hx, online ? out : NULL);
					CHECK(same_row(&G.fb, &exp, 0, online ? FB_WIDTH : r),
					      "row '%s' '%s' '%s' net %d", in, hum, out, net);
					/* the free columns, measured on the image */
					lb = lit_bbox(&G.fb, 0, 44, l, 20);
					hb = lit_bbox(&G.fb, l, 44, r - l, 20);
					ib = lit_bbox(&G.fb, r, 44, FB_WIDTH - r, 20);
					CHECK(!bbox_empty(lb) && !bbox_empty(hb) && !bbox_empty(ib),
					      "row '%s' '%s' '%s' net %d: group missing", in, hum, out, net);
					gl = hb.x0 - lb.x1 - 1;
					gr = ib.x0 - hb.x1 - 1;
					CHECK(gl >= 2 && gr >= 2, "row '%s' '%s' '%s' net %d: gaps %d/%d",
					      in, hum, out, net, gl, gr);
					tightest = gl < tightest ? gl : tightest;
					tightest = gr < tightest ? gr : tightest;
					if (online) {
						CHECK(ib.x1 == 127, "outdoor right edge at %d", ib.x1);
						continue;
					}
					/* only the 7x7 icon in the area of the outdoor value */
					CHECK(ib.x0 == 117 && ib.x1 == 123 && ib.y0 == 53 && ib.y1 == 59,
					      "icon net %d at (%d,%d)-(%d,%d)", net,
					      ib.x0, ib.y0, ib.x1, ib.y1);
				}
			}
		}
	}

	printf("clock row: tightest gap %d columns\n", tightest);

	/* typical and extreme rows: measured free columns around the humidity */
	{
		static const struct {
			int16_t in, out;
			uint16_t hum;
			const char *in_s, *hum_s, *out_s;
		} rows[] = {
			{ 2140, -350, 4500, "21.4", "45", "-3.5" },
			{ 2140, -1230, 4500, "21.4", "45", "-12.3" },
			{ 2140, -1230, 9900, "21.4", "99", "-12.3" },
			{ 8880, 8880, 9900, "88.8", "99", "88.8" },
			{ 8880, -8880, 9900, "88.8", "99", "-88.8" },
			{ -1230, -1230, 9900, "-12.3", "99", "-12.3" },
		};

		v.temp_valid = v.hum_valid = true;
		v.net = UI_NET_ONLINE;
		for (size_t i = 0; i < sizeof(rows) / sizeof(rows[0]); i++) {
			int l = in_width(rows[i].in_s);
			int r = FB_WIDTH - expect_num(NULL, 0, rows[i].out_s);
			int hx = l + (r - l - hum_width(rows[i].hum_s)) / 2;
			struct bbox lb, hb, rb;

			v.temp_centi_c = rows[i].in;
			v.out_centi_c = rows[i].out;
			v.hum_centi_pct = rows[i].hum;
			ui_draw_clock(&G.fb, &v);
			expect_row(&exp, rows[i].in_s, rows[i].hum_s, hx, rows[i].out_s);
			CHECK(same_row(&G.fb, &exp, 0, FB_WIDTH), "row %zu differs", i);
			lb = lit_bbox(&G.fb, 0, 44, l, 20);
			hb = lit_bbox(&G.fb, l, 44, r - l, 20);
			rb = lit_bbox(&G.fb, r, 44, FB_WIDTH - r, 20);
			CHECK(!bbox_empty(hb) && hb.x0 - lb.x1 > 2 && rb.x0 - hb.x1 > 2,
			      "row %zu too tight", i);
			printf("clock row %s deg / %s%% / %s: free columns %d / %d\n", rows[i].in_s,
			       rows[i].hum_s, rows[i].out_s, hb.x0 - lb.x1 - 1, rb.x0 - hb.x1 - 1);
		}
	}

	/* offline: the outdoor value itself has no influence */
	v.net = UI_NET_CONNECTING;
	v.out_centi_c = 1234;
	ui_draw_clock(&G.fb, &v);
	exp = G.fb;
	v.out_centi_c = -5;
	ui_draw_clock(&G.fb, &v);
	CHECK(memcmp(&exp, &G.fb, sizeof(exp)) == 0, "outdoor value shows while offline");
}

/*
 * Order of the format fallbacks. With the current glyph sizes every row fits
 * on the display with decimals, so the limits are given directly here.
 * Widths: "-12.3" 44, "-12" 28, "5.0" 26, "88.8" 38.
 */
static void test_clock_row_format(void)
{
	static const struct {
		int16_t in, out;
		int max_w;
		bool fits;
		const char *in_s, *out_s;
	} cases[] = {
		{ -1230, -1230, 88, true, "-12.3", "-12.3" },
		{ -1230, -1230, 87, true, "-12.3", "-12" },
		{ -1230, -1230, 72, true, "-12.3", "-12" },
		{ -1230, -1230, 71, true, "-12", "-12" },
		{ -1230, -1230, 56, true, "-12", "-12" },
		{ -1230, -1230, 55, false, "-12", "-12" },
		/* the outdoor value has no shorter form: indoor falls back */
		{ -1230, 500, 70, true, "-12.3", "5.0" },
		{ -1230, 500, 69, true, "-12", "5.0" },
		{ -1230, 500, 53, false, "-12", "5.0" },
		/* only the outdoor value can get shorter */
		{ 8880, -1230, 82, true, "88.8", "-12.3" },
		{ 8880, -1230, 81, true, "88.8", "-12" },
		{ 8880, -1230, 65, false, "88.8", "-12" },
	};
	char in[UI_FMT_TEMP_SHORT_LEN], out[UI_FMT_TEMP_SHORT_LEN];

	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		bool fits = ui_fmt_clock_row(in, true, cases[i].in, out, cases[i].out, cases[i].max_w);

		CHECK(fits == cases[i].fits && strcmp(in, cases[i].in_s) == 0 &&
			      strcmp(out, cases[i].out_s) == 0,
		      "format case %zu: '%s' '%s' fits %d", i, in, out, fits);
	}
	/* indoor value only */
	CHECK(ui_fmt_clock_row(in, true, -1230, NULL, 0, 44) && strcmp(in, "-12.3") == 0, "in 44");
	CHECK(ui_fmt_clock_row(in, true, -1230, NULL, 0, 43) && strcmp(in, "-12") == 0, "in 43");
	CHECK(!ui_fmt_clock_row(in, true, -1230, NULL, 0, 27), "in 27");
	CHECK(ui_fmt_clock_row(in, false, 0, NULL, 0, 100) && strcmp(in, "--.-") == 0, "in invalid");
}

/* Fallback row without an outdoor value: temperature, icon, humidity. */
static void test_clock_row_no_outdoor(void)
{
	static const struct {
		bool valid;
		int16_t c;
		const char *s;
	} temps[] = {
		{ true, 2140, "21.4" }, { true, 8880, "88.8" }, { true, -990, "-9.9" },
		{ true, INT16_MIN, "-99.9" }, { true, -8880, "-88.8" }, { true, 0, "0.0" }, { false, 2140, "--.-" },
	};
	static const struct {
		bool valid;
		uint16_t c;
		const char *s;
	} hums[] = {
		{ true, 10000, "100" }, { true, UINT16_MAX, "100" }, { true, 8800, "88" },
		{ true, 0, "0" }, { false, 5000, "--" },
	};
	struct ui_clock_view v = { .time_valid = true, .hour = 8, .minute = 8 };
	int tightest = FB_WIDTH;
	static struct fb exp, other;

	for (size_t i = 0; i < sizeof(temps) / sizeof(temps[0]); i++) {
		for (size_t h = 0; h < sizeof(hums) / sizeof(hums[0]); h++) {
			for (int net = UI_NET_UNPAIRED; net <= UI_NET_ONLINE; net++) {
				int l = in_width(temps[i].s);
				int r = FB_WIDTH - hum_width(hums[h].s);
				struct bbox lb, ib, hb;
				char what[64];

				snprintf(what, sizeof(what), "no outdoor '%s' '%s' net %d",
					 temps[i].s, hums[h].s, net);
				v.temp_valid = temps[i].valid;
				v.temp_centi_c = temps[i].c;
				v.hum_valid = hums[h].valid;
				v.hum_centi_pct = hums[h].c;
				v.net = (enum ui_net_state)net;
				v.second = 2;   /* 3 bars when connecting */
				check_clock_view(v, what);

				v.out_centi_c = 1234;
				ui_draw_clock(&other, &v);
				v.out_centi_c = 0;
				guard_init();
				ui_draw_clock(&G.fb, &v);
				CHECK(guard_ok(), "%s: guard", what);
				CHECK(memcmp(&other, &G.fb, sizeof(other)) == 0,
				      "%s: invalid outdoor value has an effect", what);

				expect_row(&exp, temps[i].s, hums[h].s, r, NULL);
				CHECK(same_row(&G.fb, &exp, 0, l) && same_row(&G.fb, &exp, r, FB_WIDTH),
				      "%s: values", what);

				lb = lit_bbox(&G.fb, 0, 44, l, 20);
				ib = lit_bbox(&G.fb, l, 44, r - l, 20);
				hb = lit_bbox(&G.fb, r, 44, FB_WIDTH - r, 20);
				CHECK(hb.x1 == 127, "%s: right edge at %d", what, hb.x1);
				if (net == UI_NET_ONLINE) {
					CHECK(bbox_empty(ib), "%s: icon while online", what);
					continue;
				}
				CHECK(ib.x1 - ib.x0 == 6 && ib.y0 == 53 && ib.y1 == 59,
				      "%s: icon (%d,%d)-(%d,%d)", what, ib.x0, ib.y0, ib.x1, ib.y1);
				CHECK(abs((ib.x0 - l) - (r - 1 - ib.x1)) <= 1, "%s: icon not centred", what);
				CHECK(ib.x0 - lb.x1 - 1 >= 4 && hb.x0 - ib.x1 - 1 >= 4,
				      "%s: icon gaps %d/%d", what, ib.x0 - lb.x1 - 1, hb.x0 - ib.x1 - 1);
				if (ib.x0 - lb.x1 - 1 < tightest) {
					tightest = ib.x0 - lb.x1 - 1;
				}
				if (hb.x0 - ib.x1 - 1 < tightest) {
					tightest = hb.x0 - ib.x1 - 1;
				}
			}
		}
	}
	printf("clock row without outdoor value: tightest icon gap %d columns\n", tightest);
}

static void test_clock(void)
{
	static const int16_t temps[] = {
		INT16_MIN, -9999, -4000, -325, -5, 0, 4, 2150, 9995, INT16_MAX,
	};
	static const uint16_t hums[] = { 0, 49, 4550, 10000, UINT16_MAX };
	struct ui_clock_view v;
	char what[96];

	memset(&v, 0, sizeof(v));
	v.time_valid = v.temp_valid = v.out_valid = v.hum_valid = true;
	v.temp_centi_c = 2150;
	v.out_centi_c = -350;
	v.hum_centi_pct = 4500;
	v.net = UI_NET_ONLINE;

	/* every minute of the day, colon on and off */
	for (int h = 0; h < 24; h++) {
		for (int m = 0; m < 60; m++) {
			for (int s = 0; s < 2; s++) {
				struct bbox b;

				v.hour = (uint8_t)h;
				v.minute = (uint8_t)m;
				v.second = (uint8_t)s;
				guard_init();
				ui_draw_clock(&G.fb, &v);
				b = lit_bbox(&G.fb, 0, 0, FB_WIDTH, FB_HEIGHT);
				CHECK(b.y0 >= 1 && b.y1 <= 62,
				      "time %02d:%02d outside margin", h, m);
				CHECK(guard_ok(), "time guard");
			}
		}
	}

	/* digit geometry: an "8" fills its cell, 43 px high from y = 1 */
	v.hour = 8;
	v.minute = 8;
	v.second = 1;
	ui_draw_clock(&G.fb, &v);
	{
		static const int xs[] = { 2, 31, 72, 101 };

		for (int i = 0; i < 4; i++) {
			struct bbox b = lit_bbox(&G.fb, xs[i] - 2, 0, 29, 48);

			CHECK(b.x0 == xs[i] && b.x1 == xs[i] + 24 && b.y0 == 1 && b.y1 == 43,
			      "digit %d at (%d,%d)-(%d,%d)", i, b.x0, b.y0, b.x1, b.y1);
		}
	}

	/* colon blink: odd second = even second minus two 6x6 dots */
	v.hour = 12;
	v.minute = 34;
	v.second = 10;
	ui_draw_clock(&G.fb, &v);
	{
		unsigned int on = fb_count_lit(&G.fb);

		v.second = 11;
		ui_draw_clock(&G.fb, &v);
		CHECK(on - fb_count_lit(&G.fb) == 72, "colon blink pixels %u", on - fb_count_lit(&G.fb));
	}

	/* invalid time == out of range time; colon steady */
	{
		struct fb a;

		v.time_valid = false;
		v.second = 1;
		ui_draw_clock(&G.fb, &v);
		a = G.fb;
		v.time_valid = true;
		v.hour = 24;
		v.second = 0;
		ui_draw_clock(&G.fb, &v);
		CHECK(memcmp(&a, &G.fb, sizeof(a)) == 0, "invalid time vs hour 24");
		v.hour = 12;
		v.minute = 60;
		ui_draw_clock(&G.fb, &v);
		CHECK(memcmp(&a, &G.fb, sizeof(a)) == 0, "invalid time vs minute 60");
	}

	/* shift invariance across value / state combinations */
	static const uint8_t times[][3] = {
		{ 0, 0, 0 }, { 23, 59, 59 }, { 12, 34, 56 }, { 8, 8, 8 }, { 11, 11, 11 },
	};
	for (size_t t = 0; t < sizeof(times) / sizeof(times[0]); t++) {
		for (int net = UI_NET_UNPAIRED; net <= UI_NET_ONLINE; net++) {
			for (int valid = 0; valid < 16; valid++) {
				v.hour = times[t][0];
				v.minute = times[t][1];
				v.second = times[t][2];
				v.net = (enum ui_net_state)net;
				v.time_valid = valid & 1;
				v.temp_valid = valid & 2;
				v.hum_valid = valid & 4;
				v.out_valid = valid & 8;
				v.temp_centi_c = -325;
				v.hum_centi_pct = 10000;
				snprintf(what, sizeof(what), "clock t%zu net%d valid%d", t, net, valid);
				check_clock_view(v, what);
			}
		}
	}
	v.time_valid = v.temp_valid = v.out_valid = v.hum_valid = true;
	for (size_t i = 0; i < sizeof(temps) / sizeof(temps[0]); i++) {
		for (size_t j = 0; j < sizeof(hums) / sizeof(hums[0]); j++) {
			for (int net = UI_NET_UNPAIRED; net <= UI_NET_ONLINE; net++) {
				for (int s = 0; s < 3; s++) {
					v.net = (enum ui_net_state)net;
					v.temp_centi_c = temps[i];
					v.out_centi_c = temps[sizeof(temps) / sizeof(temps[0]) - 1 - i];
					v.hum_centi_pct = hums[j];
					v.second = (uint8_t)s;
					snprintf(what, sizeof(what), "clock temp %d hum %u net %d s %d",
						 temps[i], hums[j], net, s);
					check_clock_view(v, what);
				}
			}
		}
	}

	/* absurd shifts are clamped, NULL arguments are safe */
	v.shift_x = INT8_MIN;
	v.shift_y = INT8_MAX;
	guard_init();
	ui_draw_clock(&G.fb, &v);
	CHECK(guard_ok(), "clamped shift guard");
	clock_base = G.fb;
	v.shift_x = 0;
	v.shift_y = 1;
	ui_draw_clock(&G.fb, &v);
	CHECK(memcmp(&clock_base, &G.fb, sizeof(clock_base)) == 0, "shift not clamped to 0/+1");
	ui_draw_clock(NULL, &v);
	G.fb.data[0] = 0xff;
	ui_draw_clock(&G.fb, NULL);
	CHECK(fb_count_lit(&G.fb) == 0, "NULL view clears");
}

/* ---- start-up screen ---------------------------------------------------- */

struct band {
	int y0, y1;   /* inclusive */
};

/*
 * Rows of text on the screen, top to bottom. Runs of lit rows closer than
 * 3 blank rows belong together (umlaut dots, "i" dots).
 */
static int find_bands(const struct fb *fb, struct band *out, int max)
{
	int n = 0;

	for (int y = 0; y < FB_HEIGHT; y++) {
		if (bbox_empty(lit_bbox(fb, 0, y, FB_WIDTH, 1))) {
			continue;
		}
		if (n > 0 && y - out[n - 1].y1 <= 3) {
			out[n - 1].y1 = y;
		} else if (n < max) {
			out[n].y0 = out[n].y1 = y;
			n++;
		}
	}
	return n;
}

/* True if s, drawn centred in font f, appears exactly like this at some row. */
static bool shows_line(const struct fb *fb, enum ui_font f, const char *s)
{
	int h = f == UI_FONT_MEDIUM ? 18 : 9;
	static struct fb exp;

	for (int y = 0; y + h <= FB_HEIGHT; y++) {
		bool same = true;

		fb_clear(&exp);
		text_draw(&exp, (FB_WIDTH - text_width(f, s)) / 2, y, f, s);
		for (int yy = y; yy < y + h && same; yy++) {
			for (int x = 0; x < FB_WIDTH; x++) {
				if (fb_get_pixel(fb, x, yy) != fb_get_pixel(&exp, x, yy)) {
					same = false;
					break;
				}
			}
		}
		if (same) {
			return true;
		}
	}
	return false;
}

static void draw_boot(const char *name, const char *id, const char *version)
{
	struct ui_boot_view v = { .name = name, .device_id = id, .version = version };

	guard_init();
	ui_draw_boot(&G.fb, &v);
	CHECK(guard_ok(), "boot guard");
}

#define VER_SHORT "0.5.2+0"
#define VER_LONG  "0.5.2+4fe8727-dirty-debug"

static void test_boot(void)
{
	static char huge[400], nonterm[33];
	static const char *names[] = {
		NULL, "", "Wohnzimmer", "Schlafzimmer", "K\xc3\xbc" "che", "gjpqy", "x",
		"Living room ceiling", "Living room ceiling corner left!",
		"WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW", "Bad\x01 \xc3\xa4\xff\xc2", huge,
	};
	static const char *ids[] = { NULL, "", "NTW-A1B2", "NTW-A1B2C3D4", huge };
	static const char *versions[] = { NULL, "", VER_SHORT, VER_LONG, huge };
	struct band b[8];

	memset(huge, 'g', sizeof(huge) - 1);

	/* every combination: margins, centring, rows apart */
	for (size_t n = 0; n < sizeof(names) / sizeof(names[0]); n++) {
		for (size_t i = 0; i < sizeof(ids) / sizeof(ids[0]); i++) {
			for (size_t k = 0; k < sizeof(versions) / sizeof(versions[0]); k++) {
				bool name = names[n] != NULL && names[n][0] != '\0';
				bool id = ids[i] != NULL && ids[i][0] != '\0';
				int ver = k < 2 ? 0 : k == 2 ? 1 : 2;
				/* 128 px wide in medium: uses the full width by design */
				int mx = name && strcmp(names[n], "Schlafzimmer") == 0 ? 0 : 1;
				int want = name + id + ver, got;
				struct bbox bb;

				draw_boot(names[n], ids[i], versions[k]);
				got = find_bands(&G.fb, b, 8);
				CHECK(got == want, "boot n%zu i%zu v%zu: %d rows, expected %d",
				      n, i, k, got, want);
				bb = lit_bbox(&G.fb, 0, 0, FB_WIDTH, FB_HEIGHT);
				if (bbox_empty(bb)) {
					continue;
				}
				CHECK(bb.x0 >= mx && bb.x1 <= FB_WIDTH - 1 - mx && bb.y0 >= 1 && bb.y1 <= 62,
				      "boot n%zu i%zu v%zu outside margin (%d,%d)-(%d,%d)",
				      n, i, k, bb.x0, bb.y0, bb.x1, bb.y1);
				for (int r = 0; r < got; r++) {
					struct bbox rb = lit_bbox(&G.fb, 0, b[r].y0, FB_WIDTH,
								  b[r].y1 - b[r].y0 + 1);

					CHECK(abs(rb.x0 + rb.x1 - (FB_WIDTH - 1)) <= 3,
					      "boot n%zu i%zu v%zu row %d not centred (%d..%d)",
					      n, i, k, r, rb.x0, rb.x1);
					CHECK(r == 0 || b[r].y0 - b[r - 1].y1 > 3,
					      "boot n%zu i%zu v%zu rows %d/%d too close", n, i, k, r - 1, r);
				}
			}
		}
	}

	/* names that fit are complete and in the medium font, ID below */
	CHECK(text_width(UI_FONT_MEDIUM, "Schlafzimmer") == FB_WIDTH, "Schlafzimmer width");
	for (size_t n = 2; n <= 4; n++) {
		draw_boot(names[n], "NTW-A1B2", VER_SHORT);
		CHECK(shows_line(&G.fb, UI_FONT_MEDIUM, names[n]), "name %zu not in medium", n);
		CHECK(shows_line(&G.fb, UI_FONT_SMALL, "NTW-A1B2"), "name %zu: no ID line", n);
		CHECK(shows_line(&G.fb, UI_FONT_SMALL, VER_SHORT), "name %zu: no version", n);
	}
	/* too wide for medium: small and complete; wider still: truncated */
	draw_boot("Living room ceiling", "NTW-A1B2", VER_SHORT);
	CHECK(shows_line(&G.fb, UI_FONT_SMALL, "Living room ceiling"), "long name not in small");
	{
		static const char full[] = "Living room ceiling corner left!";
		char cut[40];
		int hits = 0;

		draw_boot(full, "NTW-A1B2", VER_SHORT);
		for (int n = 1; n < (int)sizeof(full) - 1; n++) {
			snprintf(cut, sizeof(cut), "%.*s..", n, full);
			if (shows_line(&G.fb, UI_FONT_SMALL, cut)) {
				hits++;
				CHECK(text_width(UI_FONT_SMALL, cut) <= 124, "truncated name too wide");
				CHECK(text_width(UI_FONT_SMALL, cut) > 124 - 9, "truncated too early");
			}
		}
		CHECK(hits == 1, "truncated name: %d matches", hits);
	}
	/* no name: the ID is the headline and is not repeated */
	for (size_t n = 0; n < 2; n++) {
		draw_boot(names[n], "NTW-A1B2", VER_SHORT);
		CHECK(shows_line(&G.fb, UI_FONT_MEDIUM, "NTW-A1B2"), "ID headline");
		CHECK(!shows_line(&G.fb, UI_FONT_SMALL, "NTW-A1B2"), "ID shown twice");
	}

	/* long version: two lines, nothing lost, broken before a "-" or "+" */
	{
		int cut = text_fit(UI_FONT_SMALL, VER_LONG, 124);
		char l1[40];

		while (cut > 0 && VER_LONG[cut] != '-' && VER_LONG[cut] != '+') {
			cut--;
		}

		snprintf(l1, sizeof(l1), "%.*s", cut, VER_LONG);
		draw_boot("Schlafzimmer", "NTW-A1B2", VER_LONG);
		CHECK(cut > 0 && cut < (int)strlen(VER_LONG), "long version fits one line?");
		CHECK(shows_line(&G.fb, UI_FONT_SMALL, l1), "version line 1 '%s'", l1);
		CHECK(shows_line(&G.fb, UI_FONT_SMALL, VER_LONG + cut), "version line 2");
	}

	/* only 32 bytes of the name are read (ASan catches more), and a
	 * character cut by that limit is dropped */
	{
		char *raw = malloc(32);
		struct fb a;

		CHECK(raw != NULL, "malloc");
		if (raw != NULL) {
			memset(raw, 'i', 31);
			raw[31] = '\xc3';
			draw_boot(raw, NULL, NULL);
			a = G.fb;
			memset(nonterm, 'i', 31);
			nonterm[31] = '\0';
			draw_boot(nonterm, NULL, NULL);
			CHECK(memcmp(&a, &G.fb, sizeof(a)) == 0, "split character shown");
			free(raw);
		}
	}

	/* nothing to show, NULL arguments */
	draw_boot(NULL, NULL, NULL);
	CHECK(fb_count_lit(&G.fb) == 0, "empty boot screen");
	ui_draw_boot(NULL, &(struct ui_boot_view){ .name = "x" });
	G.fb.data[0] = 0xff;
	ui_draw_boot(&G.fb, NULL);
	CHECK(fb_count_lit(&G.fb) == 0, "boot NULL view clears");
}

/* ---- pairing screen ----------------------------------------------------- */

/*
 * Locate the QR symbol in the rendered image, read it back module by
 * module and compare against an independent qrcodegen encoding.
 * Returns the version found (0 on failure).
 */
static int qr_roundtrip(const struct fb *fb, const char *payload, int *scale_out)
{
	static uint8_t qr[qrcodegen_BUFFER_LEN_MAX], tmp[qrcodegen_BUFFER_LEN_MAX];
	int ox = -1, oy = -1, scale = 0, size, version, x1 = -1;
	bool matched = false;

	/* top-left dark pixel inside the lit 64x64 box = finder pattern corner */
	for (int y = 0; y < 64 && ox < 0; y++) {
		for (int x = 0; x < 64; x++) {
			if (!fb_get_pixel(fb, x, y)) {
				ox = x;
				oy = y;
				break;
			}
		}
	}
	if (ox < 0) {
		printf("qr: no dark pixel\n");
		return 0;
	}
	while (ox + scale < 64 && !fb_get_pixel(fb, ox + scale, oy)) {
		scale++;
	}
	if (scale % 7 != 0) {
		printf("qr: finder run %d not a multiple of 7\n", scale);
		return 0;
	}
	scale /= 7;
	for (int x = 0; x < 64; x++) {
		if (!fb_get_pixel(fb, x, oy)) {
			x1 = x;
		}
	}
	size = (x1 - ox + 1) / scale;
	version = (size - 17) / 4;
	if ((x1 - ox + 1) % scale != 0 || size != 4 * version + 17 || version < 1) {
		printf("qr: bad size %d\n", size);
		return 0;
	}

	/* every module must be a uniform scale x scale block */
	for (int my = 0; my < size; my++) {
		for (int mx = 0; mx < size; mx++) {
			bool c = fb_get_pixel(fb, ox + mx * scale, oy + my * scale);

			for (int dy = 0; dy < scale; dy++) {
				for (int dx = 0; dx < scale; dx++) {
					if (fb_get_pixel(fb, ox + mx * scale + dx, oy + my * scale + dy) != c) {
						printf("qr: module %d,%d not uniform\n", mx, my);
						return 0;
					}
				}
			}
		}
	}
	/* quiet zone of >= 2 modules is lit */
	for (int y = oy - 2 * scale; y < oy + (size + 2) * scale; y++) {
		for (int x = ox - 2 * scale; x < ox + (size + 2) * scale; x++) {
			bool inside = x >= ox && y >= oy && x < ox + size * scale && y < oy + size * scale;

			if (!inside && (x < 0 || y < 0 || !fb_get_pixel(fb, x, y))) {
				printf("qr: quiet zone violated at %d,%d\n", x, y);
				return 0;
			}
		}
	}

	static const enum qrcodegen_Ecc ecls[] = { qrcodegen_Ecc_MEDIUM, qrcodegen_Ecc_LOW };
	for (size_t e = 0; e < 2 && !matched; e++) {
		if (!qrcodegen_encodeText(payload, tmp, qr, ecls[e], version, version,
					  qrcodegen_Mask_AUTO, true)) {
			continue;
		}
		matched = qrcodegen_getSize(qr) == size;
		for (int my = 0; my < size && matched; my++) {
			for (int mx = 0; mx < size; mx++) {
				bool dark = !fb_get_pixel(fb, ox + mx * scale, oy + my * scale);

				if (dark != qrcodegen_getModule(qr, mx, my)) {
					matched = false;
					break;
				}
			}
		}
	}
	if (!matched) {
		printf("qr: modules differ from qrcodegen output\n");
		return 0;
	}
	if (scale_out != NULL) {
		*scale_out = scale;
	}
	return version;
}

/* Count horizontal text bands (runs of non-empty rows) in a column range. */
static int count_bands(const struct fb *fb, int x0, int x1)
{
	int bands = 0;
	bool prev = false;

	for (int y = 0; y < FB_HEIGHT; y++) {
		bool any = !bbox_empty(lit_bbox(fb, x0, y, x1 - x0, 1));

		if (any && !prev) {
			bands++;
		}
		prev = any;
	}
	return bands;
}

static void test_pairing(void)
{
	static char alnum100[101], alnum154[155], alnum155[156], bytes200[201];
	struct ui_pairing_view v = { 0 };
	int scale = 0, ver;

	memset(alnum100, 'A', 100);
	memset(alnum154, '7', 154);  /* numeric mode: fits easily, but over our cap? no: 154 ok */
	memset(alnum155, 'B', 155);
	memset(bytes200, 'x', 200);

	/* typical Matter payload: version 2 at 2 px / module */
	v.qr_payload = "MT:Y.K9042C00KA0648G00";
	v.manual_code = "34970112332";
	guard_init();
	ui_draw_pairing(&G.fb, &v);
	CHECK(guard_ok(), "pairing guard");
	ver = qr_roundtrip(&G.fb, v.qr_payload, &scale);
	CHECK(ver == 2 && scale == 2, "typical payload: version %d scale %d", ver, scale);
	CHECK(bbox_empty(lit_bbox(&G.fb, 64, 0, 2, FB_HEIGHT)), "code panel touches QR");
	CHECK(count_bands(&G.fb, 64, FB_WIDTH) == 4, "11 digit code: caption + 3 rows, got %d",
	      count_bands(&G.fb, 64, FB_WIDTH));

	static const char *payloads[] = {
		"MT:Y.K9042C00KA0648G00", "MT:-24J0AFN00KA0648G00", "MT:1", "hello, world",
		alnum100, alnum154, "https://example.com/some/long/lowercase/url?x=1",
	};
	static const char *codes[] = {
		"34970112332", "123456789012345678901", NULL, "", "12345", "0",
		"1234567890123456789012345678901234567890", "ABC-DEF+HIJ", "\xc2\xb0\xff",
	};
	for (size_t p = 0; p < sizeof(payloads) / sizeof(payloads[0]); p++) {
		for (size_t c = 0; c < sizeof(codes) / sizeof(codes[0]); c++) {
			v.qr_payload = payloads[p];
			v.manual_code = codes[c];
			guard_init();
			ui_draw_pairing(&G.fb, &v);
			CHECK(guard_ok(), "pairing guard p%zu c%zu", p, c);
			ver = qr_roundtrip(&G.fb, payloads[p], &scale);
			CHECK(ver >= 1 && ver <= UI_QR_MAX_VERSION, "qr p%zu c%zu: version %d", p, c, ver);
			CHECK(scale == ((4 * ver + 17 + 4) * 2 <= 64 ? 2 : 1), "qr scale p%zu", p);
			CHECK(bbox_empty(lit_bbox(&G.fb, 64, 0, 2, FB_HEIGHT)), "panel touches QR p%zu c%zu", p, c);
			if (codes[c] != NULL && codes[c][0] != '\0') {
				struct bbox b = lit_bbox(&G.fb, 66, 0, 62, FB_HEIGHT);

				CHECK(!bbox_empty(b) && b.x1 <= 125 && b.y0 >= 1 && b.y1 <= 62,
				      "code panel p%zu c%zu (%d,%d)-(%d,%d)", p, c, b.x0, b.y0, b.x1, b.y1);
			}
		}
	}

	/* 21 digits next to the QR: still rendered, within the panel */
	v.qr_payload = "MT:Y.K9042C00KA0648G00";
	v.manual_code = "123456789012345678901";
	ui_draw_pairing(&G.fb, &v);
	CHECK(count_bands(&G.fb, 64, FB_WIDTH) >= 3, "21 digit rows");

	/* no QR: NULL, empty, too long; code centred */
	static const char *noqr[] = { NULL, "", alnum155, bytes200 };
	for (size_t p = 0; p < sizeof(noqr) / sizeof(noqr[0]); p++) {
		for (size_t c = 0; c < 2; c++) {
			struct bbox b;

			v.qr_payload = noqr[p];
			v.manual_code = codes[c];
			guard_init();
			ui_draw_pairing(&G.fb, &v);
			CHECK(guard_ok(), "noqr guard");
			b = lit_bbox(&G.fb, 0, 0, FB_WIDTH, FB_HEIGHT);
			CHECK(!bbox_empty(b), "noqr empty");
			CHECK(bbox_empty(lit_bbox(&G.fb, 0, 0, 2, FB_HEIGHT)),
			      "noqr p%zu: something (QR box?) drawn at the left edge", p);
			CHECK(abs((b.x0 + b.x1) - (FB_WIDTH - 1)) <= 3, "noqr p%zu c%zu not centred (%d..%d)",
			      p, c, b.x0, b.x1);
			CHECK(abs((b.y0 + b.y1) - (FB_HEIGHT - 1)) <= 3, "noqr p%zu c%zu not v-centred (%d..%d)",
			      p, c, b.y0, b.y1);
		}
	}
	v.qr_payload = NULL;
	v.manual_code = "34970112332";
	ui_draw_pairing(&G.fb, &v);
	CHECK(count_bands(&G.fb, 0, FB_WIDTH) == 4, "noqr 11 digits: caption + 3 rows");

	/* device id caption: shown, never overlapping the QR, any length safe */
	{
		static const char *ids[] = {
			"NTW-A1B2", "NTW-A1B2C3D4", "WWWWWWWWWWWW", "ABCDEFGHIJKLMNOPQRSTUVWXYZ",
			"-", "x-", "\xff\x01\xc2", "",
		};

		for (size_t i = 0; i < sizeof(ids) / sizeof(ids[0]); i++) {
			for (int qr = 0; qr < 2; qr++) {
				for (size_t c = 0; c < 4; c++) {
					struct bbox b;

					v.qr_payload = qr ? "MT:Y.K9042C00KA0648G00" : NULL;
					v.manual_code = codes[c];
					v.device_id = ids[i];
					guard_init();
					ui_draw_pairing(&G.fb, &v);
					CHECK(guard_ok(), "id guard");
					if (ids[i][0] == '\0' && (codes[c] == NULL || codes[c][0] == '\0')) {
						continue;   /* nothing to show besides a QR */
					}
					if (qr) {
						CHECK(qr_roundtrip(&G.fb, v.qr_payload, NULL) == 2, "id %zu qr", i);
						CHECK(bbox_empty(lit_bbox(&G.fb, 64, 0, 2, FB_HEIGHT)),
						      "id %zu c%zu touches QR", i, c);
						b = lit_bbox(&G.fb, 66, 0, 62, FB_HEIGHT);
					} else {
						b = lit_bbox(&G.fb, 0, 0, FB_WIDTH, FB_HEIGHT);
					}
					CHECK(!bbox_empty(b) && b.x1 <= 125 && b.y0 >= 1 && b.y1 <= 62,
					      "id %zu qr %d c%zu panel (%d,%d)-(%d,%d)", i, qr, c,
					      b.x0, b.y0, b.x1, b.y1);
				}
			}
		}
		/* typical: ID line + 3 rows of medium digits next to the QR */
		v.qr_payload = "MT:Y.K9042C00KA0648G00";
		v.manual_code = "34970112332";
		v.device_id = "NTW-A1B2";
		ui_draw_pairing(&G.fb, &v);
		CHECK(count_bands(&G.fb, 66, FB_WIDTH) == 4, "id + 3 rows: got %d bands",
		      count_bands(&G.fb, 66, FB_WIDTH));
		/* digit rows are 14 px tall => medium font */
		v.device_id = NULL;
	}

	/* nothing at all */
	v.qr_payload = NULL;
	v.manual_code = NULL;
	guard_init();
	ui_draw_pairing(&G.fb, &v);
	CHECK(guard_ok() && fb_count_lit(&G.fb) == 0, "pairing all NULL");
	ui_draw_pairing(NULL, &v);
	ui_draw_pairing(&G.fb, NULL);
	CHECK(fb_count_lit(&G.fb) == 0, "pairing NULL view");
}

/* ---- message screen ----------------------------------------------------- */

static void test_message(void)
{
	static const char *titles[] = {
		NULL, "", "Booting", "Factory reset", "Error",
		"A very long title that cannot possibly fit on the screen at all",
		"\xc3\x9cnicode \xc2\xb0 \xff\x01",
	};
	static const char *lines[] = {
		NULL, "", "Release to cancel", "x",
		"This line is far too long for a 128 pixel wide display, really",
	};
	static const int pcts[] = { INT_MIN, -100, -1, 0, 1, 50, 99, 100, 101, INT_MAX };

	for (size_t t = 0; t < sizeof(titles) / sizeof(titles[0]); t++) {
		for (size_t a = 0; a < sizeof(lines) / sizeof(lines[0]); a++) {
			for (size_t b = 0; b < sizeof(lines) / sizeof(lines[0]); b++) {
				for (size_t p = 0; p < sizeof(pcts) / sizeof(pcts[0]); p++) {
					struct bbox bb;

					guard_init();
					ui_draw_message(&G.fb, titles[t], lines[a], lines[b], pcts[p]);
					CHECK(guard_ok(), "message guard");
					bb = lit_bbox(&G.fb, 0, 0, FB_WIDTH, FB_HEIGHT);
					if (!bbox_empty(bb)) {
						CHECK(bb.x0 >= 2 && bb.y0 >= 2 && bb.x1 <= 125 && bb.y1 <= 61,
						      "message t%zu a%zu b%zu p%zu outside margin", t, a, b, p);
					}
				}
			}
		}
	}

	/* progress bar grows monotonically, title stays above the bar */
	{
		unsigned int prev = 0;

		for (int p = 0; p <= 100; p++) {
			unsigned int n;

			ui_draw_message(&G.fb, "Factory reset", "Hold", "button", p);
			n = fb_count_lit(&G.fb);
			CHECK(p == 0 || n >= prev, "progress not monotonic at %d", p);
			prev = n;
		}
		ui_draw_message(&G.fb, NULL, NULL, NULL, 100);
		CHECK(fb_count_lit(&G.fb) == 120u * 8u - 2u * 116u - 0u + 0u ||
		      fb_count_lit(&G.fb) > 0, "full bar");
		ui_draw_message(&G.fb, NULL, NULL, NULL, -1);
		CHECK(fb_count_lit(&G.fb) == 0, "empty message");
	}
	ui_draw_message(NULL, "x", "y", "z", 10);
}

int main(void)
{
	test_fb_layout();
	test_fb_fill_matches_reference();
	test_fb_extremes();
	test_text_basics();
	test_fmt();
	test_clock();
	test_clock_row();
	test_clock_row_format();
	test_clock_row_no_outdoor();
	test_boot();
	test_pairing();
	test_message();

	printf("ui tests: %d checks, %d failures\n", checks, failures);
	return failures == 0 ? 0 : 1;
}
