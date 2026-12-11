/*
 * Host tests for src/motion/motion_detect.c with synthetic accelerometer
 * signals (200 Hz, mg).
 *
 * SPDX-License-Identifier: MIT
 */

#include "motion_detect.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PERIOD_MS 5

static const struct motion_config config = {
	.motion_threshold_mg = 40,
	.motion_samples = 3,
	.tap_threshold_mg = 350,
	.tap_max_ms = 200,
	.tap_min_gap_ms = 100,
	.tap_quiet_ms = 40,
	.multi_tap_window_ms = 450,
	.multi_tap_max = 2,
};

static long checks, failures;

#define CHECK(cond, ...)                                              \
	do {                                                          \
		checks++;                                             \
		if (!(cond)) {                                        \
			failures++;                                   \
			printf("FAIL %s:%d: ", __FILE__, __LINE__);   \
			printf(__VA_ARGS__);                          \
			printf("\n");                                 \
		}                                                     \
	} while (0)

struct log {
	int motion;
	int taps;
	int completes;
	int complete_count[8];
	int64_t complete_at[8];
};

struct sim {
	struct motion_detect md;
	struct log log;
	int64_t now;
	unsigned int rng;
	double gravity[3];
};

static void on_event(enum motion_event event, uint8_t arg, void *user)
{
	struct sim *s = user;

	switch (event) {
	case MOTION_EV_MOTION:
		s->log.motion++;
		break;
	case MOTION_EV_TAP:
		if (getenv("TRACE")) {
			printf("  tap %d at %lld\n", arg, (long long)s->now);
		}
		s->log.taps++;
		break;
	case MOTION_EV_TAP_COMPLETE:
		if (s->log.completes < 8) {
			s->log.complete_count[s->log.completes] = arg;
			s->log.complete_at[s->log.completes] = s->now;
		}
		s->log.completes++;
		break;
	}
}

static int noise(struct sim *s, int amplitude)
{
	s->rng = s->rng * 1103515245u + 12345u;
	return (int)((s->rng >> 16) % (2u * (unsigned int)amplitude + 1u)) - amplitude;
}

static void sim_init(struct sim *s)
{
	memset(s, 0, sizeof(*s));
	motion_detect_init(&s->md, &config);
	s->rng = 1;
	s->gravity[2] = 1000.0;
}

/* One sample: gravity + sensor noise + an extra signal on all axes. */
static void step(struct sim *s, double extra_x, double extra_y, double extra_z)
{
	const int16_t mg[3] = {
		(int16_t)(s->gravity[0] + extra_x + noise(s, 4)),
		(int16_t)(s->gravity[1] + extra_y + noise(s, 4)),
		(int16_t)(s->gravity[2] + extra_z + noise(s, 4)),
	};

	motion_detect_input(&s->md, mg, s->now, on_event, s);
	s->now += PERIOD_MS;
}

static void rest(struct sim *s, int ms)
{
	for (int t = 0; t < ms; t += PERIOD_MS) {
		step(s, 0, 0, 0);
	}
}

/* A knock: sharp peak, then ringing that dies down within ~50 ms. */
static void tap(struct sim *s, double strength)
{
	static const double shape[] = { 1.0, -0.7, 0.45, -0.3, 0.2, -0.12, 0.08, -0.05, 0.03, -0.02 };

	for (unsigned int i = 0; i < sizeof(shape) / sizeof(shape[0]); i++) {
		step(s, 0.2 * strength * shape[i], 0.1 * strength * shape[i], strength * shape[i]);
	}
}

/* Taps as recorded on a real board that gives way under the finger: the
 * activity signal (mg) at 200 Hz. */
static const int16_t soft_tap_a[] = { 776, 764, 752, 740, 728, 717, 310, 306, 301, 296, 291, 287, 282,
				      278, 274, 270, 265, 246, 179, 293, 401, 222, 228, 446, 478, 322,
				      194, 197, 193, 166, 128, 103, 105, 91,  89,  100, 109, 92,  88 };
static const int16_t soft_tap_b[] = { 171, 169, 166, 164, 161, 158, 359, 354, 347, 342, 337, 331, 327,
				      322, 317, 312, 307, 315, 588, 563, 374, 173, 348, 421, 326, 217,
				      179, 225, 249, 234, 196, 97,  46,  28,  45,  59,  50,  43,  52 };
static const int16_t hard_tap[] = { 1706, 928, 1552, 128, 126, 125, 123, 121, 119, 117, 115, 40 };

/* Fast double taps: the second one lands while the finger still holds the
 * board down (a), or shortly after the first has rung out (b). */
