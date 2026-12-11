/*
 * Motion sensing, see motion.h.
 */

#include "motion.h"

#include "motion/motion_detect.h"
#include "mpu9250.h"

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>

#include <cstring>

LOG_MODULE_DECLARE(app, CONFIG_CHIP_APP_LOG_LEVEL);

namespace
{

constexpr int32_t kSamplePeriodMs = 5;
/* Pressing a button shakes the board. A tap is reported 150 ms after its
 * spike, so "a button edge up to this long ago" covers jolts shortly before
 * and after the edge. */
constexpr int64_t kButtonGuardMs = 550;

const motion_config kConfig = {
	.motion_threshold_mg = CONFIG_NTW_MOTION_THRESHOLD_MG,
	.motion_samples = 3,
	.tap_threshold_mg = CONFIG_NTW_TAP_THRESHOLD_MG,
	.tap_max_ms = 60,
	.tap_settle_ms = 150,
	.tap_quiet_ms = 60,
	.multi_tap_window_ms = CONFIG_NTW_TAP_MULTI_WINDOW_MS,
	.multi_tap_max = 2,
};

K_THREAD_STACK_DEFINE(sStack, 1536);
k_thread sThread;

bool sAvailable;
Ntw::Motion::Handlers sHandlers;
motion_detect sDetector;
atomic_t sButtonActivityAt = ATOMIC_INIT(0); /* uptime in ms, 32 bit */
bool sSequenceTainted;
/* For diagnostics with a debugger. */
[[gnu::used]] volatile int16_t sLastSample[3];
[[gnu::used]] volatile uint32_t sReadErrors;

bool ButtonActivityWithin(int64_t ms)
{
	const uint32_t at = static_cast<uint32_t>(atomic_get(&sButtonActivityAt));

	return static_cast<int32_t>(k_uptime_get_32() - at) < ms;
}

void OnEvent(motion_event event, uint8_t arg, void *)
{
	switch (event) {
	case MOTION_EV_MOTION:
		sHandlers.motion();
		break;
	case MOTION_EV_TAP:
		if (ButtonActivityWithin(kButtonGuardMs)) {
			sSequenceTainted = true;
		}
		break;
	case MOTION_EV_TAP_COMPLETE:
		/* A button edge anywhere in the sequence spoils all of it. */
		if (!sSequenceTainted && arg != 0 &&
		    !ButtonActivityWithin(CONFIG_NTW_TAP_MULTI_WINDOW_MS + kButtonGuardMs)) {
			sHandlers.taps(arg);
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
	atomic_set(&sButtonActivityAt, static_cast<atomic_val_t>(k_uptime_get_32()));
}

} /* namespace Ntw::Motion */
