/*
 * What the motion sensor is used for:
 *
 *   - "motion" endpoint (Occupancy Sensor): on while the board is being
 *     moved or shaken, and for a hold time afterwards
 *   - "tap" endpoint (Generic Switch): a tap or knock on the case
 *   - display sleep: the display goes dark after a while without taps or
 *     key presses, if the display mode (display_modes.h) says so
 *
 * Boards without a working sensor do not show the first two endpoints.
 */

#pragma once

namespace Ntw::Presence
{

/** Probes the sensor and starts sampling. Call before the Matter stack starts. */
void Init();

/** Matter thread, after the server has been initialised. */
void PostServerInit();

/** Application thread, periodically. */
void Tick();

/** Any thread: the user did something (pressed or released a button). */
void NoteButtonActivity();

/** Any thread: the display mode was changed; the idle time starts again. */
void NoteSettingChanged();

/** True when the display should be dark right now. */
bool DisplayShouldSleep();

} /* namespace Ntw::Presence */
