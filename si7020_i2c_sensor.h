#pragma once

#include "nrfx_twim.h"
#include "nrfx_gpiote.h"

class Si7020I2cSensor {
public:
	Si7020I2cSensor(nrfx_twim_t *twimInstance);
	~Si7020I2cSensor(void);

	float ReadTemperature(void);
	float ReadHumidity(void);
private:
	nrfx_twim_t *mTwimInstance;
	uint8_t const mAddress;
};

