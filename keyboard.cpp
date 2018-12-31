
#include "keyboard.h"

void initLed(nrfx_gpiote_pin_t pin)
{
	nrfx_gpiote_out_config_t cfg;
	cfg.init_state = NRF_GPIOTE_INITIAL_VALUE_HIGH;
	cfg.task_pin = false;
	nrfx_gpiote_out_init(pin, &cfg);
}

void initKey(nrfx_gpiote_pin_t key, void(*eventHandler)(nrfx_gpiote_pin_t, nrf_gpiote_polarity_t))
{
	nrfx_gpiote_in_config_t cfg;
	cfg.sense = NRF_GPIOTE_POLARITY_TOGGLE;
	cfg.pull = NRF_GPIO_PIN_PULLUP;
	cfg.is_watcher = false;
	cfg.hi_accuracy = true;
	cfg.skip_gpio_setup = false;

	nrfx_gpiote_in_init(key, &cfg, eventHandler);
	nrfx_gpiote_in_event_enable(key, true);
}

