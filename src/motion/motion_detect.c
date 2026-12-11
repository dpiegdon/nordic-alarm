/*
 * Motion and tap detection, see motion_detect.h.
 *
 * SPDX-License-Identifier: MIT
 */

#include "motion_detect.h"

#include <string.h>

#define GRAVITY_SHIFT 6 /* average over 64 samples */

static uint16_t activity_of(struct motion_detect *md, const int16_t mg[3])
{
	uint32_t sum = 0;

	for (int i = 0; i < 3; i++) {
		if (!md->primed) {
			md->gravity_q[i] = (int32_t)mg[i] * (1 << GRAVITY_SHIFT);
		}

		const int32_t gravity = md->gravity_q[i] / (1 << GRAVITY_SHIFT);
		const int32_t delta = mg[i] - gravity;

		sum += (uint32_t)(delta < 0 ? -delta : delta);
		md->gravity_q[i] += delta;
	}
	md->primed = true;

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
	if (md->tap_state == MOTION_TAP_SPIKE || md->tap_state == MOTION_TAP_SETTLE) {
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
			cb(MOTION_EV_MOTION, 0, user);
		}
	} else {
		md->motion_run = 0;
	}

	/* --- taps --- */
	const bool loud = activity >= c->tap_threshold_mg / 3;
	const bool calm_before = now_ms - md->last_loud_ms >= c->tap_quiet_ms;

	switch (md->tap_state) {
	case MOTION_TAP_IDLE:
		if (activity >= c->tap_threshold_mg && calm_before) {
			md->tap_state = MOTION_TAP_SPIKE;
			md->spike_start_ms = now_ms;
		}
		break;

	case MOTION_TAP_SPIKE:
		if (activity < c->tap_threshold_mg / 2) {
			md->spike_end_ms = now_ms;
			md->settle_samples = 0;
			md->settle_loud = 0;
			md->tap_state = MOTION_TAP_SETTLE;
		} else if (now_ms - md->spike_start_ms > c->tap_max_ms) {
			/* A push or a shake, not a tap. */
			md->tap_state = MOTION_TAP_REJECTED;
		}
		break;

	case MOTION_TAP_SETTLE:
		md->settle_samples++;
		if (activity >= c->tap_threshold_mg / 2) {
			md->settle_loud++;
		}
		if (now_ms - md->spike_start_ms >= c->tap_settle_ms) {
			/* Some ringing is fine, lasting commotion is not. */
			if ((uint32_t)md->settle_loud * 3 <= md->settle_samples) {
				tap_detected(md, cb, user);
				md->tap_state = MOTION_TAP_IDLE;
			} else {
				md->tap_state = MOTION_TAP_REJECTED;
			}
		}
		break;

	case MOTION_TAP_REJECTED:
		if (calm_before && !loud) {
			md->tap_state = MOTION_TAP_IDLE;
		}
		break;
	}

	if (loud) {
		md->last_loud_ms = now_ms;
	}

	if (md->tap_count > 0 && md->tap_state != MOTION_TAP_SPIKE && md->tap_state != MOTION_TAP_SETTLE &&
	    now_ms - md->last_tap_ms > c->multi_tap_window_ms) {
		const uint8_t count = md->tap_count;

		md->tap_count = 0;
		/* More taps than supported: not a gesture. */
		cb(MOTION_EV_TAP_COMPLETE, count <= c->multi_tap_max ? count : 0, user);
	}
}
