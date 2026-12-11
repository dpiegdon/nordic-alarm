/*
 * Names for the endpoints (Fixed Label cluster), so that a controller can
 * show "Button (1)" or "Switch (Display always on)" instead of bare
 * endpoint numbers.
 */

#pragma once

#include <DeviceInfoProviderImpl.h>

namespace Ntw
{

class LabelProvider : public chip::DeviceLayer::DeviceInfoProviderImpl {
public:
	FixedLabelIterator *IterateFixedLabel(chip::EndpointId endpoint) override;
};

} /* namespace Ntw */
