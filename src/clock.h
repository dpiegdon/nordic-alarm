/*
 * Wall-clock time.
 *
 * The board has no battery-backed clock and no direct internet access; the
 * time comes from the Matter controller, which writes UTC, the time zone and
 * the daylight-saving offsets into the Time Synchronization cluster. Until
 * the controller has provided a time zone, a fixed zone from Kconfig is used.
 */

#pragma once

#include <cstdint>

namespace Ntw::Clock
{

struct LocalTime {
	bool valid;
	uint8_t hour;
	uint8_t minute;
	uint8_t second;
};

/** Current local time. Must be called with the Matter stack lock held. */
LocalTime Now();

/** Pure helper, exposed for testing: local time for a UTC Unix timestamp using the Kconfig fallback zone. */
int64_t FallbackLocalSeconds(int64_t utcUnixSeconds);

} /* namespace Ntw::Clock */
