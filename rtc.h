#pragma once

#include "nrfx_clock.h"
#include "nrfx_rtc.h"

void initRtc(nrfx_rtc_t *rtcInstance);
void printTime(void);

