/*
 * Display settings, see display_modes.h.
 */

#include "display_modes.h"

#include "hw.h"
#include "mode_options.h"
#include "presence.h"

#include <app-common/zap-generated/attributes/Accessors.h>

#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/util.h>

LOG_MODULE_DECLARE(app, CONFIG_CHIP_APP_LOG_LEVEL);

using namespace chip;
using namespace chip::app::Clusters;
using chip::Protocols::InteractionModel::Status;

namespace
{

using Ntw::DisplayModes::Brightness;
using Ntw::DisplayModes::Mode;

/* Value of CurrentMode in the data model before anything was chosen. */
constexpr uint8_t kUnset = 255;

atomic_t sMode = static_cast<atomic_val_t>(Mode::On);
atomic_t sBrightness = static_cast<atomic_val_t>(Brightness::Medium);

/* Reads the stored mode of an endpoint; stores the default if there is none
 * (or one that this firmware does not know). */
uint8_t LoadOrDefault(EndpointId endpoint, uint8_t fallback)
{
	uint8_t mode = kUnset;

	if (ModeSelect::Attributes::CurrentMode::Get(endpoint, &mode) != Status::Success ||
	    !Ntw::ModeOptions::IsValid(endpoint, mode)) {
		mode = fallback;
		if (ModeSelect::Attributes::CurrentMode::Set(endpoint, mode) != Status::Success) {
			LOG_ERR("Cannot store the display setting of endpoint %u", endpoint);
		}
	}
	return mode;
}

} /* namespace */

namespace Ntw::DisplayModes
{

void PostServerInit(bool tapCanWake)
{
	const Mode fallback = tapCanWake ? Mode::Sleep : Mode::On;

	atomic_set(&sMode, LoadOrDefault(kEndpointDisplayMode, static_cast<uint8_t>(fallback)));
	atomic_set(&sBrightness,
		   LoadOrDefault(kEndpointDisplayBrightness, static_cast<uint8_t>(Brightness::Medium)));
}

void OnModeChanged(uint16_t endpoint, uint8_t mode)
{
	if (!ModeOptions::IsValid(endpoint, mode)) {
		return;
	}
	if (endpoint == kEndpointDisplayMode) {
		/* Count the idle time from now, not from the last activity. */
		Presence::NoteSettingChanged();
		atomic_set(&sMode, mode);
	} else if (endpoint == kEndpointDisplayBrightness) {
		atomic_set(&sBrightness, mode);
	}
}

Mode CurrentMode()
{
	return static_cast<Mode>(atomic_get(&sMode));
}

Brightness CurrentBrightness()
{
	return static_cast<Brightness>(atomic_get(&sBrightness));
}

} /* namespace Ntw::DisplayModes */
