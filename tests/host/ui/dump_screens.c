/*
 * Render every screen variant to <outdir>/<name>.pbm. For pairing screens
 * with a QR code also write <name>.qr.txt with the expected payload, which
 * tools/decode_qr.py uses for a real decode.
 */
#include <stdio.h>
#include <string.h>

#include "test_util.h"
#include "ui.h"

static const char *outdir;
static struct fb fb;

static void save(const char *name)
{
	char path[512];

	snprintf(path, sizeof(path), "%s/%s.pbm", outdir, name);
	if (write_pbm(path, &fb) != 0) {
		fprintf(stderr, "cannot write %s\n", path);
	}
	printf("%s\n", path);
}

static void save_qr(const char *name, const char *payload)
{
	char path[512];
	FILE *f;

	save(name);
	snprintf(path, sizeof(path), "%s/%s.qr.txt", outdir, name);
	f = fopen(path, "w");
	if (f != NULL) {
		fputs(payload, f);
		fclose(f);
	}
}

static void clock(const char *name, struct ui_clock_view v)
{
	ui_draw_clock(&fb, &v);
	save(name);
}

static void boot(const char *file, const char *name, const char *id, const char *version)
{
	struct ui_boot_view v = { .name = name, .device_id = id, .version = version };

	ui_draw_boot(&fb, &v);
	save(file);
}

static void pairing(const char *name, const char *qr, const char *code, const char *id)
{
	struct ui_pairing_view v = { .qr_payload = qr, .manual_code = code, .device_id = id };

	ui_draw_pairing(&fb, &v);
	if (qr != NULL) {
		save_qr(name, qr);
	} else {
		save(name);
	}
}

int main(int argc, char **argv)
{
	static char long_qr[101];
	const struct ui_clock_view base = {
		.time_valid = true, .hour = 12, .minute = 34, .second = 0,
		.temp_valid = true, .temp_centi_c = 2140,
		.out_valid = true, .out_centi_c = -350,
		.hum_valid = true, .hum_centi_pct = 4520, .net = UI_NET_ONLINE,
	};
	struct ui_clock_view v;

	outdir = argc > 1 ? argv[1] : ".";

	clock("clock_1234", base);
	v = base;
	v.second = 1;
	clock("clock_1234_colon_off", v);
	v = base;
	v.hour = 0;
	v.minute = 0;
	v.temp_centi_c = -325;
	v.hum_centi_pct = 10000;
	v.net = UI_NET_CONNECTING;
	v.second = 2;
	clock("clock_0000_negative_connecting", v);
	v = base;
	v.hour = 23;
	v.minute = 59;
	v.temp_centi_c = -32768;
	v.out_centi_c = -32768;
	v.hum_centi_pct = 65535;
	v.net = UI_NET_UNPAIRED;
	clock("clock_2359_extreme_unpaired", v);
	v = base;
	v.hour = 18;
	v.minute = 47;
	v.temp_centi_c = 1;
	v.hum_centi_pct = 0;
	v.shift_y = -1;
	clock("clock_1847_shifted", v);
	v = base;
	v.time_valid = v.temp_valid = v.out_valid = v.hum_valid = false;
	clock("clock_invalid", v);
	v.net = UI_NET_UNPAIRED;
	clock("clock_invalid_unpaired", v);
	v = base;
	v.hour = 7;
	v.minute = 5;
	v.out_centi_c = -1230;
	clock("clock_cold", v);
	v.temp_centi_c = -1230;
	v.hum_centi_pct = 9900;
	clock("clock_cold_both", v);
	v.temp_centi_c = 8880;
	v.out_centi_c = 8880;
	v.hum_centi_pct = 10000;
	clock("clock_widest", v);
	v.temp_centi_c = v.out_centi_c = -990;
	clock("clock_widest_negative", v);
	v = base;
	v.net = UI_NET_CONNECTING;
	v.second = 2;
	clock("clock_connecting", v);
	v.net = UI_NET_UNPAIRED;
	clock("clock_unpaired", v);
	v = base;
	v.out_valid = false;
	clock("clock_no_outdoor", v);
	v.net = UI_NET_CONNECTING;
	v.second = 2;
	clock("clock_no_outdoor_connecting", v);
	v.net = UI_NET_UNPAIRED;
	v.temp_centi_c = -9900;
	v.hum_centi_pct = 10000;
	clock("clock_no_outdoor_widest_unpaired", v);
	for (int i = 0; i < 10; i++) {
		v = base;
		v.hour = (uint8_t)(i * 11 % 24);
		v.minute = (uint8_t)(i * 11);
		v.second = 0;
		char n[32];

		snprintf(n, sizeof(n), "clock_digits_%d", i);
		clock(n, v);
	}

	boot("boot_wohnzimmer", "Wohnzimmer", "NTW-A1B2", "0.5.2+0");
	boot("boot_wohnzimmer_debug", "Wohnzimmer", "NTW-A1B2", "0.5.2+4fe8727-dirty-debug");
	boot("boot_schlafzimmer", "Schlafzimmer", "NTW-A1B2", "0.5.2+0");
	boot("boot_schlafzimmer_debug", "Schlafzimmer", "NTW-A1B2", "0.5.2+4fe8727-dirty-debug");
	boot("boot_kueche", "K\xc3\xbc" "che", "NTW-A1B2", "0.5.2+0");
	boot("boot_name_small", "Living room ceiling", "NTW-A1B2", "0.5.2+0");
	boot("boot_name_truncated", "Living room ceiling corner left!", "NTW-A1B2",
	     "0.5.2+4fe8727-dirty-debug");
	boot("boot_noname", NULL, "NTW-A1B2", "0.5.2+0");
	boot("boot_noname_debug", NULL, "NTW-A1B2", "0.5.2+4fe8727-dirty-debug");

	pairing("pairing_11", "MT:Y.K9042C00KA0648G00", "34970112332", NULL);
	pairing("pairing_11_id", "MT:Y.K9042C00KA0648G00", "34970112332", "NTW-A1B2");
	pairing("pairing_11_id12", "MT:Y.K9042C00KA0648G00", "34970112332", "NTW-A1B2C3D4");
	pairing("pairing_21", "MT:Y.K9042C00KA0648G00", "123456789012345678901", NULL);
	pairing("pairing_21_id", "MT:Y.K9042C00KA0648G00", "123456789012345678901", "NTW-A1B2");
	pairing("pairing_noqr_11", NULL, "34970112332", NULL);
	pairing("pairing_noqr_11_id", NULL, "34970112332", "NTW-A1B2C3D4");
	pairing("pairing_noqr_21", NULL, "123456789012345678901", NULL);
	memset(long_qr, 'A', 100);
	memcpy(long_qr, "MT:", 3);
	pairing("pairing_long_qr", long_qr, "34970112332", NULL);

	ui_draw_message(&fb, "Starting", "matter-ntw", "v0.1.0", -1);
	save("msg_boot");
	ui_draw_message(&fb, "Factory reset", "Release button", "to cancel", 60);
	save("msg_factory_reset");
	ui_draw_message(&fb, "Error", "Sensor not found", NULL, -1);
	save("msg_error");
	ui_draw_message(&fb, "Joining Thread", NULL, NULL, 0);
	save("msg_title_bar");
	ui_draw_message(&fb, "This title is far too long to fit",
			"And this line is also much too long to fit", "ok", 100);
	save("msg_overflow");
	return 0;
}
