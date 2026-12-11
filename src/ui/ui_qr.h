/* SPDX-License-Identifier: MIT */
/*
 * Internal: QR code encoding + rendering for the pairing screen.
 */
#ifndef UI_QR_H_
#define UI_QR_H_

#include <stdbool.h>

#include "fb.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Largest QR version the library will produce (41x41 modules). */
#define UI_QR_MAX_VERSION 6
/* Quiet zone required around the symbol, in modules. */
#define UI_QR_MIN_QUIET   2
/* Longest payload we even try to encode (bytes, before mode selection). */
#define UI_QR_MAX_PAYLOAD 154

struct ui_qr_info {
	int version;    /* 1..UI_QR_MAX_VERSION */
	int size;       /* modules per side */
	int scale;      /* pixels per module */
	int ecl;        /* enum qrcodegen_Ecc value actually used */
	int x, y;       /* top-left pixel of the first module */
};

/*
 * Encode payload and draw it as dark modules on a lit box x..x+box-1,
 * y..y+box-1 at the largest integer scale that keeps a quiet zone of at
 * least UI_QR_MIN_QUIET modules. ECC level M is preferred at the largest
 * scale; L is used when M would force a smaller scale (qrcodegen may
 * still boost the level when the symbol has room for it).
 * Returns false (and draws nothing) if payload is NULL, empty, too long or
 * does not fit; info (optional) receives the layout on success.
 */
bool ui_qr_draw(struct fb *fb, const char *payload, int x, int y, int box,
		struct ui_qr_info *info);

#ifdef __cplusplus
}
#endif

#endif /* UI_QR_H_ */
