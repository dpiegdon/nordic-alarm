/*
 * Derivation of the per-board identity from a 32-byte digest of the chip's
 * device ID. Portable C, so that the host tool tools/pairing_code.py can be
 * tested against exactly this code (tests/host/identity).
 *
 * The digest is SHA-256("matter-ntw identity v1\0" || device ID), where the
 * device ID is FICR DEVICEID[1] and DEVICEID[0], each big endian (which is
 * what Zephyr's hwinfo_get_device_id() returns on an nRF52).
 */

#ifndef NTW_IDENTITY_DERIVE_H_
#define NTW_IDENTITY_DERIVE_H_

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NTW_IDENTITY_DOMAIN "matter-ntw identity v1"
#define NTW_IDENTITY_DIGEST_LENGTH 32
#define NTW_IDENTITY_SALT_LENGTH 16

struct ntw_identity {
	char short_id[9];        /* "NTW-XXXX" */
	char serial_number[17];  /* 16 hex digits */
	uint16_t discriminator;  /* 12 bit */
	uint32_t passcode;       /* valid Matter setup passcode */
	uint8_t salt[NTW_IDENTITY_SALT_LENGTH]; /* SPAKE2+ salt */
};

/** Matter rules for setup passcodes: 1..99999998 minus trivial patterns. */
bool ntw_identity_passcode_valid(uint32_t passcode);

void ntw_identity_derive(const uint8_t digest[NTW_IDENTITY_DIGEST_LENGTH], struct ntw_identity *identity);

#ifdef __cplusplus
}
#endif

#endif /* NTW_IDENTITY_DERIVE_H_ */
