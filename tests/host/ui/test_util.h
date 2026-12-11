/* Shared helpers for the UI host tests. */
#ifndef TEST_UTIL_H_
#define TEST_UTIL_H_

#include <stdio.h>
#include <string.h>

#include "fb.h"

/* Write the framebuffer as a plain binary PBM (1 = black in PBM, so invert:
 * lit OLED pixels become white). */
static inline int write_pbm(const char *path, const struct fb *fb)
{
	FILE *f = fopen(path, "wb");

	if (f == NULL) {
		return -1;
	}
	fprintf(f, "P4\n%d %d\n", FB_WIDTH, FB_HEIGHT);
	for (int y = 0; y < FB_HEIGHT; y++) {
		for (int xb = 0; xb < FB_WIDTH / 8; xb++) {
			unsigned char b = 0;

			for (int i = 0; i < 8; i++) {
				if (!fb_get_pixel(fb, xb * 8 + i, y)) {
					b |= (unsigned char)(0x80u >> i);
				}
			}
			fputc(b, f);
		}
	}
	return fclose(f);
}

static inline void print_fb(const struct fb *fb)
{
	for (int y = 0; y < FB_HEIGHT; y++) {
		for (int x = 0; x < FB_WIDTH; x++) {
			putchar(fb_get_pixel(fb, x, y) ? '#' : '.');
		}
		putchar('\n');
	}
}

#endif
