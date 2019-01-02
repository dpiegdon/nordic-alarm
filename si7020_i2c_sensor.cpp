
#include "si7020_i2c_sensor.h"
#include "machine/endian.h"

Si7020I2cSensor::Si7020I2cSensor(nrfx_twim_t *twimInstance)
	: mTwimInstance(twimInstance)
	, mAddress(0x40)
{
}

Si7020I2cSensor::~Si7020I2cSensor(void)
{
}

float Si7020I2cSensor::ReadTemperature(void)
{
	uint8_t txbuf;
	txbuf = 0xe3;	// measure temp, hold master mode
	if(NRFX_SUCCESS != nrfx_twim_tx(mTwimInstance, mAddress, &txbuf, sizeof(txbuf), true))
		return -999.;

	uint16_t rxbuf;
	if(NRFX_SUCCESS != nrfx_twim_rx(mTwimInstance, mAddress, (uint8_t*)&rxbuf, sizeof(rxbuf)))
		return -999.;
	rxbuf = __ntohs(rxbuf);

	return 175.72 * rxbuf / 65536 - 46.85;
}

float Si7020I2cSensor::ReadHumidity(void)
{
	uint8_t txbuf;
	txbuf = 0xe5;	// measure rel. humidity, hold master mode
	if(NRFX_SUCCESS != nrfx_twim_tx(mTwimInstance, mAddress, &txbuf, sizeof(txbuf), true))
		return -99.;

	uint16_t rxbuf;
	if(NRFX_SUCCESS != nrfx_twim_rx(mTwimInstance, mAddress, (uint8_t*)&rxbuf, sizeof(rxbuf)))
		return -99.;
	rxbuf = __ntohs(rxbuf);

	return 125. * rxbuf / 64435 - 6;
}

