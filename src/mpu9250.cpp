/*
 * Minimal MPU-9250 driver, see mpu9250.h.
 */

#include "mpu9250.h"

#include <zephyr/devicetree.h>
#include <zephyr/drivers/spi.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/byteorder.h>

LOG_MODULE_DECLARE(app, CONFIG_CHIP_APP_LOG_LEVEL);

namespace
{

/* The chip samples MOSI on the rising edge with the clock idling high. */
const spi_dt_spec sBus =
	SPI_DT_SPEC_GET(DT_NODELABEL(mpu), SPI_WORD_SET(8) | SPI_TRANSFER_MSB | SPI_MODE_CPOL | SPI_MODE_CPHA);

constexpr uint8_t kRead = 0x80;

/* For diagnostics with a debugger. */
[[gnu::used]] volatile uint8_t sChipId;
[[gnu::used]] volatile int sProbeError;

constexpr uint8_t kRegSampleRateDivider = 0x19;
constexpr uint8_t kRegAccelConfig = 0x1c;
constexpr uint8_t kRegAccelConfig2 = 0x1d;
constexpr uint8_t kRegAccelOut = 0x3b;
constexpr uint8_t kRegUserControl = 0x6a;
constexpr uint8_t kRegPowerManagement1 = 0x6b;
constexpr uint8_t kRegPowerManagement2 = 0x6c;
constexpr uint8_t kRegWhoAmI = 0x75;

constexpr uint8_t kUserControlI2cDisable = 0x10;
constexpr uint8_t kPower1Reset = 0x80;
constexpr uint8_t kPower1ClockAuto = 0x01;
constexpr uint8_t kPower2GyroOff = 0x07;
constexpr uint8_t kAccelRange4g = 0x08;       /* 8192 LSB per g */
constexpr uint8_t kAccelLowPass92Hz = 0x02;   /* 1 kHz internal rate */
constexpr uint8_t kSampleRate200Hz = 4;       /* 1 kHz / (1 + 4) */

int Transfer(uint8_t reg, const uint8_t *out, uint8_t *in, size_t length)
{
	uint8_t tx[1 + 6] = { reg };
	uint8_t rx[1 + 6];

	if (length > 6) {
		return -EINVAL;
	}
	if (out != nullptr) {
		memcpy(&tx[1], out, length);
	} else {
		memset(&tx[1], 0, length);
	}

	const spi_buf txBuf = { .buf = tx, .len = 1 + length };
	const spi_buf rxBuf = { .buf = rx, .len = 1 + length };
	const spi_buf_set txSet = { .buffers = &txBuf, .count = 1 };
	const spi_buf_set rxSet = { .buffers = &rxBuf, .count = 1 };

	const int err = spi_transceive_dt(&sBus, &txSet, &rxSet);

	if (err == 0 && in != nullptr) {
		memcpy(in, &rx[1], length);
	}
	return err;
}

int Write(uint8_t reg, uint8_t value)
{
	return Transfer(reg, &value, nullptr, 1);
}

int ReadRegisters(uint8_t reg, uint8_t *values, size_t length)
{
	return Transfer(reg | kRead, nullptr, values, length);
}

} /* namespace */

namespace Ntw::Mpu9250
{

bool Init()
{
	if (!spi_is_ready_dt(&sBus)) {
		LOG_ERR("SPI bus of the motion sensor is not ready");
		return false;
	}

	if (Write(kRegPowerManagement1, kPower1Reset) != 0) {
		return false;
	}
	k_msleep(100);
	(void)Write(kRegUserControl, kUserControlI2cDisable);

	uint8_t id = 0;
	int err;

	/* 0x71: MPU-9250, 0x73: MPU-9255, 0x70: MPU-6500 (same accelerometer) */
	err = ReadRegisters(kRegWhoAmI, &id, 1);
	sChipId = id;
	sProbeError = err;
	if (err != 0 || (id != 0x71 && id != 0x73 && id != 0x70)) {
		LOG_INF("No motion sensor (ID 0x%02x)", id);
		return false;
	}

	if (Write(kRegPowerManagement1, kPower1ClockAuto) != 0 ||
	    Write(kRegPowerManagement2, kPower2GyroOff) != 0 ||
	    Write(kRegAccelConfig, kAccelRange4g) != 0 ||
	    Write(kRegAccelConfig2, kAccelLowPass92Hz) != 0 ||
	    Write(kRegSampleRateDivider, kSampleRate200Hz) != 0) {
		LOG_ERR("Cannot configure the motion sensor");
		return false;
	}

	LOG_INF("Motion sensor found (ID 0x%02x)", id);
	return true;
}

bool Read(int16_t mg[3])
{
	uint8_t raw[6];

	if (ReadRegisters(kRegAccelOut, raw, sizeof(raw)) != 0) {
		return false;
	}

	for (int i = 0; i < 3; i++) {
		const int16_t value = static_cast<int16_t>(sys_get_be16(&raw[2 * i]));

		/* 8192 LSB per g */
		mg[i] = static_cast<int16_t>(value * 1000 / 8192);
	}
	return true;
}

} /* namespace Ntw::Mpu9250 */
