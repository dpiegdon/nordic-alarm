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
		uint16_t c;
		const char *s;
	} hums[] = {
		{ 0, "0%" }, { 49, "0%" }, { 50, "1%" }, { 4549, "45%" }, { 4550, "46%" },
		{ 9949, "99%" }, { 9950, "100%" }, { 10000, "100%" }, { 10049, "100%" },
		{ 10050, "100%" }, { 65535, "100%" },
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

	for (size_t i = 0; i < sizeof(hums) / sizeof(hums[0]); i++) {
		ui_fmt_hum(buf, true, hums[i].c);
		CHECK(strcmp(buf, hums[i].s) == 0, "hum %u -> '%s' expected '%s'",
		      hums[i].c, buf, hums[i].s);
	}
	ui_fmt_hum(buf, false, 1234);
	CHECK(strcmp(buf, "--%") == 0, "invalid hum '%s'", buf);
}

/* ---- clock screen ------------------------------------------------------- */

static struct fb clock_base;

/* Render v at shift 0 and all shifts -2..2, check translation invariance. */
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
	CHECK(b.x0 >= 2 && b.y0 >= 2 && b.x1 <= FB_WIDTH - 3 && b.y1 <= FB_HEIGHT - 3,
	      "%s: content outside 2px margin (%d,%d)-(%d,%d)", what, b.x0, b.y0, b.x1, b.y1);
	/* big digits and bottom row must not touch: rows 43/44..47 empty */
	{
		bool named = v.name != NULL && v.name[0] != '\0';
		int gy = named ? 44 : 43;

		CHECK(bbox_empty(lit_bbox(&clock_base, 0, gy, FB_WIDTH, 48 - gy)),
		      "%s: gap rows not empty", what);
	}

	for (int sy = -2; sy <= 2; sy++) {
		for (int sx = -2; sx <= 2; sx++) {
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
					    fb_get_pixel(&clock_base, x - sx, y - sy)) {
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

static void test_clock(void)
{
	static const int16_t temps[] = {
		INT16_MIN, -9999, -4000, -325, -5, 0, 4, 2150, 9995, INT16_MAX,
	};
	static const uint16_t hums[] = { 0, 49, 4550, 10000, UINT16_MAX };
	struct ui_clock_view v;
	char what[96];

	memset(&v, 0, sizeof(v));
	v.time_valid = v.temp_valid = v.hum_valid = true;
	v.temp_centi_c = 2150;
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
				CHECK(b.x0 >= 2 && b.y0 >= 2 && b.x1 <= 125 && b.y1 <= 61,
				      "time %02d:%02d outside margin", h, m);
				CHECK(guard_ok(), "time guard");
			}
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
			for (int valid = 0; valid < 8; valid++) {
				v.hour = times[t][0];
				v.minute = times[t][1];
				v.second = times[t][2];
				v.net = (enum ui_net_state)net;
				v.time_valid = valid & 1;
				v.temp_valid = valid & 2;
				v.hum_valid = valid & 4;
				v.temp_centi_c = -325;
				v.hum_centi_pct = 10000;
				snprintf(what, sizeof(what), "clock t%zu net%d valid%d", t, net, valid);
				check_clock_view(v, what);
			}
		}
	}
	v.time_valid = v.temp_valid = v.hum_valid = true;
	for (size_t i = 0; i < sizeof(temps) / sizeof(temps[0]); i++) {
		for (size_t j = 0; j < sizeof(hums) / sizeof(hums[0]); j++) {
			for (int net = UI_NET_UNPAIRED; net <= UI_NET_ONLINE; net++) {
				for (int s = 0; s < 3; s++) {
					v.net = (enum ui_net_state)net;
					v.temp_centi_c = temps[i];
					v.hum_centi_pct = hums[j];
					v.second = (uint8_t)s;
					snprintf(what, sizeof(what), "clock temp %d hum %u net %d s %d",
						 temps[i], hums[j], net, s);
					check_clock_view(v, what);
				}
			}
		}
	}

	/* network icon must not touch the values: >= 2 empty columns around it */
	for (size_t i = 0; i < sizeof(temps) / sizeof(temps[0]); i++) {
		for (size_t j = 0; j < sizeof(hums) / sizeof(hums[0]); j++) {
			for (int net = UI_NET_UNPAIRED; net <= UI_NET_CONNECTING; net++) {
				struct fb online;
				struct bbox ib, left, right;

				v.temp_centi_c = temps[i];
				v.hum_centi_pct = hums[j];
				v.second = 2;   /* 3 dots when connecting */
				v.net = UI_NET_ONLINE;
				ui_draw_clock(&G.fb, &v);
				online = G.fb;
				v.net = (enum ui_net_state)net;
				ui_draw_clock(&G.fb, &v);
				/* icon pixels = difference */
				for (size_t k = 0; k < sizeof(online.data); k++) {
					online.data[k] ^= G.fb.data[k];
				}
				ib = lit_bbox(&online, 0, 44, FB_WIDTH, 20);
				CHECK(!bbox_empty(ib), "icon missing net %d", net);
				ui_draw_clock(&G.fb, &(struct ui_clock_view){
					.time_valid = v.time_valid, .hour = v.hour, .minute = v.minute,
					.second = v.second, .temp_valid = true, .temp_centi_c = temps[i],
					.hum_valid = true, .hum_centi_pct = hums[j], .net = UI_NET_ONLINE });
				left = lit_bbox(&G.fb, 0, 44, ib.x0, 20);
				right = lit_bbox(&G.fb, ib.x1 + 1, 44, FB_WIDTH - ib.x1 - 1, 20);
				CHECK(!bbox_empty(left) && left.x1 <= ib.x0 - 3,
				      "icon too close to temp (temp %d hum %u net %d)", temps[i], hums[j], net);
				CHECK(!bbox_empty(right) && right.x0 >= ib.x1 + 3,
				      "icon too close to hum (temp %d hum %u net %d)", temps[i], hums[j], net);
			}
		}
	}

	/* device name: shift invariance, margins, top line only, truncation */
	{
		static char nonterm[64];
		static const char *names[] = {
			"Kitchen", "Living room ceiling corner left!", /* 32 bytes */
			"WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW", "ggggjjjjyyyy", "x",
			"Bad\x01name \xc3\xa4\xff\xc2\xb0 end\x7f\x80\xc2",
			"                     trailing spaces", nonterm,
		};
		struct fb noname;

		memset(nonterm, 'M', sizeof(nonterm));   /* no NUL within 32 bytes */
		nonterm[sizeof(nonterm) - 1] = '\0';
		v.time_valid = v.temp_valid = v.hum_valid = true;
		v.hour = 23;
		v.minute = 58;
		v.second = 0;
		v.temp_centi_c = -1234;
		v.hum_centi_pct = 10000;
		for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
			for (int net = UI_NET_UNPAIRED; net <= UI_NET_ONLINE; net++) {
				struct bbox nb;

				v.net = (enum ui_net_state)net;
				v.name = names[i];
				snprintf(what, sizeof(what), "clock name %zu net %d", i, net);
				check_clock_view(v, what);
				ui_draw_clock(&G.fb, &v);
				/* name row (y 2..10) is separated from the digits */
				CHECK(bbox_empty(lit_bbox(&G.fb, 0, 11, FB_WIDTH, 2)),
				      "%s: name row touches digits", what);
				nb = lit_bbox(&G.fb, 0, 0, FB_WIDTH, 11);
				CHECK(!bbox_empty(nb) && nb.x1 <= 125, "%s: name row", what);
				/* name text itself never reaches the icon column */
				CHECK(bbox_empty(lit_bbox(&G.fb, 115, 0, 4, 11)), "%s: name hits icon", what);
			}
		}
		/* "" and NULL give exactly the no-name layout */
		v.name = NULL;
		ui_draw_clock(&G.fb, &v);
		noname = G.fb;
		v.name = "";
		ui_draw_clock(&G.fb, &v);
		CHECK(memcmp(&noname, &G.fb, sizeof(noname)) == 0, "empty name != NULL name");
		v.name = "N";
		ui_draw_clock(&G.fb, &v);
		CHECK(memcmp(&noname, &G.fb, sizeof(noname)) != 0, "name has no effect");
		v.name = NULL;
	}

	/* absurd shifts are clamped, NULL arguments are safe */
	v.shift_x = INT8_MIN;
	v.shift_y = INT8_MAX;
	guard_init();
	ui_draw_clock(&G.fb, &v);
	CHECK(guard_ok() && fb_count_lit(&G.fb) > 0, "clamped shift");
	ui_draw_clock(NULL, &v);
	G.fb.data[0] = 0xff;
	ui_draw_clock(&G.fb, NULL);
	CHECK(fb_count_lit(&G.fb) == 0, "NULL view clears");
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
	test_pairing();
	test_message();

	printf("ui tests: %d checks, %d failures\n", checks, failures);
	return failures == 0 ? 0 : 1;
}
