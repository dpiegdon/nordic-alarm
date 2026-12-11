/* SPDX-License-Identifier: MIT */
/*
 * Internal: procedurally drawn large seven-segment digits (no font data).
 */
#ifndef UI_SEG7_H_
#define UI_SEG7_H_

#include "fb.h"

#ifdef __cplusplus
extern "C" {
#endif

struct seg7_style {
	int w;          /* cell width in pixels */
	int h;          /* cell height in pixels, odd values look best */
	int t;          /* stroke thickness, odd */
};

/* Draw '0'..'9' or '-' (other characters: nothing) into the cell at (x, y). */
void seg7_draw(struct fb *fb, int x, int y, const struct seg7_style *st, char c);

#ifdef __cplusplus
}
#endif

#endif /* UI_SEG7_H_ */
