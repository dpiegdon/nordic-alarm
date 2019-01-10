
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

float Si7020I2cSensor::RHCodeToHumidity(uint16_t rhcode)
{ return 125. * __ntohs(rhcode) / 65536. - 6.; }

float Si7020I2cSensor::TempCodeToTemperature(uint16_t tempcode)
{ return 175.72 * __ntohs(tempcode) / 65536. - 46.85; }

float Si7020I2cSensor::ReadHumidity(void)
{
	uint8_t txbuf = Command_MeasureRelativeHumidity_HoldMaster;
	uint16_t rxbuf;

	if(NRFX_SUCCESS == nrfx_twim_tx(mTwimInstance, mAddress, &txbuf, sizeof(txbuf), true))
		if(NRFX_SUCCESS == nrfx_twim_rx(mTwimInstance, mAddress, (uint8_t*)&rxbuf, sizeof(rxbuf)))
			return RHCodeToHumidity(rxbuf);

	return -99.;
}

float Si7020I2cSensor::ReadTemperature(void)
{
	uint8_t txbuf = Command_MeasureTemperature_HoldMaster;
	uint16_t rxbuf;

	if(NRFX_SUCCESS == nrfx_twim_tx(mTwimInstance, mAddress, &txbuf, sizeof(txbuf), true))
		if(NRFX_SUCCESS == nrfx_twim_rx(mTwimInstance, mAddress, (uint8_t*)&rxbuf, sizeof(rxbuf)))
			return TempCodeToTemperature(rxbuf);

	return -999.;
}

std::pair<float, float> Si7020I2cSensor::ReadHumidityTemperature(void)
{
	float humidity = -99.;
	float temperature = -999.;
	uint8_t txbuf;
	uint16_t rxbuf;

	txbuf = Command_MeasureRelativeHumidity_HoldMaster;
	if(NRFX_SUCCESS == nrfx_twim_tx(mTwimInstance, mAddress, &txbuf, sizeof(txbuf), true))
		if(NRFX_SUCCESS == nrfx_twim_rx(mTwimInstance, mAddress, (uint8_t*)&rxbuf, sizeof(rxbuf)))
			humidity = RHCodeToHumidity(rxbuf);

	txbuf = Command_ReadTempFromRHMeasurement;
	if(NRFX_SUCCESS == nrfx_twim_tx(mTwimInstance, mAddress, &txbuf, sizeof(txbuf), true))
		if(NRFX_SUCCESS == nrfx_twim_rx(mTwimInstance, mAddress, (uint8_t*)&rxbuf, sizeof(rxbuf)))
			temperature = TempCodeToTemperature(rxbuf);

	return std::pair<float,float>(humidity, temperature);
}

