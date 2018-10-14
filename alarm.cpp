
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "nrf_gpio.h"

#include "uart.h"
#include "motionsensor.h"
#include "display.h"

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

	Display disp(NRF_GPIO_PIN_MAP(1, 1)
		   , NRF_GPIO_PIN_MAP(1, 2)
		   );

	while (1) {
		disp.Test();
	};
}

