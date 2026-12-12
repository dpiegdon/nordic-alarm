/*
 * The two display settings a controller can change, each a Mode Select
 * endpoint (a drop-down list in Home Assistant):
 *
 *   - display mode: off, on, or sleep after a while without activity
 *   - brightness: low, medium, full
 *
 * Both are remembered across restarts. Until a mode has been chosen, boards
 * with a working motion sensor sleep (a tap wakes them) and the others stay
 * on.
 */

#pragma once

#include <cstdint>

namespace Ntw::DisplayModes
{

/* The values are the mode numbers of the Matter endpoints. */
enum class Mode : uint8_t { Off = 0, On = 1, Sleep = 2 };
enum class Brightness : uint8_t { Low = 0, Medium = 1, Full = 2 };

/** Matter thread, before the server starts. */
void PreServerInit();

/** Matter thread, after the server has been initialised. */
void PostServerInit(bool tapCanWake);

/** Matter thread: the CurrentMode attribute of an endpoint changed. */
void OnModeChanged(uint16_t endpoint, uint8_t mode);

/** Any thread. */
Mode CurrentMode();
Brightness CurrentBrightness();

} /* namespace Ntw::DisplayModes */
