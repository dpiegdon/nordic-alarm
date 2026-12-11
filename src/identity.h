/*
 * Per-board identity.
 *
 * Everything that has to differ between two boards on the same network is
 * derived from the nRF52840's factory-programmed device ID, so the same
 * firmware image can be flashed onto any number of boards:
 *   - short ID ("NTW-A1B2"): shown while pairing, used as Bluetooth name
 *   - serial number (Basic Information cluster)
 *   - Matter pairing code (discriminator + passcode) and its SPAKE2+ verifier
 */

#pragma once

#include <lib/core/CHIPError.h>
#include <platform/CommissionableDataProvider.h>

namespace Ntw::Identity
{

/** Derive the identity. Needs the crypto backend, call on the Matter thread. */
CHIP_ERROR Init();

/** "NTW-XXXX", valid after Init(). */
const char *ShortId();

/** 16 hex digits, valid after Init(). */
const char *SerialNumber();

chip::DeviceLayer::CommissionableDataProvider &CommissionableData();

} /* namespace Ntw::Identity */
