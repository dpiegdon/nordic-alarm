/*
 * The choices of all Mode Select endpoints (drop-down lists in Home
 * Assistant): the mode of every LED and, on boards with a display, the
 * display mode and brightness.
 */

#pragma once

#include <cstdint>

namespace Ntw::ModeOptions
{

/** Matter thread, before the server starts. */
void PreServerInit();

/** True if `mode` is one of the choices of the endpoint. */
bool IsValid(uint16_t endpoint, uint8_t mode);

} /* namespace Ntw::ModeOptions */
