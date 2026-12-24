/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYREC_MP4_H
#define ZYREC_MP4_H

/* The MP4 itself: one H.264 picture, one AAC sound, a cover, and the index
 * after them.
 *
 * FFmpeg's writer keeps a line in memory for every packet until the end: 88 MB
 * for four hours, beside a game, on a handheld with one gigabyte. Here a line
 * is a row in a file (cut.h's list), and the index is made from that at the
 * end, a table at a time, a block of rows at a time: what it takes is the same
 * for a minute and for four hours.
 *
 * Plain files, no FFmpeg. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* What the streams are; the first of what a list has */
typedef struct {
	char    magic[8];
	int32_t w, h, sar_n, sar_d;     /* the picture's */
	int32_t cover_w, cover_h;       /* no more than what they were */
	int32_t fps_n, fps_d, v_tick;   /* `v_tick`: its clock, ticks a second */
	int32_t rate, frame, padding, bits, profile;   /* the sound's */
	int32_t v_head, a_head;         /* the codecs' heads, after this one */
} mp4_is;

/* A packet: where it is in the file, and what the index says of it */
enum { MP4_PICTURE, MP4_SOUND };
typedef struct {
	int64_t  at, pts;               /* its stream's clock: v_tick, or the sound's rate */
	uint32_t size, dur;
	uint32_t stream, key;
} mp4_row;

/* Rows `n`, from byte `from` of the file `fd` on */
typedef struct {
	int     fd;
	int64_t from, n;
} mp4_rows;

/* Bytes in their order into a file */
typedef struct {
	int     fd;
	int64_t at;                     /* where the next one goes */
	int     n;
	bool    bad;
	uint8_t b[32768];
} mp4_out;

void mp4_to(mp4_out *o, int fd, int64_t at);
void mp4_put(mp4_out *o, const void *p, size_t n);
bool mp4_flush(mp4_out *o);

/* What comes before the first packet */
#define MP4_HEAD 48
void mp4_begin(mp4_out *o);

/* The largest file there is to be: FAT's largest, less one page, for a second
 * card that has it. The index is never larger than its rows. */
#define MP4_MOST   (4ll * 1024 * 1024 * 1024 - 4096)
#define MP4_AFTER(rows, cover) ((int64_t)(rows) * (int64_t)sizeof(mp4_row) + (cover) + 4096)

/* The rows one after the other from row `i`: false at their end, or where the
 * file cannot be read (`bad`) */
typedef struct {
	mp4_rows of;
	int64_t  i;
	int      n, k;
	bool     bad;
	mp4_row  b[512];
} mp4_reader;
void mp4_read(mp4_reader *r, const mp4_rows *of, int64_t i);
bool mp4_next(mp4_reader *r, mp4_row *to);

/* The index after the last packet, and the file is whole: `v` and `a` the
 * codecs' heads, `cover` a PNG or NULL. The last picture stays for as long as
 * there is sound. Not yet on the card: the caller's fsync. */
bool mp4_end(int fd, const mp4_rows *rows, const mp4_is *is, const uint8_t *v, const uint8_t *a, const uint8_t *cover, size_t n_cover);

#endif
