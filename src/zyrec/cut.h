/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYREC_CUT_H
#define ZYREC_CUT_H

/* A recording cut short, by an empty battery or a crash, made whole after.
 *
 * An MP4's index is written last, and without it nothing plays the file. The
 * pictures and the sound are all there by then, one after the other as they
 * came. So a list grows beside the file (RECP_LIST, src/recproto.h): what
 * the index says of each packet, and where it is. From it `zyrec --finish`
 * writes the index after the last packet that is whole, and the file is as
 * any other: its length, its seeking and its cover too.
 *
 * Not a fragmented MP4: that has its cover and its length nowhere, and a
 * player seeks in it only by reading all of it.
 *
 * ON THE CARD, about once a second and off the encoder's thread: the file's
 * bytes first, then the rows that name them, so no row names what is not
 * there. What a cut takes is the last seconds. */
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

typedef struct {
	char    magic[8];
	int32_t w, h, sar_n, sar_d;     /* the picture's */
	int32_t cover_w, cover_h;       /* 0 for no cover */
	int32_t fps_n, fps_d, v_tick;   /* `v_tick`: its clock, ticks a second */
	int32_t rate, frame, padding, bits, profile;   /* the sound's */
	int32_t v_head, a_head;         /* the codecs' heads, after this one */
} cut_head;

/* The streams of the file, in this order: `c` with what only the caller has
 * filled in (all but magic), and the heads. False with no memory. */
bool cut_streams(AVFormatContext *f, const cut_head *c, const uint8_t *v_head, const uint8_t *a_head);

/* The list of the file `part`, open as `file`; NULL where there can be none,
 * and the recording goes on without */
typedef struct cut cut;
cut *cut_open(const char *part, int file, const cut_head *c, const uint8_t *v_head, const uint8_t *a_head);
/* A packet of `size` bytes, now in the file at `at`, its times its stream's */
void cut_row(cut *c, int stream, int64_t at, const AVPacket *p, int size);
/* What the rows so far name is in the kernel's hands: to the card with it */
void cut_give(cut *c);
/* No more, and the list gone where `gone` */
void cut_close(cut *c, bool gone);

/* The frame of `w` by `h` as a PNG, packet `to` */
bool cut_png(const uint32_t *px, int w, int h, AVPacket *to);

/* The recording `part`, that nobody writes any more, made whole in its place.
 * 0 for whole, 1 where there is too little of it, 2 where it is there and it
 * was not to be done now, a card that did not take its index, 3 where somebody
 * has it. How long it is, in thousandths of a second, and its pictures, where
 * asked. */
int cut_finish(const char *part, long *ms, long *frames);
/* The list of the file `part` off the card */
void cut_none(const char *part);

#endif
