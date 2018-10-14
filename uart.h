#pragma once

#include <stdint.h>
#include "nrfx_uarte.h"

#ifdef __cplusplus
extern "C" {
#endif

extern nrfx_uarte_t uart0; // syscalls.h needs this
void uart_init(uint32_t tx, uint32_t rx, uint32_t cts, uint32_t rts);

#ifdef __cplusplus
}
#endif

