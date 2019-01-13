#pragma once

#include "nrfx_gpiote.h"


inline void setLed(nrfx_gpiote_pin_t pin)
{
	nrfx_gpiote_out_set(pin);
}

inline void clearLed(nrfx_gpiote_pin_t pin)
{
	nrfx_gpiote_out_clear(pin);
}

inline void toggleLed(nrfx_gpiote_pin_t pin)
{
	nrfx_gpiote_out_toggle(pin);
}

void initKeyboard(void);

