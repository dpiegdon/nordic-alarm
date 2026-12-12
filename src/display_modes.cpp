/*
 * Display settings, see display_modes.h.
 */

#include "display_modes.h"

#include "hw.h"
#include "presence.h"

#include <app-common/zap-generated/attributes/Accessors.h>
#include <app/clusters/mode-select-server/supported-modes-manager.h>

#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/util.h>

LOG_MODULE_DECLARE(app, CONFIG_CHIP_APP_LOG_LEVEL);

using namespace chip;
using namespace chip::app::Clusters;
using chip::Protocols::InteractionModel::Status;

namespace
{

using Option = ModeSelect::Structs::ModeOptionStruct::Type;
using Ntw::DisplayModes::Brightness;
using Ntw::DisplayModes::Mode;

/* Value of CurrentMode in the data model before anything was chosen. */
constexpr uint8_t kUnset = 255;

atomic_t sMode = static_cast<atomic_val_t>(Mode::On);
atomic_t sBrightness = static_cast<atomic_val_t>(Brightness::Medium);

Option MakeOption(const char *label, uint8_t mode)
{
	Option option;

	option.label = CharSpan::fromCharString(label);
	option.mode = mode;
	return option;
}

const Option sModeOptions[] = {
	MakeOption("Off", static_cast<uint8_t>(Mode::Off)),
	MakeOption("On", static_cast<uint8_t>(Mode::On)),
	MakeOption("Sleep after " STRINGIFY(CONFIG_NTW_DISPLAY_SLEEP_S) " s", static_cast<uint8_t>(Mode::Sleep)),
};

const Option sBrightnessOptions[] = {
	MakeOption("Low", static_cast<uint8_t>(Brightness::Low)),
	MakeOption("Medium", static_cast<uint8_t>(Brightness::Medium)),
	MakeOption("Full", static_cast<uint8_t>(Brightness::Full)),
};

class Manager : public ModeSelect::SupportedModesManager {
public:
	ModeOptionsProvider getModeOptionsProvider(EndpointId endpoint) const override
	{
		if (endpoint == Ntw::kEndpointDisplayMode) {
			return ModeOptionsProvider(sModeOptions, sModeOptions + ARRAY_SIZE(sModeOptions));
		}
		if (endpoint == Ntw::kEndpointDisplayBrightness) {
			return ModeOptionsProvider(sBrightnessOptions,
						   sBrightnessOptions + ARRAY_SIZE(sBrightnessOptions));
		}
		return ModeOptionsProvider(nullptr, nullptr);
	}

	Status getModeOptionByMode(EndpointId endpoint, uint8_t mode, const Option **option) const override
	{
		const ModeOptionsProvider options = getModeOptionsProvider(endpoint);

		if (options.begin() == nullptr) {
			return Status::UnsupportedCluster;
		}
		for (const Option *it = options.begin(); it != options.end(); ++it) {
			if (it->mode == mode) {
				*option = it;
				return Status::Success;
			}
		}
		return Status::InvalidCommand;
	}
};

Manager sManager;

/* Reads the stored mode of an endpoint; stores the default if there is none
 * (or one that this firmware does not know). */
uint8_t LoadOrDefault(EndpointId endpoint, uint8_t fallback)
{
	uint8_t mode = kUnset;
	const Option *option = nullptr;

	if (ModeSelect::Attributes::CurrentMode::Get(endpoint, &mode) != Status::Success ||
	    sManager.getModeOptionByMode(endpoint, mode, &option) != Status::Success) {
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

void PreServerInit()
{
	ModeSelect::setSupportedModesManager(&sManager);
}

void PostServerInit(bool tapCanWake)
{
	const Mode fallback = tapCanWake ? Mode::Sleep : Mode::On;

	atomic_set(&sMode, LoadOrDefault(kEndpointDisplayMode, static_cast<uint8_t>(fallback)));
	atomic_set(&sBrightness,
		   LoadOrDefault(kEndpointDisplayBrightness, static_cast<uint8_t>(Brightness::Medium)));
}

void OnModeChanged(uint16_t endpoint, uint8_t mode)
{
	const Option *option = nullptr;

	if (sManager.getModeOptionByMode(endpoint, mode, &option) != Status::Success) {
		return;
	}
	if (endpoint == kEndpointDisplayMode) {
		/* Count the idle time from now, not from the last activity. */
		Presence::NoteSettingChanged();
		atomic_set(&sMode, mode);
	} else {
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
