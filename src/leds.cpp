/*
 * LED handling, see leds.h.
 */

#include "leds.h"

#include "hw.h"

#include <zephyr/drivers/pwm.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/spinlock.h>

LOG_MODULE_DECLARE(app, CONFIG_CHIP_APP_LOG_LEVEL);

namespace
{

using Ntw::Leds::Mode;

#define NTW_LED_SPEC(node) PWM_DT_SPEC_GET(node),
const pwm_dt_spec sLeds[] = { DT_FOREACH_CHILD_STATUS_OKAY(NTW_LEDS_NODE, NTW_LED_SPEC) };

constexpr uint32_t kTickMs = 20;
constexpr uint32_t kAlertHalfPeriodMs = 100;
constexpr uint32_t kIdentifyHalfPeriodMs = 500; /* 1 Hz */
constexpr uint32_t kPairingHintPeriodMs = 2000; /* 100 ms flash every 2 s */
constexpr uint32_t kPairingHintMs = 100;

constexpr uint32_t kBlinkHalfPeriodMs = 500; /* 1 Hz */
constexpr uint32_t kFadePeriodMs = 3000;
constexpr uint32_t kFadeMinLevel = 24; /* never quite dark */
constexpr uint32_t kHeartPeriodMs = 1200;
constexpr uint32_t kHeartSecondBeatMs = 250;
constexpr uint32_t kHeartRiseMs = 60;
constexpr uint32_t kHeartFallMs = 180;

constexpr uint32_t kFull = 255;

/* Perceived brightness for the settings low, medium, full. */
constexpr uint32_t kBrightness[] = { 56, 128, kFull };

k_spinlock sLock;
bool sOn[Ntw::kLedCount];
Mode sMode[Ntw::kLedCount];
bool sIdentify[Ntw::kLedCount];
bool sPulse[Ntw::kLedCount];
k_timer sPulseTimer[Ntw::kLedCount];
bool sDeviceIdentify;
bool sPairingHint;
Ntw::Leds::Alert sAlert = Ntw::Leds::Alert::None;
/* Start of the device-wide patterns (alert, identify, pairing hint). */
uint32_t sPatternStart;
bool sAnimating;
uint8_t sBrightness = ARRAY_SIZE(kBrightness) - 1;
uint32_t sShown[Ntw::kLedCount]; /* work queue only */
bool sReady;

void WorkHandler(k_work *work);
K_WORK_DELAYABLE_DEFINE(sWork, WorkHandler);

/* One heart beat: a quick rise and a slower fall, `ms` after its start. */
uint32_t Beat(uint32_t ms)
{
	if (ms < kHeartRiseMs) {
		return kFull * ms / kHeartRiseMs;
	}
	ms -= kHeartRiseMs;
	return ms < kHeartFallMs ? kFull * (kHeartFallMs - ms) / kHeartFallMs : 0;
}

/* Brightness (0..255, as the eye sees it) of a switched-on LED. The patterns
 * follow the uptime, so all LEDs in the same mode move together. */
uint32_t ModeLevel(Mode mode, uint32_t now)
{
	switch (mode) {
	case Mode::Blink:
		return (now / kBlinkHalfPeriodMs) % 2 == 0 ? kFull : 0;
	case Mode::Fade: {
		const uint32_t half = kFadePeriodMs / 2;
		const uint32_t phase = now % kFadePeriodMs;
		const uint32_t up = phase < half ? phase : kFadePeriodMs - phase;

		return kFadeMinLevel + (kFull - kFadeMinLevel) * up / half;
	}
	case Mode::Heartbeat: {
		const uint32_t phase = now % kHeartPeriodMs;
		const uint32_t first = Beat(phase);
		const uint32_t second = phase >= kHeartSecondBeatMs ? Beat(phase - kHeartSecondBeatMs) : 0;

		return first > second ? first : second;
	}
	default:
		return kFull;
	}
}

/* Call with sLock held. */
bool NeedsAnimation()
{
	if (sAlert == Ntw::Leds::Alert::ResetWarning || sPairingHint || sDeviceIdentify) {
		return true;
	}
	for (size_t i = 0; i < Ntw::kLedCount; i++) {
		if (sIdentify[i] || (sOn[i] && sMode[i] != Mode::Constant)) {
			return true;
		}
	}
	return false;
}

/* Call with sLock held. */
uint32_t Level(size_t i, uint32_t now)
{
	const uint32_t pattern = now - sPatternStart;

	if (sAlert == Ntw::Leds::Alert::ResetWarning) {
		return (pattern / kAlertHalfPeriodMs) % 2 == 0 ? kFull : 0;
	}
	if (sAlert == Ntw::Leds::Alert::Resetting) {
		return kFull;
	}
	if (sIdentify[i] || (sDeviceIdentify && i == Ntw::kSystemLed)) {
		return (pattern / kIdentifyHalfPeriodMs) % 2 == 0 ? kFull : 0;
	}
	if (sPairingHint && i == Ntw::kSystemLed) {
		return pattern % kPairingHintPeriodMs < kPairingHintMs ? kFull : 0;
	}
	uint32_t level;

	if (sPulse[i]) {
		level = sOn[i] ? 0 : kFull;
	} else {
		level = sOn[i] ? ModeLevel(sMode[i], now) : 0;
	}
	return level * kBrightness[sBrightness] / kFull;
}

/* System work queue: the PWM driver may wait for the end of a period, which
 * is nothing to do with interrupts locked. */
void WorkHandler(k_work *)
{
	uint32_t levels[Ntw::kLedCount];
	const uint32_t now = k_uptime_get_32();
	k_spinlock_key_t key = k_spin_lock(&sLock);
	const bool animate = NeedsAnimation();

	if (animate && !sAnimating) {
		sPatternStart = now;
	}
	sAnimating = animate;
	for (size_t i = 0; i < Ntw::kLedCount; i++) {
		levels[i] = Level(i, now);
	}
	k_spin_unlock(&sLock, key);

	for (size_t i = 0; i < Ntw::kLedCount; i++) {
		if (levels[i] == sShown[i]) {
			continue;
		}
		sShown[i] = levels[i];

		/* Squared: the eye is far more sensitive at the dark end. */
		const uint64_t pulse = static_cast<uint64_t>(sLeds[i].period) * levels[i] * levels[i] / (kFull * kFull);

		(void)pwm_set_pulse_dt(&sLeds[i], static_cast<uint32_t>(pulse));
	}
	if (animate) {
		k_work_schedule(&sWork, K_MSEC(kTickMs));
	}
}

/* Any context, after changing any state. */
void Update()
{
	if (sReady) {
		k_work_reschedule(&sWork, K_NO_WAIT);
	}
}

void PulseTimerHandler(k_timer *timer)
{
	k_spinlock_key_t key = k_spin_lock(&sLock);

	sPulse[timer - sPulseTimer] = false;
	k_spin_unlock(&sLock, key);
	Update();
}

} /* namespace */

