/*
 * Minimal MPU-9250 driver: accelerometer only, over SPI.
 */

#pragma once

#include <cstdint>

namespace Ntw::Mpu9250
{

/** Probes and configures the chip. False if there is none (or it is broken). */
bool Init();

/** Reads one acceleration sample in mg per axis (range +-4 g). */
bool Read(int16_t mg[3]);

} /* namespace Ntw::Mpu9250 */
