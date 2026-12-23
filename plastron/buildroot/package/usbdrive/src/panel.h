/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * The Flash Drive page on the panel, held by usbdrive itself so its numbers
 * can change (atlas.h): one dumb buffer scanned out, as splash --still
 * holds a picture, and written in place where a slot changed. The display
 * is let go of (drmDropMaster) at once, so the next splash --still or
 * ZyperOS takes it as usual; the buffer stays on glass until then.
 */
#ifndef USBDRIVE_PANEL_H
#define USBDRIVE_PANEL_H

#include <stdbool.h>
#include <stdint.h>

/* How a landscape picture `w` x `h` goes on a panel scanning `pw` x `ph`: 0
 * as it is, 1 turned (the panel mounted portrait), -1 not at all, being
 * neither's size. A square one fits both ways, and goes the way the
 * handheld's facts say (DEV_TURNED), as the pictures were read. */
static inline int panel_way(int pw, int ph, int w, int h, bool turned)
{
	const bool flat = pw == w && ph == h, side = pw == h && ph == w;

	if (flat && side) return turned;
	return flat ? 0 : side ? 1 : -1;
}

/* The landscape picture `w` x `h` up on the panel. False when there is no
 * display to take, or it is neither the picture's size nor turned to it. */
bool panel_open(const uint32_t *page, int w, int h);

/* The rect of `page` (landscape) onto the panel again */
void panel_update(const uint32_t *page, int x, int y, int rw, int rh);

/* A small landscape picture `w` x `h` onto the panel at (x, y) */
void panel_blit(const uint32_t *px, int w, int h, int x, int y);

/* Let go of the buffer (after another program put its picture up) */
void panel_close(void);

/* One of ZyperOS's pictures in FRAMES (`w` x `h`, `turned` as at_load reads
 * it) up on the panel, where the device has no splash --still to hold it:
 * the Brick's (panel_fb.c). False when it cannot be read or shown. */
bool panel_show(const char *path, int w, int h, bool turned);

#endif
