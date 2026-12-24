/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYCAP_TAP_H
#define ZYCAP_TAP_H

/* The kernel's side of tap.c: its header and alsa-lib's do not go together */
#include <stdint.h>

/* The codec's ring of an open playback device, for reading alone; NULL for none */
const void *tapraw_ring(int fd, unsigned long bytes);
/* Where it plays, in frames since it began; -1 where it does not */
int64_t     tapraw_at(int fd);

#endif
