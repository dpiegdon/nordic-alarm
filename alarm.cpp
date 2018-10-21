
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "nrf_gpio.h"

#include "uart.h"
#include "motionsensor.h"
#include "display.h"
#include "syscalls.h"

int main(void)
{
	uart_init( NRF_GPIO_PIN_MAP(1,10)
		 , NRF_GPIO_PIN_MAP(1,11)
		 , NRF_UARTE_PSEL_DISCONNECTED
		 , NRF_UARTE_PSEL_DISCONNECTED
		 );

	printf("\r\nUART ok.\r\n");

	motionsensor_init(NRF_GPIO_PIN_MAP(0, 5)
			, NRF_GPIO_PIN_MAP(0, 6)
			, NRF_GPIO_PIN_MAP(0, 7)
			, NRF_GPIO_PIN_MAP(0, 8)
			);

	SSD1306I2cDisplay disp(NRF_GPIO_PIN_MAP(1, 1)
		   , NRF_GPIO_PIN_MAP(1, 2)
		   );
	syscalls_set_display(&disp);

	// disable line-buffering
	setvbuf(stdout, NULL, _IONBF, 0);

	for(int i = 0; /* nil */; ++i) {
		printf("This is line %d.\r\n", i);
		nrfx_coredep_delay_us(200000);
	}
	while (1) {
		motionsensor_read_valus();
		nrfx_coredep_delay_us(1000);
	}
}

