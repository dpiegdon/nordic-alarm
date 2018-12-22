
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "nrf_gpio.h"
#include "nrfx_gpiote.h"

#include "uarte.h"
#include "mpu9250_spi_sensor.h"
#include "ssd1306_i2c_display.h"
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

#define USE_DISPLAY		1
#define USE_UART		1

int main(void)
{
#if USE_UART
	Uarte uarte(	NRF_GPIO_PIN_MAP(0, 10),
			NRF_GPIO_PIN_MAP(0, 9),
			NRF_UARTE_PSEL_DISCONNECTED,
			NRF_UARTE_PSEL_DISCONNECTED);
	stdio_via_uarte(&uarte);
#endif

#if USE_DISPLAY
	Ssd1306I2cDisplay disp(	NRF_GPIO_PIN_MAP(1, 9),
				NRF_GPIO_PIN_MAP(0, 5));
	stdio_via_ssd1306(&disp);
#endif

	// disable line-buffering
	//setvbuf(stdout, NULL, _IONBF, 0); // FIXME triggers bug

	Mpu9250SpiSensor motionSensor(	NRF_GPIO_PIN_MAP(1, 13),
					NRF_GPIO_PIN_MAP(0, 28),
					NRF_GPIO_PIN_MAP(0, 3),
					NRF_GPIO_PIN_MAP(1, 11));
	nrfx_coredep_delay_us(10000); // wait for sensor to settle

	wakeOnMotionPin = NRF_GPIO_PIN_MAP(1, 10);
	interruptTriggered = false;
	if(!motionSensor.SetupWakeOnMotionInterrupt(wakeOnMotionPin, 0.024, motionEventHandler)) {
		printf("MotionInt bad\r\n");
	};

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
			printf("%+5d %+5d %+5d %c%c\r",
					int(new_x-x)/10,
					int(new_y-y)/10,
					int(new_z-z)/10,
					intMark,
					intMark ? '\n' : 0);
			fflush(stdout);
			x = new_x;
			y = new_y;
			z = new_z;
		}


#if 0
		nrfx_coredep_delay_us(100000);
#endif
	}

	stdio_via_ssd1306(NULL);
	stdio_via_uarte(NULL);
}

