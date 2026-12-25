/* SPDX-License-Identifier: MIT */
/*
 * Internal: value formatting used by the clock screen (exposed for tests).
 */
#ifndef UI_FMT_H_
#define UI_FMT_H_

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Buffer sizes including the terminating NUL. */
#define UI_FMT_TEMP_LEN 10   /* "-99.9" "\xc2\xb0" "C" */
#define UI_FMT_TEMP_SHORT_LEN 6 /* "-99.9", "--.-" */
#define UI_FMT_HUM_LEN  4    /* "100" */

/* Temperature rounded (half away from zero) to tenths, clamped to +-99.9. */
void ui_fmt_temp(char buf[UI_FMT_TEMP_LEN], bool valid, int16_t centi_c);
/*
 * Temperature, number only: "21.4", "-9.9"; "--.-" when not valid.
 * decimal: one decimal over the whole range, clamped to -99.9..99.9.
 * Otherwise values that round to -10.0 or colder are shown as whole degrees
 * (rounded half away from zero): "-10", "-19", clamped to -99.
 */
void ui_fmt_temp_short(char buf[UI_FMT_TEMP_SHORT_LEN], bool valid, int16_t centi_c,
		       bool decimal);
/*
 * Format the two numbers of the clock's bottom row so that together they are
 * at most max_w pixels wide as drawn there: both with a decimal if possible,
 * else the outdoor value without it below -10, else the indoor value too.
 * out NULL: there is only the indoor value. Returns false if even the
 * shortest form (which is what the buffers then hold) is too wide.
 */
bool ui_fmt_clock_row(char in[UI_FMT_TEMP_SHORT_LEN], bool in_valid, int16_t in_centi_c,
		      char *out, int16_t out_centi_c, int max_w);
/* Relative humidity, number only, rounded to integer percent, clamped to
 * 0..max_pct (max_pct <= 100); "--" when not valid. */
void ui_fmt_hum(char buf[UI_FMT_HUM_LEN], bool valid, uint16_t centi_pct, unsigned int max_pct);

#ifdef __cplusplus
}
#endif

#endif /* UI_FMT_H_ */
