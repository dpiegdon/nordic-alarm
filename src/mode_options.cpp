/*
 * Choices of the Mode Select endpoints, see mode_options.h.
 */

#include "mode_options.h"

#include "hw.h"
#include "leds.h"
#ifdef CONFIG_NTW_MOTION
#include "display_modes.h"
#endif

#include <app/clusters/mode-select-server/supported-modes-manager.h>

#include <zephyr/sys/util.h>

using namespace chip;
using namespace chip::app::Clusters;
using chip::Protocols::InteractionModel::Status;

namespace
{

using Option = ModeSelect::Structs::ModeOptionStruct::Type;

template <typename T> Option MakeOption(const char *label, T mode)
{
	Option option;

	option.label = CharSpan::fromCharString(label);
	option.mode = static_cast<uint8_t>(mode);
	return option;
}

const Option sLedOptions[] = {
	MakeOption("Constant", Ntw::Leds::Mode::Constant),
	MakeOption("Blink", Ntw::Leds::Mode::Blink),
	MakeOption("Fade", Ntw::Leds::Mode::Fade),
	MakeOption("Heartbeat", Ntw::Leds::Mode::Heartbeat),
};

const Option sLedBrightnessOptions[] = {
	MakeOption("Low", 0),
	MakeOption("Medium", 1),
	MakeOption("Full", 2),
};

const Option sPressFeedbackOptions[] = {
	MakeOption("Off", 0),
	MakeOption("On", 1),
};

#ifdef CONFIG_NTW_MOTION
const Option sDisplayModeOptions[] = {
	MakeOption("Off", Ntw::DisplayModes::Mode::Off),
	MakeOption("On", Ntw::DisplayModes::Mode::On),
	MakeOption("Sleep after " STRINGIFY(CONFIG_NTW_DISPLAY_SLEEP_S) " s", Ntw::DisplayModes::Mode::Sleep),
};

const Option sBrightnessOptions[] = {
	MakeOption("Low", Ntw::DisplayModes::Brightness::Low),
	MakeOption("Medium", Ntw::DisplayModes::Brightness::Medium),
	MakeOption("Full", Ntw::DisplayModes::Brightness::Full),
};
#endif

class Manager : public ModeSelect::SupportedModesManager {
public:
	ModeOptionsProvider getModeOptionsProvider(EndpointId endpoint) const override
	{
		if (Ntw::IsLedEndpoint(endpoint)) {
			return ModeOptionsProvider(sLedOptions, sLedOptions + ARRAY_SIZE(sLedOptions));
		}
		if (endpoint == Ntw::kEndpointLedBrightness) {
			return ModeOptionsProvider(sLedBrightnessOptions,
						   sLedBrightnessOptions + ARRAY_SIZE(sLedBrightnessOptions));
		}
		if (endpoint == Ntw::kEndpointPressFeedback) {
			return ModeOptionsProvider(sPressFeedbackOptions,
						   sPressFeedbackOptions + ARRAY_SIZE(sPressFeedbackOptions));
		}
#ifdef CONFIG_NTW_MOTION
		if (endpoint == Ntw::kEndpointDisplayMode) {
			return ModeOptionsProvider(sDisplayModeOptions,
						   sDisplayModeOptions + ARRAY_SIZE(sDisplayModeOptions));
		}
		if (endpoint == Ntw::kEndpointDisplayBrightness) {
			return ModeOptionsProvider(sBrightnessOptions,
						   sBrightnessOptions + ARRAY_SIZE(sBrightnessOptions));
		}
#endif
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

} /* namespace */

namespace Ntw::ModeOptions
{

void PreServerInit()
{
	ModeSelect::setSupportedModesManager(&sManager);
}

bool IsValid(uint16_t endpoint, uint8_t mode)
{
	const Option *option = nullptr;

	return sManager.getModeOptionByMode(endpoint, mode, &option) == Status::Success;
}

} /* namespace Ntw::ModeOptions */
