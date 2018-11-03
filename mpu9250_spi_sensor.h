#pragma once

#include "nrfx_spim.h"

#include <cstdint>

class Mpu9250SpiSensor {
public:
	Mpu9250SpiSensor(uint32_t sck, uint32_t mosi, uint32_t miso, uint32_t ss);
	void ReadValues(void);

private:
	nrfx_spim_t mSpimInstance;
	nrfx_spim_config_t mSpimConfig;

};

