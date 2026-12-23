/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYREC_H264_H
#define ZYREC_H264_H

/* A recording's picture in H.264: libx264, linked into zyrec itself.
 *
 * H.264 because a recording is made to be sent to somebody: a browser, a
 * phone and a chat all play it. MPEG-4 Part 2, which FFmpeg encodes by itself,
 * has sound and no picture in Chrome (2026-12-23).
 *
 * Not through FFmpeg: that takes an FFmpeg built with its GPL parts, for
 * every program of the system, and it takes no quantizer a frame from its
 * caller, which is how zyrec holds a recording's size.
 *
 * A frame in is a packet out: one thread, no frame looked ahead at, none
 * after one it needs. So a slow frame is the only thing that is ever late, and
 * a recording cut short has lost nothing. */
#include <stdbool.h>
#include <stdint.h>

typedef struct h264 h264;

typedef struct {
	int     w, h;             /* even */
	int     sar_n, sar_d;     /* a pixel's shape */
	double  fps;
	int     key_s;            /* a key picture at least this often, seconds */
	int     qp_min, qp_max;   /* the quantizers h264_put is given */
} h264_ask;

/* NULL, and why in `err`, where it does not open */
h264 *h264_open(const h264_ask *a, const char **err);

/* The stream's head as an MP4 holds it (an avcC), the handle's own */
const uint8_t *h264_head(const h264 *h, int *n);

/* One picture (8-bit 4:2:0), shown from `pts`, later than the last one's and in
 * any clock of the caller's; its packet is good until the
 * next call. False where it could not be encoded. */
bool h264_put(h264 *h, uint8_t *const plane[3], const int stride[3], int64_t pts, int qp,
              const uint8_t **out, int *n, bool *key);

void h264_close(h264 *h);

#endif
