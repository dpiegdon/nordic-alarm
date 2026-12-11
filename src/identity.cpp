/*
 * Per-board identity, see identity.h.
 */

#include "identity.h"

#include "identity_derive.h"

#include <crypto/CHIPCryptoPAL.h>
#include <lib/support/CodeUtils.h>
#include <lib/support/Span.h>
#include <setup_payload/SetupPayload.h>

#include <zephyr/drivers/hwinfo.h>
#include <zephyr/logging/log.h>

#include <cstring>

LOG_MODULE_DECLARE(app, CONFIG_CHIP_APP_LOG_LEVEL);

using namespace chip;

namespace
{

/* PBKDF2 rounds for the SPAKE2+ verifier; the specification allows
 * 1000..100000. The verifier is computed once per boot. */
constexpr uint32_t kSpake2pIterations = 1000;
constexpr size_t kSaltLength = NTW_IDENTITY_SALT_LENGTH;

class DerivedCommissionableData : public DeviceLayer::CommissionableDataProvider {
public:
	void Set(uint16_t discriminator, uint32_t passcode, const uint8_t *salt)
	{
		mDiscriminator = discriminator;
		mPasscode = passcode;
		memcpy(mSalt, salt, sizeof(mSalt));
		mVerifierValid = false;
	}

	CHIP_ERROR GetSetupDiscriminator(uint16_t &setupDiscriminator) override
	{
		setupDiscriminator = mDiscriminator;
		return CHIP_NO_ERROR;
	}

	CHIP_ERROR SetSetupDiscriminator(uint16_t) override { return CHIP_ERROR_NOT_IMPLEMENTED; }

	CHIP_ERROR GetSpake2pIterationCount(uint32_t &iterationCount) override
	{
		iterationCount = kSpake2pIterations;
		return CHIP_NO_ERROR;
	}

	CHIP_ERROR GetSpake2pSalt(MutableByteSpan &saltBuf) override
	{
		VerifyOrReturnError(saltBuf.size() >= sizeof(mSalt), CHIP_ERROR_BUFFER_TOO_SMALL);
		memcpy(saltBuf.data(), mSalt, sizeof(mSalt));
		saltBuf.reduce_size(sizeof(mSalt));
		return CHIP_NO_ERROR;
	}

	CHIP_ERROR GetSpake2pVerifier(MutableByteSpan &verifierBuf, size_t &outVerifierLen) override
	{
		outVerifierLen = sizeof(mVerifier);
		VerifyOrReturnError(verifierBuf.size() >= sizeof(mVerifier), CHIP_ERROR_BUFFER_TOO_SMALL);

		if (!mVerifierValid) {
			Crypto::Spake2pVerifier verifier;
			ReturnErrorOnFailure(
				verifier.Generate(kSpake2pIterations, ByteSpan(mSalt, sizeof(mSalt)), mPasscode));
			MutableByteSpan serialized(mVerifier, sizeof(mVerifier));
			ReturnErrorOnFailure(verifier.Serialize(serialized));
			VerifyOrReturnError(serialized.size() == sizeof(mVerifier), CHIP_ERROR_INTERNAL);
			mVerifierValid = true;
		}

		memcpy(verifierBuf.data(), mVerifier, sizeof(mVerifier));
		verifierBuf.reduce_size(sizeof(mVerifier));
		return CHIP_NO_ERROR;
	}

	CHIP_ERROR GetSetupPasscode(uint32_t &setupPasscode) override
	{
		setupPasscode = mPasscode;
		return CHIP_NO_ERROR;
	}

	CHIP_ERROR SetSetupPasscode(uint32_t) override { return CHIP_ERROR_NOT_IMPLEMENTED; }

private:
	uint16_t mDiscriminator = 0;
	uint32_t mPasscode = 0;
	uint8_t mSalt[kSaltLength] = {};
	uint8_t mVerifier[Crypto::kSpake2p_VerifierSerialized_Length] = {};
	bool mVerifierValid = false;
};

DerivedCommissionableData sCommissionableData;
ntw_identity sIdentity = { .short_id = "NTW-????" };

} /* namespace */

namespace Ntw::Identity
{

CHIP_ERROR Init()
{
	uint8_t input[sizeof(NTW_IDENTITY_DOMAIN) + 8];
	uint8_t digest[Crypto::kSHA256_Hash_Length];

	static_assert(sizeof(digest) == NTW_IDENTITY_DIGEST_LENGTH);

	memcpy(input, NTW_IDENTITY_DOMAIN, sizeof(NTW_IDENTITY_DOMAIN));
	VerifyOrReturnError(hwinfo_get_device_id(input + sizeof(NTW_IDENTITY_DOMAIN), 8) == 8, CHIP_ERROR_INTERNAL);
	ReturnErrorOnFailure(Crypto::Hash_SHA256(input, sizeof(input), digest));

	ntw_identity_derive(digest, &sIdentity);
	VerifyOrReturnError(PayloadContents::IsValidSetupPIN(sIdentity.passcode), CHIP_ERROR_INTERNAL);

	sCommissionableData.Set(sIdentity.discriminator, sIdentity.passcode, sIdentity.salt);

	LOG_INF("Device %s, serial number %s", sIdentity.short_id, sIdentity.serial_number);
	return CHIP_NO_ERROR;
}

const char *ShortId()
{
	return sIdentity.short_id;
}

const char *SerialNumber()
{
	return sIdentity.serial_number;
}

DeviceLayer::CommissionableDataProvider &CommissionableData()
{
	return sCommissionableData;
}

} /* namespace Ntw::Identity */