static const int16_t fast_double_a[] = { 1069, 1260, 1172, 248, 124, 240, 100, 70,  282, 418, 224, 608, 272, 111,
					 314,  174,  386,  385, 236, 235, 235, 234, 234, 234, 233, 233, 231, 231,
					 231,  230,  230,  338, 337, 206, 41,  275, 165, 1319, 552, 331, 83,  332,
					 203,  27,   150,  92,  24,  93,  49,  46,  26,  12 };
static const int16_t fast_double_b[] = { 1940, 1937, 618, 35,  34,  34,  33, 33,  33,  32,  32,  32, 31,
					 31,   31,   30,  30,  30,  29,  6,  8,   13,  14,  5,   996, 540,
					 902,  558,  89,  66,  23,  153, 82, 417, 147, 161, 300, 52, 102 };
static const int16_t ringing_tap[] = { 3298, 203, 476, 190, 138, 89, 154, 194, 366, 45, 621, 223, 125, 134, 43, 19 };

static void replay(struct sim *s, const int16_t *signal, size_t length)
{
	for (size_t i = 0; i < length; i++) {
		/* the recorded value is the sum over the axes; put it on one */
		step(s, 0, 0, signal[i]);
	}
}

#define REPLAY(s, signal) replay(s, signal, sizeof(signal) / sizeof((signal)[0]))

static void test_recorded(void)
{
	struct sim s;

	sim_init(&s);
	rest(&s, 1000);
	REPLAY(&s, hard_tap);
	rest(&s, 2000);
	REPLAY(&s, soft_tap_a);
	rest(&s, 2000);
	REPLAY(&s, soft_tap_b);
	rest(&s, 2000);
	CHECK(s.log.completes == 3, "recorded single taps: %d sequences", s.log.completes);
	for (int i = 0; i < 3 && i < s.log.completes; i++) {
		CHECK(s.log.complete_count[i] == 1, "recorded tap %d has count %d", i, s.log.complete_count[i]);
	}

	sim_init(&s);
	rest(&s, 1000);
	REPLAY(&s, fast_double_a);
	rest(&s, 2000);
	REPLAY(&s, fast_double_b);
	rest(&s, 2000);
	REPLAY(&s, ringing_tap);
	rest(&s, 2000);
	CHECK(s.log.completes == 3, "recorded fast taps: %d sequences", s.log.completes);
	CHECK(s.log.complete_count[0] == 2, "fast double a: %d", s.log.complete_count[0]);
	CHECK(s.log.complete_count[1] == 2, "fast double b: %d", s.log.complete_count[1]);
	CHECK(s.log.complete_count[2] == 1, "ringing single: %d", s.log.complete_count[2]);

	sim_init(&s);
	rest(&s, 1000);
	REPLAY(&s, soft_tap_a);
	rest(&s, 60);
	REPLAY(&s, soft_tap_b);
	rest(&s, 2000);
	CHECK(s.log.completes == 1 && s.log.complete_count[0] == 2, "recorded double tap: %d sequences, count %d",
	      s.log.completes, s.log.complete_count[0]);
}

static void test_still(void)
{
	struct sim s;

	sim_init(&s);
	rest(&s, 120000);
	CHECK(s.log.motion == 0 && s.log.taps == 0 && s.log.completes == 0, "still: %d %d %d", s.log.motion,
	      s.log.taps, s.log.completes);
	CHECK(s.md.activity_peak < 40, "noise peak %d", s.md.activity_peak);
}

static void test_tilt(void)
{
	struct sim s;

	sim_init(&s);
	rest(&s, 2000);
	/* picked up and turned by 60 degrees within two seconds */
	for (int t = 0; t < 2000; t += PERIOD_MS) {
		const double angle = 3.14159265 / 3 * t / 2000.0;

		s.gravity[0] = 1000.0 * sin(angle);
		s.gravity[2] = 1000.0 * cos(angle);
		step(&s, 0, 0, 0);
	}
	rest(&s, 2000);
	CHECK(s.log.motion >= 1, "tilt: motion %d", s.log.motion);
	CHECK(s.log.completes == 0 && s.log.taps == 0, "tilt: taps %d/%d", s.log.taps, s.log.completes);
}

