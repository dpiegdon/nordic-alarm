/*
 * Motion and tap detection from accelerometer samples. Portable C, tested on
 * the host (tests/host/motion).
 *
 * Gravity is tracked with a slow average and subtracted. What remains is
 * summed over the three axes ("activity", in mg):
 *
 *   motion  activity above a low threshold for a few samples in a row
 *   tap     activity that rises above a high threshold and is over again
 *           shortly after: a knock, or a finger pushing a board that gives
 *           way a little. Taps in quick succession are counted; the
 *           sequence is complete once no further tap follows within the
 *           multi-tap window.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef NTW_MOTION_DETECT_H_
#define NTW_MOTION_DETECT_H_

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct motion_config {
	uint16_t motion_threshold_mg;
	uint8_t motion_samples;       /* consecutive samples above the threshold */
	uint16_t tap_threshold_mg;
	uint16_t tap_max_ms;          /* longest disturbance that still is a tap */
	uint16_t tap_min_gap_ms;      /* shortest distance between two taps */
	uint16_t tap_quiet_ms;        /* calm time required before and after it */
	uint16_t multi_tap_window_ms; /* max. distance between taps of a sequence */
	uint8_t multi_tap_max;
};

enum motion_event {
	MOTION_EV_MOTION,       /* arg: unused */
	MOTION_EV_TAP,          /* arg: number of this tap in the sequence, 1.. */
	MOTION_EV_TAP_COMPLETE, /* arg: taps in the sequence */
};

typedef void (*motion_event_cb)(enum motion_event event, uint8_t arg, void *user);

struct motion_detect {
	struct motion_config config;
	int32_t gravity_q[3]; /* average * 2^GRAVITY_SHIFT */
	bool primed;
	uint16_t busy_samples; /* consecutive samples with activity */
	uint16_t activity;    /* of the latest sample, for diagnostics */
	uint16_t activity_peak;

	uint8_t motion_run;

	enum { MOTION_TAP_IDLE, MOTION_TAP_SPIKE, MOTION_TAP_REJECTED } tap_state;
	int64_t last_loud_ms;   /* latest sample above tap_threshold / 2 */
	int64_t loud_start_ms;  /* start of the current run of loud samples */
	int64_t spike_start_ms;
	int64_t strike_ms;      /* latest tap within the disturbance */
	uint8_t strikes;        /* taps within the disturbance */
	uint16_t previous_activity;

	uint8_t tap_count;
	int64_t last_tap_ms;
};

void motion_detect_init(struct motion_detect *md, const struct motion_config *config);

/** Feed one sample (mg per axis). Events are reported through the callback. */
void motion_detect_input(struct motion_detect *md, const int16_t mg[3], int64_t now_ms,
			 motion_event_cb cb, void *user);

/** Forget a tap sequence in progress (e.g. the jolt came from a button). */
void motion_detect_cancel_taps(struct motion_detect *md);

#ifdef __cplusplus
}
#endif

#endif /* NTW_MOTION_DETECT_H_ */
