/*
 * Humidity correction for sensor self-heating, see humidity_correct.h.
 *
 * SPDX-License-Identifier: MIT
 */

#include "humidity_correct.h"

#include <math.h>

/* Saturation vapour pressure over water, Magnus formula. Only ratios are
 * used, so the constant factor is left out. */
static double saturation(double celsius)
{
	return exp(17.62 * celsius / (243.12 + celsius));
}

int32_t ntw_humidity_correct(int32_t humidity_centi, int32_t sensor_temp_centi, int32_t room_temp_centi)
{
	if (sensor_temp_centi == room_temp_centi) {
		return humidity_centi < 0 ? 0 : humidity_centi > 10000 ? 10000 : humidity_centi;
	}

	const double corrected = humidity_centi * saturation(sensor_temp_centi / 100.0) /
				 saturation(room_temp_centi / 100.0);

	if (!(corrected > 0.0)) {
		return 0;
	}
	return corrected >= 10000.0 ? 10000 : (int32_t)(corrected + 0.5);
}
