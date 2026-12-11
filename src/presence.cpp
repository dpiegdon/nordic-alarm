/*
 * Motion sensor uses, see presence.h.
 */

#include "presence.h"

#include "hw.h"
#include "motion.h"

#include <app-common/zap-generated/attributes/Accessors.h>
#include <app/clusters/occupancy-sensor-server/occupancy-hal.h>
#include <app/clusters/occupancy-sensor-server/occupancy-sensor-server.h>
#include <app/clusters/switch-server/switch-server.h>
#include <app/util/endpoint-config-api.h>
#include <platform/CHIPDeviceLayer.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/spinlock.h>
#include <zephyr/sys/atomic.h>

LOG_MODULE_DECLARE(app, CONFIG_CHIP_APP_LOG_LEVEL);

using namespace chip;
using namespace chip::app::Clusters;

namespace
{

constexpr int64_t kHoldMs = CONFIG_NTW_MOTION_HOLD_S * 1000;
constexpr uint8_t kTapPosition = 1;

/* Uptime in ms of the latest motion and of the latest activity of any kind
 * (motion, tap, button). 64 bit and shared between threads, hence the lock. */
constexpr int64_t kNever = INT64_MIN / 2;

k_spinlock sLock;
int64_t sMotionAt = kNever;
int64_t sActivityAt = kNever;
atomic_t sDisplayAlwaysOn;
bool sOccupied;

OccupancySensing::Instance sOccupancy{ BitMask<OccupancySensing::Feature>(OccupancySensing::Feature::kOther) };

int64_t Since(const int64_t &at)
{
	const k_spinlock_key_t key = k_spin_lock(&sLock);
	const int64_t value = at;

	k_spin_unlock(&sLock, key);
	return k_uptime_get() - value;
}

void Touch(int64_t &at)
{
	const int64_t now = k_uptime_get();
	const k_spinlock_key_t key = k_spin_lock(&sLock);

	at = now;
	k_spin_unlock(&sLock, key);
}

/* Matter thread. */
void OccupancyWork(intptr_t occupied)
{
	BitMask<OccupancySensing::OccupancyBitmap> value;

	if (occupied != 0) {
		value.Set(OccupancySensing::OccupancyBitmap::kOccupied);
	}
	OccupancySensing::Attributes::Occupancy::Set(Ntw::kEndpointMotion, value);
}

/* Matter thread. A tap is a key that was pressed; there is no release. */
void TapWork(intptr_t)
{
	SwitchServer::Instance().OnInitialPress(Ntw::kEndpointTap, kTapPosition);
}

/* Motion thread. */
void OnMotion()
{
	/* Motion alone does not wake the display: a tap or a key does. */
	Touch(sMotionAt);
}

/* Motion thread. */
void OnTap()
{
	/* A tap is motion as well, whatever the motion detector made of it. */
	Touch(sMotionAt);
	Touch(sActivityAt);
	if (DeviceLayer::PlatformMgr().ScheduleWork(TapWork, 0) != CHIP_NO_ERROR) {
		LOG_ERR("Dropped tap event");
	}
}

} /* namespace */

/* Required by the SDK's occupancy cluster: the kind of sensor. There is no
 * value for "accelerometer"; the feature map says "other". */
HalOccupancySensorType halOccupancyGetSensorType(EndpointId)
{
	return HAL_OCCUPANCY_SENSOR_TYPE_PHYSICAL;
}

namespace Ntw::Presence
{

void Init()
{
	Touch(sActivityAt);
	(void)Ntw::Motion::Init({ .motion = OnMotion, .tap = OnTap });
}

void PostServerInit()
{
	if (!Ntw::Motion::IsAvailable()) {
		/* Nothing to report from: do not offer the endpoints at all. */
		emberAfEndpointEnableDisable(Ntw::kEndpointMotion, false);
		emberAfEndpointEnableDisable(Ntw::kEndpointTap, false);
		emberAfEndpointEnableDisable(Ntw::kEndpointDisplayOn, false);
		return;
	}

	if (sOccupancy.Init() != CHIP_NO_ERROR) {
		LOG_ERR("Cannot initialise the occupancy cluster");
	}

	bool enabled = false;

	if (OnOff::Attributes::OnOff::Get(Ntw::kEndpointDisplayOn, &enabled) ==
	    Protocols::InteractionModel::Status::Success) {
		SetDisplayAlwaysOn(enabled);
	}
}

void Tick()
{
	if (!Ntw::Motion::IsAvailable()) {
		return;
	}

	const bool occupied = Since(sMotionAt) < kHoldMs;

	if (occupied != sOccupied &&
	    DeviceLayer::PlatformMgr().ScheduleWork(OccupancyWork, occupied ? 1 : 0) == CHIP_NO_ERROR) {
		sOccupied = occupied;
	}
}

void NoteButtonActivity()
{
	Touch(sActivityAt);
	Ntw::Motion::NoteButtonActivity();
}

void SetDisplayAlwaysOn(bool enabled)
{
	if (!enabled) {
		/* Count the idle time from now, not from the last activity. */
		Touch(sActivityAt);
	}
	atomic_set(&sDisplayAlwaysOn, enabled ? 1 : 0);
}

bool DisplayShouldSleep()
{
#ifdef CONFIG_NTW_DISPLAY
	return Ntw::Motion::IsAvailable() && atomic_get(&sDisplayAlwaysOn) == 0 &&
	       Since(sActivityAt) >= CONFIG_NTW_DISPLAY_SLEEP_S * 1000;
#else
	return false;
#endif
}

} /* namespace Ntw::Presence */
