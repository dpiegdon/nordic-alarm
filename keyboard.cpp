
#include "bsp.h"
#include "keyboard.h"

static void initLed(nrfx_gpiote_pin_t pin)
{
	nrfx_gpiote_out_config_t cfg;
	cfg.init_state = NRF_GPIOTE_INITIAL_VALUE_HIGH;
	cfg.task_pin = false;
	nrfx_gpiote_out_init(pin, &cfg);
}

static void initKey(nrfx_gpiote_pin_t key, void(*eventHandler)(nrfx_gpiote_pin_t, nrf_gpiote_polarity_t))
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

void keyPressHandler(nrfx_gpiote_pin_t key, nrf_gpiote_polarity_t polarity)
{
	(void) polarity;

	switch(key) {
		case keyLeft:
			toggleLed(ledLeft);
			break;
		case keyDown:
			toggleLed(ledDown);
			break;
		case keyUp:
			toggleLed(ledUp);
			break;
		case keyRight:
			toggleLed(ledRight);
			break;
		case keyOk:
			toggleLed(ledOk);
			break;
		case keyCancel:
			toggleLed(ledCancel);
			break;
		default:
			break;
	}
}

void irSignalHandler(nrfx_gpiote_pin_t key, nrf_gpiote_polarity_t polarity)
{
	(void) polarity;

	if(irSignal != key)
		return;

	if(0 == nrf_gpio_pin_read(irSignal))
		toggleLed(ledOk);
	else
		toggleLed(ledCancel);
}

void initKeyboard(void)
{
	initKey(keyLeft, keyPressHandler);
	initLed(ledLeft);
	initKey(keyDown, keyPressHandler);
	initLed(ledDown);
	initKey(keyUp, keyPressHandler);
	initLed(ledUp);
	initKey(keyRight, keyPressHandler);
	initLed(ledRight);
	initKey(keyOk, keyPressHandler);
	initLed(ledOk);
	initKey(keyCancel, keyPressHandler);
	initLed(ledCancel);
	initKey(irSignal, irSignalHandler);
}

