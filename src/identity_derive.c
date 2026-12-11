/*
 * Derivation of the per-board identity, see identity_derive.h.
 */

#include "identity_derive.h"

#include <string.h>

#define PASSCODE_MAX 99999998u

static void hex(char *out, const uint8_t *in, unsigned int count)
{
	static const char digits[] = "0123456789ABCDEF";

	for (unsigned int i = 0; i < count; i++) {
		*out++ = digits[in[i] >> 4];
		*out++ = digits[in[i] & 0x0f];
	}
	*out = '\0';
}

bool ntw_identity_passcode_valid(uint32_t passcode)
{
	if (passcode < 1 || passcode > PASSCODE_MAX) {
		return false;
	}
	/* 11111111, 22222222, ... (00000000 and 99999999 are out of range) */
	if (passcode % 11111111u == 0) {
		return false;
	}
	return passcode != 12345678u && passcode != 87654321u;
}

void ntw_identity_derive(const uint8_t digest[NTW_IDENTITY_DIGEST_LENGTH], struct ntw_identity *identity)
{
	/* Every digest byte is used for one purpose only, so the values that
	 * are visible to anybody (short ID, serial number, discriminator)
	 * reveal nothing about the passcode. */
	memcpy(identity->short_id, "NTW-", 4);
	hex(&identity->short_id[4], &digest[0], 2);
	hex(identity->serial_number, &digest[2], 8);

	identity->discriminator = (uint16_t)((((uint16_t)digest[10] << 8) | digest[11]) & 0x0fff);

	uint32_t passcode = ((uint32_t)digest[12] << 24) | ((uint32_t)digest[13] << 16) |
			    ((uint32_t)digest[14] << 8) | digest[15];

	passcode = passcode % PASSCODE_MAX + 1;
	while (!ntw_identity_passcode_valid(passcode)) {
		passcode = passcode % PASSCODE_MAX + 1;
	}
	identity->passcode = passcode;

	memcpy(identity->salt, &digest[16], NTW_IDENTITY_SALT_LENGTH);
}
