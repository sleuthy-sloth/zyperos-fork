/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYREC_CAPTURE_H
#define ZYREC_CAPTURE_H

/* The whole system's picture and sound (src/capshare.h), for a recording of
 * it: zyrec's other way in, beside Diatom's of one game (src/recproto.h). */
#include "../capshare.h"

#include <poll.h>

typedef struct capture capture;

/* NULL, and why, where there is no capture to join; one that is only starting
 * is waited for. */
capture *capture_open(const char *sock, int fps, bool half, const char **err);
void     capture_close(capture *c);

/* Waits for something new, or for one of the `n` of `also` (CAPTURE_FDS at the
 * most) to have something to read. What there is: */
#define CAPTURE_FDS 8
enum { CAPTURE_PICTURE = 1, CAPTURE_SOUND = 2, CAPTURE_ALSO = 4, CAPTURE_OVER = 8 };
int capture_wait(capture *c, const struct pollfd *also, int n);

/* The newest picture, this handle's until the next one; NULL for none newer.
 * Places in the sound are the capture's own (cap_slot.at). */
const uint8_t *capture_picture(capture *c, cap_slot *is);

/* The next piece of sound: how many frames, 0 for none, and where they start.
 * `from` first says where to begin. */
void capture_from(capture *c, int64_t at);
int  capture_sound(capture *c, const int16_t **pcm, int64_t *at);

/* How long the GPU is waited for, microseconds, 0 not known (cap_head.waited);
 * and another size and rate from now on */
uint32_t capture_waited(const capture *c);
void     capture_want(capture *c, int fps, bool half);

/* The place that is heard now */
int64_t capture_now(const capture *c);
int     capture_rate(const capture *c);

#endif
