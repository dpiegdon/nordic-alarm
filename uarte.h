#pragma once

#include "nrfx_uarte.h"
#include <cerrno>
#include <cstddef>

class Uarte {
public:
	Uarte(uint32_t tx, uint32_t rx, uint32_t cts, uint32_t rts);

	int Write(char const * data, int const len)
	{
		if(NRFX_SUCCESS != nrfx_uarte_tx(&mUarteInstance, (unsigned char*)data, len))
			return -EINVAL;
		return len;
	}

	int Read(char * data, int const len)
	{
		if(NRFX_SUCCESS != nrfx_uarte_rx(&mUarteInstance, (unsigned char*)data, len))
			return -EINVAL;
		return len;
	}
private:
	nrfx_uarte_t mUarteInstance;
	nrfx_uarte_config_t mUarteConfig;
};

