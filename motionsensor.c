
#include <stdio.h>
#include <string.h>

#include "nrfx_spim.h"

#include "motionsensor.h"

static nrfx_spim_t spim0 = NRFX_SPIM_INSTANCE(0);
static nrfx_spim_config_t spim0_config = {
	.ss_active_high = false,
	.irq_priority = NRFX_SPIM_DEFAULT_CONFIG_IRQ_PRIORITY,
	.orc = 0xFF,
	.frequency = NRF_SPIM_FREQ_1M,
	.mode = NRF_SPIM_MODE_3,
	.bit_order = NRF_SPIM_BIT_ORDER_MSB_FIRST,
	NRFX_SPIM_DEFAULT_EXTENDED_CONFIG
};

void motionsensor_init(uint32_t sck, uint32_t mosi, uint32_t miso, uint32_t ss)
{
	spim0_config.sck_pin = sck;
	spim0_config.mosi_pin = mosi;
	spim0_config.miso_pin = miso;
	spim0_config.ss_pin = ss;

	if(NRFX_SUCCESS != nrfx_spim_init(&spim0, &spim0_config, NULL, NULL)) {
		printf("spim init failed\r\n");
		while(1) { };
	}
}

void motionsensor_read_valus(void)
{
	uint8_t txbuf[2];
	uint8_t rxbuf[2];

	for(int r = 0x3b; r <= 0x40; ++r) {
		const bool read = true;
		memset(txbuf, 0, sizeof(txbuf));
		txbuf[0] = (read?1:0)<<7 | r;
		nrfx_spim_xfer_desc_t xfer = NRFX_SPIM_SINGLE_XFER(
							txbuf, sizeof(txbuf),
							rxbuf, sizeof(rxbuf));
		if(NRFX_SUCCESS == nrfx_spim_xfer(&spim0, &xfer, 0)) {
			for(unsigned i = 1; i < sizeof(rxbuf); ++i)
				printf("%02x ", rxbuf[1]);
		}
	}
	printf("\r");
}

