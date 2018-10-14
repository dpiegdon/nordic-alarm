
#include "uart.h"

nrfx_uarte_t uart0 = NRFX_UARTE_INSTANCE(0);

static nrfx_uarte_config_t uart0_config = {
	.hwfc = NRFX_UART_DEFAULT_CONFIG_HWFC,
	.parity = NRFX_UART_DEFAULT_CONFIG_PARITY,
	.baudrate = NRFX_UART_DEFAULT_CONFIG_BAUDRATE,
	.interrupt_priority = NRFX_UART_DEFAULT_CONFIG_IRQ_PRIORITY
};

void uart_init(uint32_t tx, uint32_t rx, uint32_t cts, uint32_t rts)
{
	uart0_config.pseltxd = tx;
	uart0_config.pselrxd = rx;
	uart0_config.pselcts = cts;
	uart0_config.pselrts = rts;

	if(NRFX_SUCCESS != nrfx_uarte_init(&uart0, &uart0_config, NULL))
		while(1) { /* endless */ };
}

