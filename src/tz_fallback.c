/*
 * Built-in time zone, see tz_fallback.h.
 */

#include "tz_fallback.h"

/* Days since 1970-01-01 of a proleptic Gregorian date (month 1..12). */
static int64_t days_from_civil(int64_t y, unsigned int m, unsigned int d)
{
	y -= m <= 2;

	const int64_t era = (y >= 0 ? y : y - 399) / 400;
	const unsigned int yoe = (unsigned int)(y - era * 400);
	const unsigned int doy = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d - 1;
	const unsigned int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;

	return era * 146097 + (int64_t)doe - 719468;
}

static int64_t year_from_days(int64_t z)
{
	z += 719468;

	const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
	const unsigned int doe = (unsigned int)(z - era * 146097);
	const unsigned int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	const unsigned int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	const unsigned int mp = (5 * doy + 2) / 153;

	return (int64_t)yoe + era * 400 + (mp >= 10 ? 1 : 0);
}

/* UTC Unix time of 01:00 UTC on the last Sunday of the given 31-day month. */
static int64_t last_sunday_0100(int64_t year, unsigned int month)
{
	const int64_t last_day = days_from_civil(year, month, 31);
	/* 1970-01-01 was a Thursday: (days + 4) % 7 == 0 is a Sunday. */
	const int64_t weekday = ((last_day + 4) % 7 + 7) % 7;

	return (last_day - weekday) * 86400 + 3600;
}

static int64_t floor_div(int64_t a, int64_t b)
{
	return a / b - ((a % b != 0) && ((a < 0) != (b < 0)));
}

bool ntw_tz_eu_dst_active(int64_t utc_unix_s)
{
	const int64_t year = year_from_days(floor_div(utc_unix_s, 86400));

	return utc_unix_s >= last_sunday_0100(year, 3) && utc_unix_s < last_sunday_0100(year, 10);
}

int64_t ntw_tz_fallback_local(int64_t utc_unix_s, int32_t offset_min, bool eu_dst)
{
	int64_t local = utc_unix_s + (int64_t)offset_min * 60;

	if (eu_dst && ntw_tz_eu_dst_active(utc_unix_s)) {
		local += 3600;
	}
	return local;
}
