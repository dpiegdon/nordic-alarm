
#include <stdint.h>
#include <stdio.h>
#include <string.h>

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

	printf("ABCDEFGHIJKLMNOPQRSTUVWXYZ\r\n");
	nrfx_coredep_delay_us(500000);
	printf("abcdefghijklmnopqrstuvwxyz\r\n");
	nrfx_coredep_delay_us(500000);
	printf("0123456789\r\n");
	nrfx_coredep_delay_us(500000);
	printf("!@#$%%^&*()_+-=[]{};'\\:\"|,./<>?\r\n");
	nrfx_coredep_delay_us(500000);
	for(int i = 0; i < 16; ++i) {
		printf("this is line %d\r\n", i);
		nrfx_coredep_delay_us(200000);
	}
	disp.Test();
	while (1) {
		motionsensor_read_valus();
		nrfx_coredep_delay_us(1000);
	}
}