namespace Ntw::Leds
{

bool Init()
{
	for (const pwm_dt_spec &led : sLeds) {
		if (!pwm_is_ready_dt(&led) || pwm_set_pulse_dt(&led, 0) != 0) {
			LOG_ERR("Cannot configure LED on PWM channel %u", led.channel);
			return false;
		}
	}
	for (k_timer &timer : sPulseTimer) {
		k_timer_init(&timer, PulseTimerHandler, nullptr);
	}
	sReady = true;
	return true;
}

void Pulse(size_t led, uint32_t ms)
{
	if (led >= kLedCount) {
		return;
	}

	k_spinlock_key_t key = k_spin_lock(&sLock);

	sPulse[led] = true;
	k_spin_unlock(&sLock, key);
	Update();
	k_timer_start(&sPulseTimer[led], K_MSEC(ms), K_NO_WAIT);
}

void SetOn(size_t led, bool on)
{
	if (led >= kLedCount) {
		return;
	}

	k_spinlock_key_t key = k_spin_lock(&sLock);

	sOn[led] = on;
	k_spin_unlock(&sLock, key);
	Update();
}

void SetBrightness(uint8_t level)
{
	if (level >= ARRAY_SIZE(kBrightness)) {
		return;
	}

	k_spinlock_key_t key = k_spin_lock(&sLock);

	sBrightness = level;
	k_spin_unlock(&sLock, key);
	Update();
}

void SetMode(size_t led, Mode mode)
{
	if (led >= kLedCount) {
		return;
	}

	k_spinlock_key_t key = k_spin_lock(&sLock);

	sMode[led] = mode;
	k_spin_unlock(&sLock, key);
	Update();
}

void SetIdentify(size_t led, bool active)
{
	if (led >= kLedCount) {
		return;
	}

	k_spinlock_key_t key = k_spin_lock(&sLock);

	sIdentify[led] = active;
	k_spin_unlock(&sLock, key);
	Update();
}

void SetDeviceIdentify(bool active)
{
	k_spinlock_key_t key = k_spin_lock(&sLock);

	sDeviceIdentify = active;
	k_spin_unlock(&sLock, key);
	Update();
}

void SetPairingHint(bool active)
{
	k_spinlock_key_t key = k_spin_lock(&sLock);
	const bool changed = sPairingHint != active;

	sPairingHint = active;
	k_spin_unlock(&sLock, key);
	if (changed) {
		Update();
	}
}

void SetAlert(Alert alert)
{
	k_spinlock_key_t key = k_spin_lock(&sLock);
	const bool changed = sAlert != alert;

	sAlert = alert;
	k_spin_unlock(&sLock, key);
	if (changed) {
		Update();
	}
}

} /* namespace Ntw::Leds */
