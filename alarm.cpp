
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "nrf_gpio.h"
#include "nrf_nvmc.h"
#include "nrfx_gpiote.h"

#include "uarte.h"
#include "mpu9250_spi_sensor.h"
#include "ssd1306_i2c_display.h"
#include "si7020_i2c_sensor.h"
#include "keyboard.h"
#include "rtc.h"
#include "radio.h"
#include "syscalls.h"

namespace {

	volatile bool interruptTriggered;
	nrfx_gpiote_pin_t wakeOnMotionPin;

	void motionEventHandler(nrfx_gpiote_pin_t pin, nrf_gpiote_polarity_t action)
	{
		if(pin == wakeOnMotionPin)
			if(NRF_GPIOTE_POLARITY_HITOLO == action)
				interruptTriggered = true;
	}
}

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

void initTwi(nrfx_twim_t *twimInstance, nrfx_gpiote_pin_t sck, nrfx_gpiote_pin_t sda)
{
	nrfx_twim_config_t twimConfig;

	twimInstance->p_twim       = NRF_TWIM1;
	twimInstance->drv_inst_idx = NRFX_TWIM1_INST_IDX;

	twimConfig.scl = sck;
	twimConfig.sda = sda;
	twimConfig.frequency = (nrf_twim_frequency_t)104857600; // magic value for 400 KHz
	twimConfig.interrupt_priority = NRFX_TWIM_DEFAULT_CONFIG_IRQ_PRIORITY;
	twimConfig.hold_bus_uninit = NRFX_TWIM_DEFAULT_CONFIG_HOLD_BUS_UNINIT;

	nrfx_err_t r;
	if(NRFX_SUCCESS != (r = nrfx_twim_init(twimInstance, &twimConfig, NULL, NULL))) {
		printf("twim init failed: %s\r\n",
				(r == NRFX_ERROR_INVALID_STATE) ? "invalid state" :
				(r == NRFX_ERROR_BUSY) ? "busy" :
				"?");
		while(1) { };
	}

	nrfx_twim_enable(twimInstance);
}

void deinitTwi(nrfx_twim_t *twimInstance)
{
	nrfx_twim_disable(twimInstance);
}

int flash_writes = 0;
void setupUICR(void)
{
	if((NRF_UICR->NFCPINS & UICR_NFCPINS_PROTECT_Msk) != (UICR_NFCPINS_PROTECT_Disabled << UICR_NFCPINS_PROTECT_Pos)) {
		nrf_nvmc_write_word((uint32_t)&NRF_UICR->NFCPINS,
				(0xffffffff & ~UICR_NFCPINS_PROTECT_Msk)
				| (UICR_NFCPINS_PROTECT_Disabled << UICR_NFCPINS_PROTECT_Pos));
		++flash_writes;
	}

	if((NRF_UICR->REGOUT0 & UICR_REGOUT0_VOUT_Msk) != (UICR_REGOUT0_VOUT_3V3 << UICR_REGOUT0_VOUT_Pos)) {
		nrf_nvmc_write_word((uint32_t)&NRF_UICR->REGOUT0,
				(0xffffffff & ~UICR_REGOUT0_VOUT_Msk)
				| (UICR_REGOUT0_VOUT_3V3 << UICR_REGOUT0_VOUT_Pos));
		++flash_writes;
	}
}

int main(void)
{
	nrfx_twim_t twimInstance;
	nrfx_rtc_t rtcInstance;



	setupUICR();

	Uarte uarte(uartTx, uartRx, uartCts, uartRts);
	stdio_via_uarte(&uarte);

	initTwi(&twimInstance, displaySck, displaySda);

	Ssd1306I2cDisplay disp(&twimInstance);
	stdio_via_ssd1306(&disp);

	// disable line-buffering
	//setvbuf(stdout, NULL, _IONBF, 0); // FIXME triggers bug

	while(flash_writes) {
		// infinite loop during production setup
		printf("%d flash writes\n\r", flash_writes);
		nrfx_coredep_delay_us(1000000);
	}



	Si7020I2cSensor tempSensor(&twimInstance);

	Mpu9250SpiSensor motionSensor(motionSck, motionMosi, motionMiso, motionSs);
	nrfx_coredep_delay_us(10000); // wait for sensor to settle

	wakeOnMotionPin = motionInt;
	interruptTriggered = false;
	if(!motionSensor.SetupWakeOnMotionInterrupt(wakeOnMotionPin, 0.024, motionEventHandler)) {
		printf("MotionInt bad\r\n");
	};

	initKeyboard();

	initRtc(&rtcInstance);
	disp.Clear();

	initRadio();



	int16_t x = 0;
	int16_t y = 0;
	int16_t z = 0;
	while (1) {
		uint8_t intflags;
		char intMark = 0;
		if(interruptTriggered) {
			if(motionSensor.AcknowledgeInterrupt(&intflags))
				intMark = (intflags & motionSensor.regIntStatus_WOM) ? '+' : '?';
			interruptTriggered = false;
		}

		int16_t new_x, new_y, new_z;
		if(motionSensor.ReadAccel(&new_x, &new_y, &new_z)) {
			printf("%+5d %+5d %+5d %c \n\r",
					int(new_x-x)/10,
					int(new_y-y)/10,
					int(new_z-z)/10,
					intMark);
			x = new_x;
			y = new_y;
			z = new_z;
		}

		std::pair<float, float> humidityTemp = tempSensor.ReadHumidityTemperature();
		printf("T:%+5.1f C H:%4.1f%%RH\n\r", humidityTemp.second, humidityTemp.first);

		printTime();

		transmit();
		printReceived();

		nrfx_coredep_delay_us(1000000);
		printf("\n\n\n\r");
	}

	stdio_via_ssd1306(NULL);
	stdio_via_uarte(NULL);
}

