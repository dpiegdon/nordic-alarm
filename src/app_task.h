/*
 * Application main loop: brings up the hardware and the Matter stack, then
 * runs the user interface (display, system button, status LED) from a
 * periodic tick on the application thread.
 */

#pragma once

#include <lib/core/CHIPError.h>

namespace Ntw::AppTask
{

/** Runs the application; returns only on a fatal initialisation error. */
CHIP_ERROR Run();

} /* namespace Ntw::AppTask */
