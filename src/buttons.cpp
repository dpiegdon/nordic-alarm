/*
 * Button handling, see buttons.h.
 */

#include "buttons.h"

#include "buttons/btn_fsm.h"
#include "buttons/debounce.h"
#include "hw.h"
#include "leds.h"

#include <app-common/zap-generated/attributes/Accessors.h>
#include <app/clusters/switch-server/switch-server.h>
#include <platform/CHIPDeviceLayer.h>

#include <zephyr/drivers/gpio.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/util.h>

#include <algorithm>

LOG_MODULE_DECLARE(app, CONFIG_CHIP_APP_LOG_LEVEL);

using namespace chip;
using namespace chip::app::Clusters;

namespace
{

#define NTW_BUTTON_SPEC(node) GPIO_DT_SPEC_GET(node, gpios),
const gpio_dt_spec sButtons[] = { DT_FOREACH_CHILD_STATUS_OKAY(NTW_BUTTONS_NODE, NTW_BUTTON_SPEC) };

/* The keys have 10 nF across the contact, so they bounce very little. */
constexpr uint32_t kDebounceMs = 10;

/* Must match the MultiPressMax attribute of the Switch cluster in the .zap
 * files (tools/zap). */
constexpr uint8_t kMultiPressMax = 3;

struct Button {
	debounce debouncer;
	btn_fsm fsm;
	gpio_callback callback;
};

Button sState[Ntw::kButtonCount];
Ntw::Buttons::ActivityHook sHook;

constexpr uint32_t kPressFeedbackMs = 120;
atomic_t sPressFeedback = 1;

void WorkHandler(k_work *work);
K_WORK_DELAYABLE_DEFINE(sWork, WorkHandler);

/* What is passed to the Matter thread, packed into an intptr_t. */
constexpr uintptr_t kKindPosition = 0xff;

constexpr intptr_t Pack(size_t button, uintptr_t kind, uint8_t value)
{
	return static_cast<intptr_t>((button << 16) | (kind << 8) | value);
}

/* Runs on the Matter thread. */
void MatterWork(intptr_t arg)
{
	const uintptr_t packed = static_cast<uintptr_t>(arg);
	const EndpointId endpoint = Ntw::ButtonEndpoint(packed >> 16);
	const uintptr_t kind = (packed >> 8) & 0xff;
	const uint8_t value = packed & 0xff;
	SwitchServer &server = SwitchServer::Instance();

	switch (kind) {
	case kKindPosition:
		Switch::Attributes::CurrentPosition::Set(endpoint, value);
		break;
	case BTN_EV_INITIAL_PRESS:
		server.OnInitialPress(endpoint, BTN_FSM_PRESSED_POSITION);
		break;
	case BTN_EV_LONG_PRESS:
		server.OnLongPress(endpoint, BTN_FSM_PRESSED_POSITION);
		break;
	case BTN_EV_SHORT_RELEASE:
		server.OnShortRelease(endpoint, BTN_FSM_PRESSED_POSITION);
		break;
	case BTN_EV_LONG_RELEASE:
		server.OnLongRelease(endpoint, BTN_FSM_PRESSED_POSITION);
		break;
	case BTN_EV_MULTI_PRESS_ONGOING:
		server.OnMultiPressOngoing(endpoint, BTN_FSM_PRESSED_POSITION, value);
		break;
	case BTN_EV_MULTI_PRESS_COMPLETE:
		server.OnMultiPressComplete(endpoint, BTN_FSM_PRESSED_POSITION, value);
		break;
	default:
		break;
	}
}

void PostToMatter(size_t button, uintptr_t kind, uint8_t value)
{
	CHIP_ERROR err = DeviceLayer::PlatformMgr().ScheduleWork(MatterWork, Pack(button, kind, value));

	if (err != CHIP_NO_ERROR) {
		LOG_ERR("Dropped button event: %" CHIP_ERROR_FORMAT, err.Format());
	}
}

void OnGesture(void *ctx, const btn_event *event)
{
	const size_t button = static_cast<size_t>(static_cast<Button *>(ctx) - sState);

	PostToMatter(button, static_cast<uintptr_t>(event->type), event->count);
}

void OnDebouncedEdge(void *ctx, bool pressed, int64_t at_ms)
{
	Button *state = static_cast<Button *>(ctx);
	const size_t button = static_cast<size_t>(state - sState);

	if (sHook != nullptr) {
		sHook();
	}
	if (pressed && atomic_get(&sPressFeedback) != 0) {
		/* LED n sits in button n; Pulse() ignores buttons without one. */
		Ntw::Leds::Pulse(button, kPressFeedbackMs);
	}
	PostToMatter(button, kKindPosition, pressed ? BTN_FSM_PRESSED_POSITION : 0);
	btn_fsm_input(&state->fsm, pressed, at_ms, OnGesture, state);
}

void WorkHandler(k_work *)
{
	const int64_t now = k_uptime_get();
	int64_t deadline = BTN_NO_DEADLINE;

	for (size_t i = 0; i < Ntw::kButtonCount; i++) {
		Button &state = sState[i];
		const bool raw = gpio_pin_get_dt(&sButtons[i]) > 0;

		debounce_input(&state.debouncer, raw, now, OnDebouncedEdge, &state);
		btn_fsm_timeout(&state.fsm, now, OnGesture, &state);

		deadline = std::min({ deadline, debounce_next_deadline(&state.debouncer),
				      btn_fsm_next_deadline(&state.fsm) });
	}

	if (deadline != BTN_NO_DEADLINE) {
		k_work_reschedule(&sWork, K_TIMEOUT_ABS_MS(deadline));
	}
}

void GpioHandler(const device *, gpio_callback *, uint32_t)
{
	k_work_reschedule(&sWork, K_NO_WAIT);
}

} /* namespace */

namespace Ntw::Buttons
{

void SetPressFeedback(bool enabled)
{
	atomic_set(&sPressFeedback, enabled ? 1 : 0);
}

bool Init(ActivityHook hook)
{
	sHook = hook;

	const btn_fsm_config config = {
		.long_press_ms = CONFIG_NTW_BUTTON_LONG_PRESS_MS,
		.multi_press_window_ms = CONFIG_NTW_BUTTON_MULTI_PRESS_WINDOW_MS,
		.multi_press_max = kMultiPressMax,
	};

	for (size_t i = 0; i < kButtonCount; i++) {
		const gpio_dt_spec &spec = sButtons[i];
		Button &state = sState[i];

		if (!gpio_is_ready_dt(&spec) || gpio_pin_configure_dt(&spec, GPIO_INPUT) != 0) {
			LOG_ERR("Cannot configure button on pin %u", spec.pin);
			return false;
		}

		/* A button held down during boot is reported as a normal
		 * press once the first scan runs. */
		debounce_init(&state.debouncer, kDebounceMs, false);
		btn_fsm_init(&state.fsm, &config);

		gpio_init_callback(&state.callback, GpioHandler, BIT(spec.pin));
		if (gpio_add_callback_dt(&spec, &state.callback) != 0 ||
		    gpio_pin_interrupt_configure_dt(&spec, GPIO_INT_EDGE_BOTH) != 0) {
			LOG_ERR("Cannot enable interrupt of button on pin %u", spec.pin);
			return false;
		}
	}

	k_work_reschedule(&sWork, K_NO_WAIT);
	return true;
}

bool IsPressed(size_t button)
{
	return button < kButtonCount && gpio_pin_get_dt(&sButtons[button]) > 0;
}

} /* namespace Ntw::Buttons */
