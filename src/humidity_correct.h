/*
 * Relative humidity depends on temperature: a sensor that is warmer than
 * the room reads too dry. Given the temperature the sensor measured and the
 * corrected room temperature, this converts the reading to what it would be
 * at room temperature (same amount of water vapour, Magnus formula).
 *
 * Portable C, tested on the host (tests/host/humidity).
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef NTW_HUMIDITY_CORRECT_H_
#define NTW_HUMIDITY_CORRECT_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** All values in 1/100 (percent RH, degrees Celsius). Result is 0..10000. */
int32_t ntw_humidity_correct(int32_t humidity_centi, int32_t sensor_temp_centi, int32_t room_temp_centi);

#ifdef __cplusplus
}
#endif

#endif /* NTW_HUMIDITY_CORRECT_H_ */
