/*
 * Callbacks from the Matter data model into the application.
 */

#include "buttons.h"
#include "hw.h"
#include "leds.h"
#include "mode_options.h"
#ifdef CONFIG_NTW_MOTION
#include "display_modes.h"
#endif

#include <app-common/zap-generated/ids/Attributes.h>
#include <app-common/zap-generated/ids/Clusters.h>
#include <app/ConcreteAttributePath.h>
#include <app/util/config.h>

using namespace chip;
using namespace chip::app::Clusters;

/* The endpoint layout in hw.h is derived from the devicetree, the data model
 * from the .zap file; they must describe the same board variant. */
static_assert(Ntw::kEndpointCount == FIXED_ENDPOINT_COUNT,
	      "Endpoints of the board variant (hw.h) do not match the .zap data model");

/* Called on the Matter thread after an attribute changed its value. */
void MatterPostAttributeChangeCallback(const app::ConcreteAttributePath &path, uint8_t type, uint16_t size,
				       uint8_t *value)
{
	if (path.mClusterId == OnOff::Id && path.mAttributeId == OnOff::Attributes::OnOff::Id &&
	    Ntw::IsLedEndpoint(path.mEndpointId) && size >= 1) {
		Ntw::Leds::SetOn(path.mEndpointId - Ntw::kEndpointFirstLed, *value != 0);
	}
	if (path.mClusterId == OnOff::Id && path.mAttributeId == OnOff::Attributes::OnOff::Id &&
	    path.mEndpointId == Ntw::kEndpointPressFeedback && size >= 1) {
		Ntw::Buttons::SetPressFeedback(*value != 0);
	}
	if (path.mClusterId == ModeSelect::Id && path.mAttributeId == ModeSelect::Attributes::CurrentMode::Id &&
	    size >= 1) {
		if (path.mEndpointId == Ntw::kEndpointLedBrightness) {
			Ntw::Leds::SetBrightness(*value);
		} else if (Ntw::IsLedEndpoint(path.mEndpointId)) {
			if (Ntw::ModeOptions::IsValid(path.mEndpointId, *value)) {
				Ntw::Leds::SetMode(path.mEndpointId - Ntw::kEndpointFirstLed,
						   static_cast<Ntw::Leds::Mode>(*value));
			}
		}
#ifdef CONFIG_NTW_MOTION
		else {
			Ntw::DisplayModes::OnModeChanged(path.mEndpointId, *value);
		}
#endif
	}
}
