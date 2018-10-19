#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void motionsensor_init(uint32_t sck, uint32_t mosi, uint32_t miso, uint32_t ss);

void motionsensor_read_valus(void);

#ifdef __cplusplus
}
#endif

