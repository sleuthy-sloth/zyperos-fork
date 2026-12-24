/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYCAP_PANEL_H
#define ZYCAP_PANEL_H

/* The framebuffer a DRM handheld's panel shows, whoever drew it, as a DMA
 * buffer. Nobody's guest: it asks the kernel and sets nothing, and gives up at
 * once the master its open may have been handed (a port or the launcher could
 * not take it then). */
#include <stdbool.h>
#include <stdint.h>

#define PANEL_KEEP 8

typedef struct {
	unsigned made;            /* a number no other buffer had, 0 for none here */
	int      buf;
	uint32_t w, h, fmt, off, pitch;
	uint64_t mod, ino;
	unsigned seen;
} panel_fb;

/* The one that shows now; NULL for a dark panel. Good until the next call:
 * one that has not shown for a while is let go of, so a game that ended has
 * its memory back. */
const panel_fb *panel_shows(void);
const panel_fb *panel_kept(int i);    /* 0 to PANEL_KEEP */
void            panel_close(void);

#endif
