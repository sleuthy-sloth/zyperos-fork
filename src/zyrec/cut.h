/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYREC_CUT_H
#define ZYREC_CUT_H

/* The list beside a recording, and one cut short made whole from it.
 *
 * An MP4's index is written last, and without it nothing plays the file. The
 * pictures and the sound are all there by then, one after the other as they
 * came. So a list grows beside the file (RECP_LIST, src/recproto.h): what
 * the index says of each packet, and where it is. The index is made from it
 * at the end (mp4.h), and by `zyrec --finish` where the end never came, by an
 * empty battery or a crash: after the last packet that is whole, and the file
 * is as any other, with its length, its seeking and its cover.
 *
 * Not a fragmented MP4: that has its cover and its length nowhere, and a
 * player seeks in it only by reading all of it.
 *
 * ON THE CARD, about once a second and off the encoder's thread: the file's
 * bytes first, then the rows that name them, so no row names what is not
 * there. What a cut takes is the last seconds. */
#include "mp4.h"

#include <libavcodec/avcodec.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

/* The list of the file `part`, open as `file`: `is` with what only the caller
 * has filled in (all but magic), and the heads. NULL where there can be none,
 * and then there is no recording either. */
typedef struct cut cut;
cut *cut_open(const char *part, int file, const mp4_is *is, const uint8_t *v_head, const uint8_t *a_head);
/* A packet, now in the file or on its way there */
void cut_row(cut *c, const mp4_row *r);
/* What the rows so far name is in the kernel's hands: to the card with it.
 * False once the card has failed to take any. */
bool cut_give(cut *c);
/* How many there are */
int64_t cut_rows(const cut *c);
/* The last ones too, waited for: all of them, to be read */
bool cut_all(cut *c, mp4_rows *to);
/* No more, and the list gone where `gone` */
void cut_close(cut *c, bool gone);

/* The list of the file `part` off the card */
void cut_none(const char *part);

/* The frame of `w` by `h` as a PNG, packet `to` */
bool cut_png(const uint32_t *px, int w, int h, AVPacket *to);

/* The recording `part`, that nobody writes any more, made whole in its place.
 * 0 for whole, 1 where there is too little of it, 2 where it is there and it
 * was not to be done now, a card that did not take its index, 3 where somebody has it. How
 * long it is, in thousandths of a second, and its pictures, where asked. */
int cut_finish(const char *part, long *ms, long *frames);

#endif
