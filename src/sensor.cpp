/*
 * Si7020 temperature / humidity sensor, see sensor.h.
 */

#include "sensor.h"

#include "humidity_correct.h"

#include "hw.h"

#include <app-common/zap-generated/attributes/Accessors.h>
#include <platform/CHIPDeviceLayer.h>

#include <zephyr/device.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>

#include <algorithm>
#include <cstdlib>

LOG_MODULE_DECLARE(app, CONFIG_CHIP_APP_LOG_LEVEL);

using namespace chip;
using namespace chip::app::Clusters;

namespace
{

const device *const sDevice = DEVICE_DT_GET(DT_NODELABEL(si7020));

/* Limits of the Si7020, as declared in the data model. */
constexpr int32_t kTemperatureMinCenti = -4000;
constexpr int32_t kTemperatureMaxCenti = 12500;
constexpr int32_t kHumidityMaxCenti = 10000;

/* A new value is reported to the controller when it moved by at least this
 * much, or after kReportIntervalMs if it changed at all. Sensor noise would
 * otherwise cause a report with every measurement. */
constexpr int32_t kTemperatureDeltaCenti = 10;
constexpr int32_t kHumidityDeltaCenti = 50;
constexpr int64_t kReportIntervalMs = 5 * 60 * 1000;

/* Latest reading, packed so that it can be exchanged atomically:
 * bit 31 valid, bits 16..30 humidity, bits 0..15 temperature. */
atomic_t sLatest;

/* Only touched by Sample(). */
bool sReported;
bool sFailureLogged;
int32_t sReportedTemperature;
int32_t sReportedHumidity;
int64_t sReportedAt;

/* Runs on the Matter thread. arg: packed like sLatest. */
void ReportWork(intptr_t arg)
{
	const uint32_t packed = static_cast<uint32_t>(arg);

	if ((packed & BIT(31)) == 0) {
		TemperatureMeasurement::Attributes::MeasuredValue::SetNull(Ntw::kEndpointTemperature);
		RelativeHumidityMeasurement::Attributes::MeasuredValue::SetNull(Ntw::kEndpointHumidity);
		return;
	}

	TemperatureMeasurement::Attributes::MeasuredValue::Set(Ntw::kEndpointTemperature,
							       static_cast<int16_t>(packed & 0xffff));
	RelativeHumidityMeasurement::Attributes::MeasuredValue::Set(Ntw::kEndpointHumidity,
								    static_cast<uint16_t>((packed >> 16) & 0x7fff));
}

int32_t ToCenti(const sensor_value &value)
{
	return value.val1 * 100 + value.val2 / 10000;
}

} /* namespace */

namespace Ntw::Sensor
{

bool Init()
{
	if (!device_is_ready(sDevice)) {
		LOG_ERR("Si7020 not found");
		return false;
	}
	return true;
}

void Sample()
{
	sensor_value temperature;
	sensor_value humidity;
	const int64_t now = k_uptime_get();
	uint32_t packed = 0;

	if (device_is_ready(sDevice) && sensor_sample_fetch(sDevice) == 0 &&
	    sensor_channel_get(sDevice, SENSOR_CHAN_AMBIENT_TEMP, &temperature) == 0 &&
	    sensor_channel_get(sDevice, SENSOR_CHAN_HUMIDITY, &humidity) == 0) {
		const int32_t sensorTemperatureCenti = ToCenti(temperature);
		const int32_t temperatureCenti =
			std::clamp(sensorTemperatureCenti + CONFIG_NTW_TEMPERATURE_OFFSET_CENTI, kTemperatureMinCenti,
				   kTemperatureMaxCenti);
		/* A warm sensor reads too dry: convert the humidity to the
		 * corrected temperature before applying its own offset. */
		const int32_t humidityCenti =
			std::clamp(ntw_humidity_correct(ToCenti(humidity), sensorTemperatureCenti, temperatureCenti) +
					   CONFIG_NTW_HUMIDITY_OFFSET_CENTI,
				   0, kHumidityMaxCenti);

		packed = BIT(31) | (static_cast<uint32_t>(humidityCenti) << 16) |
			 (static_cast<uint32_t>(temperatureCenti) & 0xffff);
		sFailureLogged = false;

		const bool changed = temperatureCenti != sReportedTemperature || humidityCenti != sReportedHumidity;
		const bool moved = abs(temperatureCenti - sReportedTemperature) >= kTemperatureDeltaCenti ||
				   abs(humidityCenti - sReportedHumidity) >= kHumidityDeltaCenti;

		if (!sReported || moved || (changed && now - sReportedAt >= kReportIntervalMs)) {
			if (DeviceLayer::PlatformMgr().ScheduleWork(ReportWork, static_cast<intptr_t>(packed)) ==
			    CHIP_NO_ERROR) {
				sReported = true;
				sReportedTemperature = temperatureCenti;
				sReportedHumidity = humidityCenti;
				sReportedAt = now;
			}
		}
	} else {
		if (!sFailureLogged) {
			LOG_ERR("Reading the Si7020 failed");
			sFailureLogged = true;
		}
		if (sReported &&
		    DeviceLayer::PlatformMgr().ScheduleWork(ReportWork, static_cast<intptr_t>(0)) == CHIP_NO_ERROR) {
			sReported = false;
		}
	}

	atomic_set(&sLatest, static_cast<atomic_val_t>(packed));
}

Reading Latest()
{
	const uint32_t packed = static_cast<uint32_t>(atomic_get(&sLatest));

	return Reading{
		.valid = (packed & BIT(31)) != 0,
		.temperatureCenti = static_cast<int16_t>(packed & 0xffff),
		.humidityCenti = static_cast<uint16_t>((packed >> 16) & 0x7fff),
	};
}

} /* namespace Ntw::Sensor */
