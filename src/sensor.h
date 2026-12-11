/*
 * Si7020 temperature / humidity sensor.
 *
 * Sample() reads the sensor, keeps the latest values for the display and
 * forwards them to the Matter Temperature Measurement and Relative Humidity
 * Measurement clusters.
 */

#pragma once

#include <cstdint>

namespace Ntw::Sensor
{

struct Reading {
	bool valid;
	int16_t temperatureCenti; /* 0.01 degC */
	uint16_t humidityCenti; /* 0.01 %RH */
};

bool Init();

/** Blocking measurement (a few tens of milliseconds). Call from one thread only. */
void Sample();

/** Latest reading; may be called from any thread. */
Reading Latest();

} /* namespace Ntw::Sensor */
