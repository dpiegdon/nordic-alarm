/*
 * What the motion sensor is used for:
 *
 *   - "motion" endpoint (Occupancy Sensor): on while the board is being
 *     moved or shaken, and for a hold time afterwards
 *   - "tap" endpoint (Generic Switch): single and double taps on the case
 *   - display sleep: with the "display sleep" setting switched on, the
 *     display goes dark after a while without motion, taps or key presses
 *
 * Boards without the sensor do not show these endpoints.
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

/** Matter thread: the "display sleep" setting changed. */
void SetDisplaySleep(bool enabled);

/** True when the display should be dark right now. */
bool DisplayShouldSleep();

} /* namespace Ntw::Presence */
