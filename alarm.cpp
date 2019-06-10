
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "nrf_nvmc.h"
#include "nrfx_gpiote.h"

#include "bsp.h"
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

static char vbuffer;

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

	// disable line-buffering (setting to _IONBF does not work)
	setvbuf(stdout, &vbuffer, _IOLBF, sizeof(vbuffer));

	while(flash_writes) {
		// infinite loop during production setup
		printf("%d flash writes\r\n", flash_writes);
		nrfx_coredep_delay_us(1000000);
	}



	Si7020I2cSensor tempSensor(&twimInstance);

	Mpu9250SpiSensor motionSensor(motionSck, motionMosi, motionMiso, motionSs);
	nrfx_coredep_delay_us(100000); // wait for sensor to settle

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
				intMark = (intflags & motionSensor.regIntStatus_WOM) ? '\b' : '?';
			interruptTriggered = false;
		}

		int16_t new_x, new_y, new_z;
		if(motionSensor.ReadAccel(&new_x, &new_y, &new_z)) {
			printf("%+5d %+5d %+5d %c\r\n",
					int(new_x-x)/10,
					int(new_y-y)/10,
					int(new_z-z)/10,
					intMark);
			x = new_x;
			y = new_y;
			z = new_z;
		}

		std::pair<float, float> humidityTemp = tempSensor.ReadHumidityTemperature();
		printf("T:%+5.1f C H:%4.1f%%RH\r\n", humidityTemp.second, humidityTemp.first);

		printTime();

		transmit();
		printReceived();

		nrfx_coredep_delay_us(50000);
		disp.ClearColumnsAfterCursor(false);
		disp.CursorSetPosition(0, 0);
	}

	stdio_via_ssd1306(NULL);
	stdio_via_uarte(NULL);
}

