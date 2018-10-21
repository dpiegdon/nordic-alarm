#pragma once

#include "nrfx_spim.h"

#include <cstdint>

class Mso9250SpiSensor {
public:
	Mso9250SpiSensor(uint32_t sck, uint32_t mosi, uint32_t miso, uint32_t ss);
	void ReadValues(void);

private:
	nrfx_spim_t mSpimInstance;
	nrfx_spim_config_t mSpimConfig;

};

