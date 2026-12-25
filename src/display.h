/*
 * OLED output: renders one of the screens of src/ui into a framebuffer and
 * pushes it to the SSD1306 when it changed.
 *
 * Call all functions from the application thread only.
 */

#pragma once

#include "ui/ui.h"

namespace Ntw::Display
{

bool Init();

void ShowClock(const ui_clock_view &view);
void ShowPairing(const ui_pairing_view &view);
void ShowBoot(const ui_boot_view &view);
/** Switches the panel off or on; the content is kept. */
void SetPower(bool on);
/** 0 = low, 1 = medium (the default after Init), 2 = full. */
void SetBrightness(int level);

void ShowMessage(const char *title, const char *line1, const char *line2, int progressPercent = -1);

} /* namespace Ntw::Display */
