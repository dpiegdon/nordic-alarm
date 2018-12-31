#pragma once

#include "nrfx_gpiote.h"

void initLed(nrfx_gpiote_pin_t pin);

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

void initKey(nrfx_gpiote_pin_t key, void(*eventHandler)(nrfx_gpiote_pin_t, nrf_gpiote_polarity_t));

