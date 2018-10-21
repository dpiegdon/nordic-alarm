#pragma once

#include "uarte.h"
#include "ssd1306_i2c_display.h"

// use UARTE for all stdio
void stdio_via_uarte(Uarte * uarte);

// use SSD1306 for all stdio
void stdio_via_ssd1306(SSD1306I2cDisplay * new_display);

