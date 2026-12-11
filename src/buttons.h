/*
 * The push buttons.
 *
 * GPIO edges are debounced and turned into gestures (src/buttons/), which
 * are reported to the Matter controller as Generic Switch events of the
 * button's endpoint.
 */

#pragma once

#include <cstddef>

namespace Ntw::Buttons
{

bool Init();

/** Momentary state of the pin, not debounced. Valid after Init(). */
bool IsPressed(size_t button);

} /* namespace Ntw::Buttons */
