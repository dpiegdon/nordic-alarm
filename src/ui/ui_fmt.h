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
#define UI_FMT_HUM_LEN  5    /* "100%" */

/* Temperature rounded (half away from zero) to tenths, clamped to +-99.9. */
void ui_fmt_temp(char buf[UI_FMT_TEMP_LEN], bool valid, int16_t centi_c);
/* Relative humidity rounded to integer percent, clamped to 0..100. */
void ui_fmt_hum(char buf[UI_FMT_HUM_LEN], bool valid, uint16_t centi_pct);

#ifdef __cplusplus
}
#endif

#endif /* UI_FMT_H_ */
