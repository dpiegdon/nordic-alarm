/*
 * Motion and tap detection, see motion_detect.h.
 *
 * SPDX-License-Identifier: MIT
 */

#include "motion_detect.h"

#include <string.h>

/* Gravity is the average over about 64 samples. At the beginning of a
 * disturbance it follows eight times slower, so that a jolt does not drag it
 * along (which would look like activity afterwards). A disturbance that
 * lasts is a new orientation and is learned at normal speed again. */
#define GRAVITY_SHIFT 9
#define GRAVITY_FAST 8
#define GRAVITY_HOLD_SAMPLES 100

static uint16_t activity_of(struct motion_detect *md, const int16_t mg[3])
{
	int32_t delta[3];
	uint32_t sum = 0;

	for (int i = 0; i < 3; i++) {
		if (!md->primed) {
			md->gravity_q[i] = (int32_t)mg[i] * (1 << GRAVITY_SHIFT);
		}
		delta[i] = mg[i] - md->gravity_q[i] / (1 << GRAVITY_SHIFT);
		sum += (uint32_t)(delta[i] < 0 ? -delta[i] : delta[i]);
	}
	md->primed = true;

	if (sum < md->config.motion_threshold_mg) {
		md->busy_samples = 0;
	} else if (md->busy_samples < UINT16_MAX) {
		md->busy_samples++;
	}

	const int32_t gain = md->busy_samples == 0 || md->busy_samples > GRAVITY_HOLD_SAMPLES ? GRAVITY_FAST : 1;

	for (int i = 0; i < 3; i++) {
		md->gravity_q[i] += delta[i] * gain;
	}

	return sum > UINT16_MAX ? UINT16_MAX : (uint16_t)sum;
}

static void tap_detected(struct motion_detect *md, motion_event_cb cb, void *user)
{
	const struct motion_config *c = &md->config;

	if (md->tap_count > 0 && md->spike_start_ms - md->last_tap_ms <= c->multi_tap_window_ms) {
		if (md->tap_count < UINT8_MAX) {
			md->tap_count++;
		}
	} else {
		md->tap_count = 1;
	}
	md->last_tap_ms = md->spike_start_ms;

	if (md->tap_count <= c->multi_tap_max) {
		cb(MOTION_EV_TAP, md->tap_count, user);
	}
}

void motion_detect_init(struct motion_detect *md, const struct motion_config *config)
{
	memset(md, 0, sizeof(*md));
	md->config = *config;
	md->tap_state = MOTION_TAP_IDLE;
	md->last_loud_ms = INT64_MIN / 2;
}

void motion_detect_cancel_taps(struct motion_detect *md)
{
	md->tap_count = 0;
	if (md->tap_state == MOTION_TAP_SPIKE) {
		md->tap_state = MOTION_TAP_REJECTED;
	}
}

void motion_detect_input(struct motion_detect *md, const int16_t mg[3], int64_t now_ms,
			 motion_event_cb cb, void *user)
{
	const struct motion_config *c = &md->config;
	const bool was_primed = md->primed;
	const uint16_t activity = activity_of(md, mg);

	md->activity = activity;
	if (activity > md->activity_peak) {
		md->activity_peak = activity;
	}
	if (!was_primed) {
		return;
	}

	/* --- motion --- */
	if (activity >= c->motion_threshold_mg) {
		if (md->motion_run < UINT8_MAX) {
			md->motion_run++;
		}
		if (md->motion_run == c->motion_samples) {
			/* again for as long as it goes on */
			md->motion_run = 0;
			cb(MOTION_EV_MOTION, 0, user);
		}
	} else {
		md->motion_run = 0;
	}

	/* --- taps --- */
	const bool loud = activity >= c->tap_threshold_mg / 2;
	const int64_t calm_ms = now_ms - md->last_loud_ms;

	/* A disturbance begins with the first loud sample after a calm time;
	 * a push may take a moment to reach the tap threshold. */
	if (loud && calm_ms >= c->tap_quiet_ms) {
		md->loud_start_ms = now_ms;
	}

	switch (md->tap_state) {
	case MOTION_TAP_IDLE:
		if (activity >= c->tap_threshold_mg) {
			md->tap_state = MOTION_TAP_SPIKE;
			md->spike_start_ms = md->loud_start_ms;
			md->strike_ms = now_ms;
			md->strikes = 1;
		}
		break;

	case MOTION_TAP_SPIKE:
		if (!loud && calm_ms >= c->tap_quiet_ms) {
			/* Over. */
			for (uint8_t i = 0; i < md->strikes; i++) {
				tap_detected(md, cb, user);
			}
			md->tap_state = MOTION_TAP_IDLE;
		} else if (now_ms - md->strike_ms >= c->tap_min_gap_ms &&
			   (int32_t)activity - md->previous_activity >= c->tap_threshold_mg) {
			/* A fast second tap, struck while the board has not
			 * come to rest from the first: a new sharp rise. */
			md->strike_ms = now_ms;
			if (md->strikes < UINT8_MAX) {
				md->strikes++;
			}
		} else if (loud && now_ms - md->strike_ms > c->tap_max_ms) {
			/* Being carried, shaken or turned over: not a tap. */
			md->tap_state = MOTION_TAP_REJECTED;
		}
		break;

	case MOTION_TAP_REJECTED:
		if (!loud && calm_ms >= c->tap_quiet_ms) {
			md->tap_state = MOTION_TAP_IDLE;
		}
		break;
	}
	md->previous_activity = activity;

	if (loud) {
		md->last_loud_ms = now_ms;
	}

	if (md->tap_count > 0 && md->tap_state != MOTION_TAP_SPIKE &&
	    now_ms - md->last_tap_ms > c->multi_tap_window_ms) {
		const uint8_t count = md->tap_count;

		md->tap_count = 0;
		/* More taps than supported: not a gesture. */
		cb(MOTION_EV_TAP_COMPLETE, count <= c->multi_tap_max ? count : 0, user);
	}
}
