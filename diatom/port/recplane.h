/* SPDX-License-Identifier: GPL-3.0-only OR MPL-2.0 */
/* Vendored from ZyperOS src/recplane.h, which is where it is changed. Copy it
 * back here whole, below this note, when it changes there: make check fails
 * while the two differ (tools/check-copies.py). */
/* A sign on the panel that is in no picture of it (DESIGN.md 11.61): the pill
 * of a recording of the whole screen. A recording reads the largest picture
 * the display shows (src/zycap/panel.c), so what is drawn into the frame is
 * in the video. The sign goes on the display's cursor window instead, which
 * lies over the frame, as portkeys puts the level bar over a port
 * (tools/portkeys.c): nothing of the frame is drawn again for it, and it
 * changes with no flip of the frame's.
 *
 * For whoever is the display's master at the time: the launcher
 * (src/device/pixel2.c) and Diatom (its port/pixel2.c, with a copy of these
 * two files). A frame on the window outlives the program that put it there,
 * as the kernel's own, so each takes it down before it lets go of the
 * display, and once as it takes the display back.
 *
 * One thread at a time. The kernel's own ioctls, written out as
 * src/displayback.c writes them, so tools/recplane-check.c runs anywhere.
 *
 * Under either license above, as src/recpill.h. Plain C. */
#ifndef ZYPEROS_RECPLANE_H
#define ZYPEROS_RECPLANE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The largest sign there is room for, as the player sees it */
#define RECPLANE_W 832
#define RECPLANE_H 64

/* The display: its file, with master, and its CRTC with the panel as it is
 * scanned. A panel taller than wide is held on its side, and the sign is
 * turned as the frame is: its top along the panel's left edge. */
typedef struct {
	int      fd;
	uint32_t crtc;
	int      pw, ph;
} recplane_panel;

/* `px`, w x h of 0xAARRGGBB with straight alpha, its top left at (x, y) of
 * the picture as the player sees it. False when it did not go up: the
 * display is another's, or has no cursor window, which is said once and not
 * asked again. */
bool recplane_show(const recplane_panel *p, const uint32_t *px, int w, int h, int x, int y);

/* The window off. Asked of the display even where nothing of this process's
 * is up: a program that crashed leaves its own. */
void recplane_hide(const recplane_panel *p);

/* The file is about to close: its two buffers let go of. The window is taken
 * down first (recplane_hide). */
void recplane_forget(void);

/* ioctl(2) and mmap(2) and munmap(2) of the buffers, the check's to replace */
typedef struct {
	int   (*ioctl)(int fd, unsigned long request, void *arg);
	void *(*map)(int fd, size_t len, uint64_t at);   /* NULL for refused */
	void  (*unmap)(void *p, size_t len);
} recplane_sys;
extern const recplane_sys *recplane_os;

#endif
