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

/** Called on the system work queue for every debounced press and release. */
using ActivityHook = void (*)();

bool Init(ActivityHook hook = nullptr);

/** Any thread: flash a button's own LED briefly when it is pressed. */
void SetPressFeedback(bool enabled);

/** Momentary state of the pin, not debounced. Valid after Init(). */
bool IsPressed(size_t button);

} /* namespace Ntw::Buttons */
