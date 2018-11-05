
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
	Uarte uarte(NRF_GPIO_PIN_MAP(1,10)
		 , NRF_GPIO_PIN_MAP(1,11)
		 , NRF_UARTE_PSEL_DISCONNECTED
		 , NRF_UARTE_PSEL_DISCONNECTED
		 );
	stdio_via_uarte(&uarte);

	Ssd1306I2cDisplay disp(NRF_GPIO_PIN_MAP(1, 1)
		   , NRF_GPIO_PIN_MAP(1, 2)
		   );
	stdio_via_ssd1306(&disp);

	Mpu9250SpiSensor motionSensor(	NRF_GPIO_PIN_MAP(0, 5),
					NRF_GPIO_PIN_MAP(0, 6),
					NRF_GPIO_PIN_MAP(0, 7),
					NRF_GPIO_PIN_MAP(0, 8)  );

	// disable line-buffering
	//setvbuf(stdout, NULL, _IONBF, 0); // FIXME triggers bug

	while (1) {
		int16_t x, y, z;
		if(motionSensor.ReadAccel(&x, &y, &z))
			printf("%+d %+d %+d\r\n", int(x), int(y), int(z));
		nrfx_coredep_delay_us(1000);
	}

	stdio_via_ssd1306(NULL);
	stdio_via_uarte(NULL);
}

