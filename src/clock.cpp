/*
 * Wall-clock time, see clock.h.
 */

#include "clock.h"

#include "tz_fallback.h"

#include <app/clusters/time-synchronization-server/time-synchronization-cluster.h>
#include <lib/support/TimeUtils.h>
#include <system/SystemClock.h>

using namespace chip;
using namespace chip::app::Clusters;

namespace Ntw::Clock
{

int64_t FallbackLocalSeconds(int64_t utcUnixSeconds)
{
	return ntw_tz_fallback_local(utcUnixSeconds, CONFIG_NTW_TZ_FALLBACK_OFFSET_MIN,
				     IS_ENABLED(CONFIG_NTW_TZ_FALLBACK_EU_DST));
}

LocalTime Now()
{
	System::Clock::Microseconds64 utc;

	if (System::SystemClock().GetClock_RealTime(utc) != CHIP_NO_ERROR) {
		return LocalTime{};
	}

	int64_t localSeconds;
	app::DataModel::Nullable<uint64_t> matterLocal;

	/* Local time as the controller configured it (time zone + DST)... */
	if (TimeSynchronization::TimeSynchronizationServer::Instance().GetLocalTime(kRootEndpointId, matterLocal) ==
		    CHIP_NO_ERROR &&
	    !matterLocal.IsNull()) {
		/* Microseconds since 2000-01-01; only the time of day is needed. */
		localSeconds = static_cast<int64_t>(matterLocal.Value() / kMicrosecondsPerSecond);
	} else {
		/* ...or, if it did not, the built-in zone. */
		localSeconds = FallbackLocalSeconds(static_cast<int64_t>(utc.count() / kMicrosecondsPerSecond));
	}

	const int64_t secondOfDay = ((localSeconds % 86400) + 86400) % 86400;

	return LocalTime{
		.valid = true,
		.hour = static_cast<uint8_t>(secondOfDay / 3600),
		.minute = static_cast<uint8_t>((secondOfDay / 60) % 60),
		.second = static_cast<uint8_t>(secondOfDay % 60),
	};
}

} /* namespace Ntw::Clock */
