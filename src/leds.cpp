/*
 * LED handling, see leds.h.
 */

#include "leds.h"

#include "hw.h"

#include <zephyr/drivers/gpio.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/spinlock.h>

LOG_MODULE_DECLARE(app, CONFIG_CHIP_APP_LOG_LEVEL);

namespace
{

#define NTW_LED_SPEC(node) GPIO_DT_SPEC_GET(node, gpios),
const gpio_dt_spec sLeds[] = { DT_FOREACH_CHILD_STATUS_OKAY(NTW_LEDS_NODE, NTW_LED_SPEC) };

constexpr uint32_t kTickMs = 100;
constexpr uint32_t kIdentifyHalfPeriodTicks = 5; /* 1 Hz */
constexpr uint32_t kPairingHintPeriodTicks = 20; /* 100 ms flash every 2 s */

k_spinlock sLock;
bool sOn[Ntw::kLedCount];
bool sIdentify[Ntw::kLedCount];
bool sPulse[Ntw::kLedCount];
k_timer sPulseTimer[Ntw::kLedCount];
bool sDeviceIdentify;
bool sPairingHint;
Ntw::Leds::Alert sAlert = Ntw::Leds::Alert::None;
uint32_t sTick;
bool sTimerRunning;

void TimerHandler(k_timer *timer);
K_TIMER_DEFINE(sTimer, TimerHandler, nullptr);

/* Call with sLock held. */
bool NeedsTimer()
{
	if (sAlert == Ntw::Leds::Alert::ResetWarning || sPairingHint || sDeviceIdentify) {
		return true;
	}
	for (bool identify : sIdentify) {
		if (identify) {
			return true;
		}
	}
	return false;
}

/* Call with sLock held. */
void Apply()
{
	for (size_t i = 0; i < Ntw::kLedCount; i++) {
		bool lit;

		if (sAlert == Ntw::Leds::Alert::ResetWarning) {
			lit = (sTick & 1) == 0;
		} else if (sAlert == Ntw::Leds::Alert::Resetting) {
			lit = true;
		} else if (sIdentify[i] || (sDeviceIdentify && i == Ntw::kSystemLed)) {
			lit = (sTick / kIdentifyHalfPeriodTicks) % 2 == 0;
		} else if (sPairingHint && i == Ntw::kSystemLed) {
			lit = sTick % kPairingHintPeriodTicks == 0;
		} else {
			lit = sOn[i] || sPulse[i];
		}
		gpio_pin_set_dt(&sLeds[i], lit);
	}
}

/* Call with sLock held, after changing any state. */
void Update()
{
	bool needsTimer = NeedsTimer();

	if (needsTimer && !sTimerRunning) {
		sTick = 0;
		k_timer_start(&sTimer, K_MSEC(kTickMs), K_MSEC(kTickMs));
	} else if (!needsTimer && sTimerRunning) {
		k_timer_stop(&sTimer);
	}
	sTimerRunning = needsTimer;
	Apply();
}

void PulseTimerHandler(k_timer *timer)
{
	k_spinlock_key_t key = k_spin_lock(&sLock);

	sPulse[timer - sPulseTimer] = false;
	Apply();
	k_spin_unlock(&sLock, key);
}

void TimerHandler(k_timer *)
{
	k_spinlock_key_t key = k_spin_lock(&sLock);

	sTick++;
	Apply();
	k_spin_unlock(&sLock, key);
}

} /* namespace */

namespace Ntw::Leds
{

bool Init()
{
	for (const gpio_dt_spec &led : sLeds) {
		if (!gpio_is_ready_dt(&led) || gpio_pin_configure_dt(&led, GPIO_OUTPUT_INACTIVE) != 0) {
			LOG_ERR("Cannot configure LED on pin %u", led.pin);
			return false;
		}
	}
	for (k_timer &timer : sPulseTimer) {
		k_timer_init(&timer, PulseTimerHandler, nullptr);
	}
	return true;
}

void Pulse(size_t led, uint32_t ms)
{
	if (led >= kLedCount) {
		return;
	}

	k_spinlock_key_t key = k_spin_lock(&sLock);

	sPulse[led] = true;
	Apply();
	k_spin_unlock(&sLock, key);
	k_timer_start(&sPulseTimer[led], K_MSEC(ms), K_NO_WAIT);
}

void SetOn(size_t led, bool on)
{
	if (led >= kLedCount) {
		return;
	}

	k_spinlock_key_t key = k_spin_lock(&sLock);

	sOn[led] = on;
	Update();
	k_spin_unlock(&sLock, key);
}

void SetIdentify(size_t led, bool active)
{
	if (led >= kLedCount) {
		return;
	}

	k_spinlock_key_t key = k_spin_lock(&sLock);

	sIdentify[led] = active;
	Update();
	k_spin_unlock(&sLock, key);
}

void SetDeviceIdentify(bool active)
{
	k_spinlock_key_t key = k_spin_lock(&sLock);

	sDeviceIdentify = active;
	Update();
	k_spin_unlock(&sLock, key);
}

void SetPairingHint(bool active)
{
	k_spinlock_key_t key = k_spin_lock(&sLock);

	if (sPairingHint != active) {
		sPairingHint = active;
		Update();
	}
	k_spin_unlock(&sLock, key);
}

void SetAlert(Alert alert)
{
	k_spinlock_key_t key = k_spin_lock(&sLock);

	if (sAlert != alert) {
		sAlert = alert;
		Update();
	}
	k_spin_unlock(&sLock, key);
}

} /* namespace Ntw::Leds */
