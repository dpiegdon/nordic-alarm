
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "nrf_gpio.h"

#include "uarte.h"
#include "mpu9250_spi_sensor.h"
#include "ssd1306_i2c_display.h"
#include "syscalls.h"

int main(void)
{
#if 0
	Uarte uarte(	NRF_GPIO_PIN_MAP(1,10),
			NRF_GPIO_PIN_MAP(1,11),
			NRF_UARTE_PSEL_DISCONNECTED,
			NRF_UARTE_PSEL_DISCONNECTED);
	stdio_via_uarte(&uarte);
#endif

#if 1
	Ssd1306I2cDisplay disp(	NRF_GPIO_PIN_MAP(1, 1),
				NRF_GPIO_PIN_MAP(1, 2));
	stdio_via_ssd1306(&disp);
#endif

	Mpu9250SpiSensor motionSensor(	NRF_GPIO_PIN_MAP(0, 5),
					NRF_GPIO_PIN_MAP(0, 6),
					NRF_GPIO_PIN_MAP(0, 7),
					NRF_GPIO_PIN_MAP(0, 8));

	// disable line-buffering
	//setvbuf(stdout, NULL, _IONBF, 0); // FIXME triggers bug

	nrfx_coredep_delay_us(25000);

#if 1
	if(motionSensor.ModeWakeOnMotion(0.012))
		printf("MotionInt ok\r\n");
	else
		printf("MotionInt bad\r\n");
#endif

	int16_t x = 0;
	int16_t y = 0;
	int16_t z = 0;
	while (1) {
		uint8_t intflags;
		char intMark = '?';
		if(motionSensor.AcknowledgeInterrupt(&intflags))
			intMark = (intflags & motionSensor.regIntStatus_WOM) ? '+' : ' ';

		int16_t new_x, new_y, new_z;
		if(motionSensor.ReadAccel(&new_x, &new_y, &new_z)) {
			printf("%+5d %+5d %+5d %c\r",
					int(new_x-x)/10,
					int(new_y-y)/10,
					int(new_z-z)/10,
					intMark);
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

