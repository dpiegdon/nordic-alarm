#pragma once

#include "nrfx_gpiote.h"
#include "nrfx_uarte.h"

const nrfx_gpiote_pin_t uartTx =		NRF_GPIO_PIN_MAP(0, 10);
const nrfx_gpiote_pin_t uartRx =		NRF_GPIO_PIN_MAP(0, 9);
const nrfx_gpiote_pin_t uartCts =		NRF_UARTE_PSEL_DISCONNECTED;
const nrfx_gpiote_pin_t uartRts =		NRF_UARTE_PSEL_DISCONNECTED;
const nrfx_gpiote_pin_t displaySck =		NRF_GPIO_PIN_MAP(1, 9);
const nrfx_gpiote_pin_t displaySda =		NRF_GPIO_PIN_MAP(0, 5);
const nrfx_gpiote_pin_t motionSck =		NRF_GPIO_PIN_MAP(1, 13);
const nrfx_gpiote_pin_t motionMosi =		NRF_GPIO_PIN_MAP(0, 28);
const nrfx_gpiote_pin_t motionMiso =		NRF_GPIO_PIN_MAP(0, 3);
const nrfx_gpiote_pin_t motionSs =		NRF_GPIO_PIN_MAP(1, 11);
const nrfx_gpiote_pin_t motionInt =		NRF_GPIO_PIN_MAP(1, 10);
const nrfx_gpiote_pin_t keyLeft =		NRF_GPIO_PIN_MAP(0, 29);
const nrfx_gpiote_pin_t ledLeft =		NRF_GPIO_PIN_MAP(0, 2);
const nrfx_gpiote_pin_t keyDown =		NRF_GPIO_PIN_MAP(0, 6);
const nrfx_gpiote_pin_t ledDown =		NRF_GPIO_PIN_MAP(0, 26);
const nrfx_gpiote_pin_t keyUp =			NRF_GPIO_PIN_MAP(0, 30);
const nrfx_gpiote_pin_t ledUp =			NRF_GPIO_PIN_MAP(0, 31);
const nrfx_gpiote_pin_t keyRight =		NRF_GPIO_PIN_MAP(0, 4);
const nrfx_gpiote_pin_t ledRight =		NRF_GPIO_PIN_MAP(0, 8);
const nrfx_gpiote_pin_t keyOk =			NRF_GPIO_PIN_MAP(0, 17);
const nrfx_gpiote_pin_t ledOk =			NRF_GPIO_PIN_MAP(0, 15);
const nrfx_gpiote_pin_t keyCancel =		NRF_GPIO_PIN_MAP(0, 22);
const nrfx_gpiote_pin_t ledCancel =		NRF_GPIO_PIN_MAP(0, 20);
const nrfx_gpiote_pin_t irSignal =		NRF_GPIO_PIN_MAP(0, 24);
const nrfx_gpiote_pin_t ext1 =			NRF_GPIO_PIN_MAP(1, 2);
const nrfx_gpiote_pin_t ext2 =			NRF_GPIO_PIN_MAP(1, 4);
const nrfx_gpiote_pin_t ext3 =			NRF_GPIO_PIN_MAP(1, 6);
const nrfx_gpiote_pin_t ext4 =			NRF_GPIO_PIN_MAP(0, 13);

