
#include <cstdio>
#include <cstring>

#include "mpu9250_spi_sensor.h"

Mpu9250SpiSensor::Mpu9250SpiSensor(uint32_t sck, uint32_t mosi, uint32_t miso, uint32_t ss)
{
	mSpimInstance.p_reg = NRFX_CONCAT_2(NRF_SPIM, 0);
	mSpimInstance.drv_inst_idx = NRFX_CONCAT_3(NRFX_SPIM, 0, _INST_IDX);

	mSpimConfig.sck_pin = sck;
	mSpimConfig.mosi_pin = mosi;
	mSpimConfig.miso_pin = miso;
	mSpimConfig.ss_pin = ss;

	mSpimConfig.ss_active_high = false;
	mSpimConfig.irq_priority = NRFX_SPIM_DEFAULT_CONFIG_IRQ_PRIORITY;
	mSpimConfig.orc = 0xFF;
	mSpimConfig.frequency = NRF_SPIM_FREQ_1M;
	mSpimConfig.mode = NRF_SPIM_MODE_3;
	mSpimConfig.bit_order = NRF_SPIM_BIT_ORDER_MSB_FIRST;

	if(NRFX_SUCCESS != nrfx_spim_init(&mSpimInstance, &mSpimConfig, NULL, NULL)) {
		printf("spim init failed\r\n");
		while(1) { };
	}
}

void Mpu9250SpiSensor::ReadValues(void)
{
	uint8_t txbuf[2];
	uint8_t rxbuf[2];

	for(int r = 0x3b; r <= 0x40; ++r) {
		const bool read = true;

		memset(txbuf, 0, sizeof(txbuf));
		txbuf[0] = (read?1:0)<<7 | r;

		nrfx_spim_xfer_desc_t xfer;
		xfer.p_tx_buffer = txbuf;
		xfer.tx_length = sizeof(txbuf);
		xfer.p_rx_buffer = rxbuf;
		xfer.rx_length = sizeof(rxbuf);

		if(NRFX_SUCCESS == nrfx_spim_xfer(&mSpimInstance, &xfer, 0)) {
			for(unsigned i = 1; i < sizeof(rxbuf); ++i)
				printf("%02x ", rxbuf[1]);
		}
	}
	printf("\r\n");
}

