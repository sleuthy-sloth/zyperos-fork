/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYREC_PICTURE_H
#define ZYREC_PICTURE_H

/* A game's frame made into the picture the video encoder takes: 8-bit YUV
 * 4:2:0, BT.601 at studio range (what src/mp4d/vid.c reads such a file as).
 * Plain C the compiler makes vectors of, a pair of rows at a time: swscale's
 * way from RGB565 is several times slower on a Cortex-A35, whose time here is
 * the encoder's.
 *
 * A frame of another size than the file's (a game that turns to its high
 * resolution for a menu) is stretched to it by the nearest pixel, both ways:
 * the screen shows both at one size, the core's shape (Diatom locks the
 * picture's rectangle), so the file does too. An odd side has its last pixel
 * twice, for the chroma's halves. */
#include <stdbool.h>
#include <stdint.h>

/* The file's side for a frame's: even */
static inline int pic_even(int n) { return (n + 1) & ~1; }

typedef struct {
	int      w, h;            /* the file's, even */
	uint8_t *rgb;             /* two rows of r, g and b, w each */
	int      sw, sh;          /* the frame's size the map below is for */
	int     *map;             /* the frame's column for each of the file's */
	bool     plain;           /* the map is every column in its place */
} pic;

bool pic_open(pic *p, int w, int h);
void pic_close(pic *p);

/* `px`: sh rows of sw pixels, `bpp` 2 (RGB565) or 4 (XRGB8888), packed */
void pic_make(pic *p, const void *px, int sw, int sh, int bpp,
              uint8_t *y, int ys, uint8_t *u, int us, uint8_t *v, int vs);

/* The same for a picture that is YUV 4:2:0 already, of the same range, its
 * rows packed: `semi` with U and V by turns behind the luma (NV12), else each
 * on its own (I420). sw and sh even. */
void pic_yuv(pic *p, const uint8_t *px, int sw, int sh, bool semi,
             uint8_t *y, int ys, uint8_t *u, int us, uint8_t *v, int vs);

#endif
