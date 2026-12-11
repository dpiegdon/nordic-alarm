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
	/* A finished tap sequence: 1 = single tap, 2 = double tap. */
	void (*taps)(uint8_t count);
};

/** False if the board has no motion sensor; nothing is started then. */
bool Init(const Handlers &handlers);

bool IsAvailable();

/** A button was pressed or released: jolts around now are not taps. */
void NoteButtonActivity();

} /* namespace Ntw::Motion */
