/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYCAP_SHARE_H
#define ZYCAP_SHARE_H

/* The memory the readers map (src/capshare.h), its writer's side: one thread
 * writes the pictures, one the sound and the clock. */
#include "../capshare.h"

typedef struct {
	uint8_t *base;
	int      fd, ro;          /* the memory, and the same open for reading alone, which a reader is sent */
} share;

bool share_open(share *s, uint32_t rate);
void share_close(share *s);

/* A picture's room, `is` saying what it will be (w, h, fmt, flags, aspect); its pixels are written there,
 * then share_commit gives it its place in the sound. NULL for a size or a format that has none. */
uint8_t *share_begin(share *s, const cap_slot *is);
void     share_commit(share *s, int64_t at);

/* The newest picture, NULL for none yet */
const uint8_t *share_newest(const share *s, cap_slot *is);

/* `n` frames of sound that start at `at`; silence for NULL. A hole before them is silence, and what is
 * there already stays. */
void share_sound(share *s, int64_t at, const int16_t *pcm, int64_t n);
void share_tick(share *s, int64_t at, int64_t ns);
/* The GPU's wait, for a reader to choose its size by */
void share_waited(share *s, double ms);

#endif
