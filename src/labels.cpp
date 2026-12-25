/*
 * One label per endpoint: { "ha_entitylabel", <name> }. That label name is
 * the one Home Assistant evaluates for devices with the test vendor ID and
 * product ID 0x8000; it puts the value in brackets behind the entity name.
 */

#include "labels.h"

#include "hw.h"

#include <lib/support/CHIPMem.h>
#include <lib/support/CHIPMemString.h>

#include <cstdio>

using namespace chip;
using chip::DeviceLayer::DeviceInfoProvider;

namespace
{

constexpr char kLabelName[] = "ha_entitylabel";

/* False: the endpoint has no label. */
bool NameOf(EndpointId endpoint, char *name, size_t size)
{
	if (endpoint >= Ntw::kEndpointFirstLed && endpoint < Ntw::kEndpointFirstButton) {
		snprintf(name, size, "Signal LED %u", endpoint - Ntw::kEndpointFirstLed + 1u);
		return true;
	}
	if (endpoint >= Ntw::kEndpointFirstButton && endpoint < Ntw::kEndpointAfterButtons) {
		snprintf(name, size, "%u", endpoint - Ntw::kEndpointFirstButton + 1u);
		return true;
	}
	const char *text = nullptr;

	switch (endpoint) {
	case Ntw::kEndpointLedBrightness:
		text = "Signal LED brightness";
		break;
	case Ntw::kEndpointPressFeedback:
		text = "Button press feedback";
		break;
#ifdef CONFIG_NTW_DISPLAY
	case Ntw::kEndpointOutdoorTemperature:
		text = "Display value";
		break;
#endif
#ifdef CONFIG_NTW_MOTION
	case Ntw::kEndpointMotion:
		text = "Motion";
		break;
	case Ntw::kEndpointTap:
		text = "Tap";
		break;
	case Ntw::kEndpointDisplayMode:
		text = "Display";
		break;
	case Ntw::kEndpointDisplayBrightness:
		text = "Display brightness";
		break;
#endif
	default:
		break;
	}
	if (text != nullptr) {
		Platform::CopyString(name, size, text);
		return true;
	}
	return false;
}

class LabelIterator : public DeviceInfoProvider::FixedLabelIterator {
public:
	explicit LabelIterator(EndpointId endpoint) { mValid = NameOf(endpoint, mName, sizeof(mName)); }

	size_t Count() override { return mValid ? 1 : 0; }

	bool Next(DeviceInfoProvider::FixedLabelType &item) override
	{
		if (!mValid || mDone) {
			return false;
		}
		mDone = true;
		item.label = CharSpan::fromCharString(kLabelName);
		item.value = CharSpan::fromCharString(mName);
		return true;
	}

	void Release() override { Platform::Delete(this); }

private:
	char mName[24];
	bool mValid = false;
	bool mDone = false;
};

} /* namespace */

namespace Ntw
{

DeviceInfoProvider::FixedLabelIterator *LabelProvider::IterateFixedLabel(EndpointId endpoint)
{
	return Platform::New<LabelIterator>(endpoint);
}

} /* namespace Ntw */
