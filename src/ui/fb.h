/* SPDX-License-Identifier: MIT */
/*
 * Monochrome 128x64 framebuffer in SSD1306 page layout.
 *
 * Pixel (x, y) lives in data[(y / 8) * FB_WIDTH + x], bit (y & 7);
 * a set bit is a lit pixel. This is the SSD1306 GDDRAM layout, so the
 * buffer can be handed to Zephyr's display_write() as is (128x64,
 * pitch 128, buf_size 1024; vertically tiled mono). Note: which Zephyr
 * pixel format (MONO01/MONO10) maps 1 to "lit" depends on the driver's
 * inversion setting - check on hardware.
 *
 * All drawing functions clip: any coordinates (including negative and
 * huge values) are safe and never write outside of the buffer.
 */
#ifndef UI_FB_H_
#define UI_FB_H_

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FB_WIDTH  128
#define FB_HEIGHT 64

struct fb {
	uint8_t data[FB_WIDTH * FB_HEIGHT / 8];
};

/* Set every pixel to dark. */
void fb_clear(struct fb *fb);

void fb_set_pixel(struct fb *fb, int x, int y, bool on);
bool fb_get_pixel(const struct fb *fb, int x, int y);

/* Filled rectangle with top-left corner (x, y); w/h <= 0 draws nothing. */
void fb_fill_rect(struct fb *fb, int x, int y, int w, int h, bool on);
/* One pixel wide rectangle outline. */
void fb_rect(struct fb *fb, int x, int y, int w, int h, bool on);
void fb_hline(struct fb *fb, int x, int y, int w, bool on);
void fb_vline(struct fb *fb, int x, int y, int h, bool on);

/*
 * Blit a 1 bpp bitmap stored row-major, MSB first, each row padded to a
 * whole byte (stride = (w + 7) / 8). Only set bits are drawn (as lit
 * pixels when on is true, as dark pixels when on is false).
 */
void fb_blit_rows(struct fb *fb, int x, int y, const uint8_t *bits, int w, int h, bool on);

/* Number of lit pixels (handy for tests). */
unsigned int fb_count_lit(const struct fb *fb);

#ifdef __cplusplus
}
#endif

#endif /* UI_FB_H_ */
