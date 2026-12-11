/*
 * Built-in time zone used until the Matter controller provides one:
 * a fixed UTC offset, optionally with EU daylight saving time (one hour,
 * from the last Sunday of March 01:00 UTC to the last Sunday of October
 * 01:00 UTC). Portable C so it can be unit-tested on the host.
 */

#ifndef NTW_TZ_FALLBACK_H_
#define NTW_TZ_FALLBACK_H_

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** true if EU summer time is in effect at the given UTC Unix time. */
bool ntw_tz_eu_dst_active(int64_t utc_unix_s);

/** Local time, as seconds since 1970-01-01 00:00 local. */
int64_t ntw_tz_fallback_local(int64_t utc_unix_s, int32_t offset_min, bool eu_dst);

#ifdef __cplusplus
}
#endif

#endif /* NTW_TZ_FALLBACK_H_ */
