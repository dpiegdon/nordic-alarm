/*
 * Motion sensing, see motion.h.
 */

#include "motion.h"

#include "hw.h"
#include "leds.h"
#include "motion/motion_detect.h"
#include "mpu9250.h"

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/spinlock.h>

#include <cstring>

LOG_MODULE_DECLARE(app, CONFIG_CHIP_APP_LOG_LEVEL);

namespace
{

constexpr int32_t kSamplePeriodMs = 5;
/* Pressing a button shakes the board. A tap is reported up to 240 ms after
 * it began, so "a button edge up to this long ago" covers jolts shortly
 * before and after the edge. */
constexpr int64_t kButtonGuardMs = 700;

/* A tap is reported this long after it ended, so that a button edge that
 * follows its jolt can still veto it. */
constexpr uint16_t kTapConfirmMs = 150;

/* Shortest time between two reports of the same kind. */
constexpr int64_t kCooldownMs = CONFIG_NTW_MOTION_COOLDOWN_MS;
constexpr int64_t kNever = INT64_MIN / 2;

const motion_config kConfig = {
	.motion_threshold_mg = CONFIG_NTW_MOTION_THRESHOLD_MG,
	.motion_samples = 3,
	.tap_threshold_mg = CONFIG_NTW_TAP_THRESHOLD_MG,
	.tap_max_ms = 200,
	.tap_min_gap_ms = 100,
	.tap_quiet_ms = 40,
	.multi_tap_window_ms = kTapConfirmMs,
	.multi_tap_max = UINT8_MAX,
};

K_THREAD_STACK_DEFINE(sStack, 1536);
k_thread sThread;

bool sAvailable;
Ntw::Motion::Handlers sHandlers;
motion_detect sDetector;
/* Uptime of the latest button edge. 64 bit, hence the lock. */
k_spinlock sButtonLock;
int64_t sButtonActivityAt = INT64_MIN / 2;
bool sSequenceTainted;
/* For diagnostics with a debugger. */
[[gnu::used]] volatile int16_t sLastSample[3];
[[gnu::used]] volatile uint32_t sReadErrors;
[[gnu::used]] volatile uint32_t sStatMotion;
[[gnu::used]] volatile uint32_t sStatTaps[4]; /* [1]: taps, [3]: discarded (button) */
int64_t sMotionReportedAt = kNever;
int64_t sTapReportedAt = kNever;

#ifdef CONFIG_NTW_MOTION_TRACE
/* Recorder for tuning: keeps the activity signal around the first few
 * jolts, to be read with a debugger. */
constexpr size_t kTraceLength = 200; /* 1 s */
constexpr size_t kTracePre = 40;
constexpr size_t kTraceCount = 4;
[[gnu::used]] volatile uint16_t sTrace[kTraceCount][kTraceLength];
[[gnu::used]] volatile uint32_t sTraceUsed;
uint16_t sTracePre[kTracePre];
size_t sTracePreAt;
size_t sTraceFill;

void Trace(uint16_t activity)
{
	if (sTraceFill > 0) {
		sTrace[sTraceUsed][sTraceFill++] = activity;
		if (sTraceFill == kTraceLength) {
			sTraceFill = 0;
			sTraceUsed = sTraceUsed + 1;
		}
		return;
	}

	if (activity >= 150 && sTraceUsed < kTraceCount) {
		for (size_t i = 0; i < kTracePre; i++) {
			sTrace[sTraceUsed][i] = sTracePre[(sTracePreAt + i) % kTracePre];
		}
		sTrace[sTraceUsed][kTracePre] = activity;
		sTraceFill = kTracePre + 1;
		return;
	}

	sTracePre[sTracePreAt] = activity;
	sTracePreAt = (sTracePreAt + 1) % kTracePre;
}
#endif

/* Test aid: show on the LEDs what was recognised. */
void Feedback(size_t led)
{
#ifdef CONFIG_NTW_MOTION_LED_FEEDBACK
	Ntw::Leds::Pulse(led, 500);
#else
	ARG_UNUSED(led);
#endif
}

#ifdef CONFIG_NTW_MOTION_LED_FEEDBACK
constexpr size_t kFeedbackMotion = DT_NODE_CHILD_IDX(DT_NODELABEL(led_up));
constexpr size_t kFeedbackTap = DT_NODE_CHILD_IDX(DT_NODELABEL(led_left));
constexpr size_t kFeedbackDropped = DT_NODE_CHILD_IDX(DT_NODELABEL(led_cancel));
#else
constexpr size_t kFeedbackMotion = 0, kFeedbackTap = 0, kFeedbackDropped = 0;
#endif

bool ButtonActivityWithin(int64_t ms)
{
	const k_spinlock_key_t key = k_spin_lock(&sButtonLock);
	const int64_t at = sButtonActivityAt;

	k_spin_unlock(&sButtonLock, key);
	return k_uptime_get() - at < ms;
}

void OnEvent(motion_event event, uint8_t arg, void *)
{
	switch (event) {
	case MOTION_EV_MOTION:
		if (k_uptime_get() - sMotionReportedAt < kCooldownMs) {
			break;
		}
		sMotionReportedAt = k_uptime_get();
		sStatMotion = sStatMotion + 1;
		Feedback(kFeedbackMotion);
		sHandlers.motion();
		break;
	case MOTION_EV_TAP:
		if (ButtonActivityWithin(kButtonGuardMs)) {
			sSequenceTainted = true;
		}
		break;
	case MOTION_EV_TAP_COMPLETE:
		/* However many taps it was: one report. A button edge anywhere
		 * near spoils it. */
		if (sSequenceTainted || ButtonActivityWithin(kTapConfirmMs + kButtonGuardMs)) {
			sStatTaps[3] = sStatTaps[3] + 1;
			Feedback(kFeedbackDropped);
		} else if (k_uptime_get() - sTapReportedAt >= kCooldownMs) {
			sTapReportedAt = k_uptime_get();
			sStatTaps[1] = sStatTaps[1] + 1;
			Feedback(kFeedbackTap);
			Feedback(kFeedbackMotion);
			LOG_INF("Tap");
			sHandlers.tap();
		}
		sSequenceTainted = false;
		break;
	}
}

void ThreadMain(void *, void *, void *)
{
	int64_t next = k_uptime_get();

	while (true) {
		next += kSamplePeriodMs;
		k_sleep(K_TIMEOUT_ABS_MS(next));

		int16_t mg[3];

		if (!Ntw::Mpu9250::Read(mg)) {
			sReadErrors++;
			continue;
		}
		for (int i = 0; i < 3; i++) {
			sLastSample[i] = mg[i];
		}

		motion_detect_input(&sDetector, mg, k_uptime_get(), OnEvent, nullptr);
#ifdef CONFIG_NTW_MOTION_TRACE
		Trace(sDetector.activity);
#endif
	}
}

} /* namespace */

namespace Ntw::Motion
{

bool Init(const Handlers &handlers)
{
	sHandlers = handlers;
	sAvailable = Ntw::Mpu9250::Init();
	if (!sAvailable) {
		return false;
	}

	motion_detect_init(&sDetector, &kConfig);
	k_thread_create(&sThread, sStack, K_THREAD_STACK_SIZEOF(sStack), ThreadMain, nullptr, nullptr, nullptr,
			K_PRIO_PREEMPT(10), 0, K_NO_WAIT);
	k_thread_name_set(&sThread, "motion");
	return true;
}

bool IsAvailable()
{
	return sAvailable;
}

void NoteButtonActivity()
{
	const k_spinlock_key_t key = k_spin_lock(&sButtonLock);

	sButtonActivityAt = k_uptime_get();
	k_spin_unlock(&sButtonLock, key);
}

} /* namespace Ntw::Motion */