static void test_small_vibration(void)
{
	struct sim s;

	sim_init(&s);
	rest(&s, 1000);
	/* 25 Hz, 60 mg: e.g. a machine running on the same surface */
	for (int t = 0; t < 3000; t += PERIOD_MS) {
		step(&s, 0, 0, 60.0 * sin(2 * 3.14159265 * 25 * t / 1000.0 + 0.5));
	}
	rest(&s, 1000);
	CHECK(s.log.motion >= 1, "vibration: motion %d", s.log.motion);
	CHECK(s.log.completes == 0, "vibration: taps %d", s.log.completes);
}

static void test_taps(int count, int gap_ms, int expect_completes, int expect_count)
{
	struct sim s;

	sim_init(&s);
	rest(&s, 1000);
	for (int i = 0; i < count; i++) {
		if (i > 0) {
			rest(&s, gap_ms - 50);
		}
		tap(&s, 900);
	}
	rest(&s, 3000);
	CHECK(s.log.completes == expect_completes, "%d taps, gap %d: %d sequences", count, gap_ms, s.log.completes);
	for (int i = 0; i < s.log.completes && i < expect_completes; i++) {
		CHECK(s.log.complete_count[i] == expect_count, "%d taps, gap %d: sequence %d has count %d", count,
		      gap_ms, i, s.log.complete_count[i]);
	}
}

static void test_tap_strengths(void)
{
	for (int strength = 100; strength <= 3900; strength += 50) {
		struct sim s;

		sim_init(&s);
		rest(&s, 1000);
		tap(&s, strength);
		rest(&s, 2000);
		if (strength < 250) {
			CHECK(s.log.completes == 0, "weak tap %d detected", strength);
		} else if (strength >= 450) {
			CHECK(s.log.completes == 1 && s.log.complete_count[0] == 1, "tap %d: %d", strength,
			      s.log.completes);
		}
	}
}

static void test_shake(void)
{
	struct sim s;

	sim_init(&s);
	rest(&s, 1000);
	/* shaken by hand: 4 Hz, 1 g, for two seconds */
	for (int t = 0; t < 2000; t += PERIOD_MS) {
		step(&s, 1000.0 * sin(2 * 3.14159265 * 4 * t / 1000.0), 0, 0);
	}
	rest(&s, 3000);
	CHECK(s.log.motion >= 1, "shake: motion %d", s.log.motion);
	CHECK(s.log.completes == 0, "shake: %d tap sequences", s.log.completes);
}

static void test_put_down(void)
{
	struct sim s;

	sim_init(&s);
	rest(&s, 1000);
	/* flipped over: gravity changes for good */
	s.gravity[2] = -1000.0;
	rest(&s, 3000);
	CHECK(s.log.motion >= 1, "flip: motion %d", s.log.motion);
	CHECK(s.log.completes == 0, "flip: %d tap sequences", s.log.completes);

	/* and taps still work afterwards, in the new orientation */
	tap(&s, 900);
	rest(&s, 2000);
	CHECK(s.log.completes == 1 && s.log.complete_count[0] == 1, "tap after flip: %d", s.log.completes);
}

static void test_cancel(void)
{
	struct sim s;

	sim_init(&s);
	rest(&s, 1000);
	tap(&s, 900);
	rest(&s, 200);
	motion_detect_cancel_taps(&s.md);
	rest(&s, 2000);
	CHECK(s.log.completes == 0, "cancelled sequence completed");

	tap(&s, 900);
	rest(&s, 2000);
	CHECK(s.log.completes == 1, "tap after cancel: %d", s.log.completes);
}

static void test_latency(void)
{
	struct sim s;

	sim_init(&s);
	rest(&s, 1000);

	const int64_t at = s.now;

	tap(&s, 900);
	rest(&s, 2000);
	CHECK(s.log.completes == 1, "latency: %d", s.log.completes);
	CHECK(s.log.complete_at[0] - at >= 450 && s.log.complete_at[0] - at <= 800, "single tap reported after %lld ms",
	      (long long)(s.log.complete_at[0] - at));
}

int main(void)
{
	test_still();
	test_recorded();
	test_tilt();
	test_small_vibration();
	test_taps(1, 0, 1, 1);
	/* Start to start. Taps closer together than about 0.1 s merge into one. */
	for (int gap = 125; gap <= 450; gap += 25) {
		test_taps(2, gap, 1, 2);
	}
	for (int gap = 520; gap <= 1500; gap += 70) {
		test_taps(2, gap, 2, 1);
	}
	test_taps(3, 250, 1, 0);
	test_taps(5, 200, 1, 0);
	test_tap_strengths();
	test_shake();
	test_put_down();
	test_cancel();
	test_latency();

	printf("%s: %ld checks, %ld failures\n", failures ? "FAILED" : "OK", checks, failures);
	return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
