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
atomic_t sDisplaySleep;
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

/* Matter thread. A tap sequence is reported like a key that was pressed
 * 'count' times, all at once when the sequence is complete. */
void TapWork(intptr_t arg)
{
	const uint8_t count = static_cast<uint8_t>(arg);
	SwitchServer &server = SwitchServer::Instance();

	for (uint8_t i = 1; i <= count; i++) {
		server.OnInitialPress(Ntw::kEndpointTap, kTapPosition);
		if (i > 1) {
			server.OnMultiPressOngoing(Ntw::kEndpointTap, kTapPosition, i);
		}
		server.OnShortRelease(Ntw::kEndpointTap, kTapPosition);
	}
	server.OnMultiPressComplete(Ntw::kEndpointTap, kTapPosition, count);
}

/* Motion thread. */
void OnMotion()
{
	Touch(sMotionAt);
	Touch(sActivityAt);
}

/* Motion thread. */
void OnTaps(uint8_t count)
{
	Touch(sActivityAt);
	if (DeviceLayer::PlatformMgr().ScheduleWork(TapWork, count) != CHIP_NO_ERROR) {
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
	(void)Ntw::Motion::Init({ .motion = OnMotion, .taps = OnTaps });
}

void PostServerInit()
{
	if (!Ntw::Motion::IsAvailable()) {
		/* Nothing to report from: do not offer the endpoints at all. */
		emberAfEndpointEnableDisable(Ntw::kEndpointMotion, false);
		emberAfEndpointEnableDisable(Ntw::kEndpointTap, false);
		emberAfEndpointEnableDisable(Ntw::kEndpointDisplaySleep, false);
		return;
	}

	if (sOccupancy.Init() != CHIP_NO_ERROR) {
		LOG_ERR("Cannot initialise the occupancy cluster");
	}

	bool enabled = false;

	if (OnOff::Attributes::OnOff::Get(Ntw::kEndpointDisplaySleep, &enabled) ==
	    Protocols::InteractionModel::Status::Success) {
		SetDisplaySleep(enabled);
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

void SetDisplaySleep(bool enabled)
{
	if (enabled) {
		/* Count the idle time from now, not from the last activity. */
		Touch(sActivityAt);
	}
	atomic_set(&sDisplaySleep, enabled ? 1 : 0);
}

bool DisplayShouldSleep()
{
#ifdef CONFIG_NTW_DISPLAY
	return Ntw::Motion::IsAvailable() && atomic_get(&sDisplaySleep) != 0 &&
	       Since(sActivityAt) >= CONFIG_NTW_DISPLAY_SLEEP_S * 1000;
#else
	return false;
#endif
}

} /* namespace Ntw::Presence */
