/*
 * Motion sensing: samples the accelerometer and turns it into "motion" and
 * "tap" events (src/motion/motion_detect.c).
 */

#pragma once

#include <cstdint>

namespace Ntw::Motion
{

struct Handlers {
	/* Both called on the motion thread. */
	void (*motion)();
	void (*tap)();
};

/** False if the board has no motion sensor; nothing is started then. */
bool Init(const Handlers &handlers);

bool IsAvailable();

/** A button was pressed or released: jolts around now are not taps. */
void NoteButtonActivity();

} /* namespace Ntw::Motion */
