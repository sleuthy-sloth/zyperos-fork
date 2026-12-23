/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_USBDRIVE_PICS_H
#define ZYPEROS_USBDRIVE_PICS_H

/* The pictures usbdrive shows (plastron's package/usbdrive), which the
 * launcher draws (src/usbdrive_screen.c) and the device's
 * plat_save_screen_hidden saves (src/device/brick.c): the canvas at 480
 * rows, at 480 over its height both ways, 640 x 480 on a 4:3 canvas
 * (0.625), 855 x 480 on a 16:9 one 768 high and 854 x 480 on the Smart
 * Pro's 1624 x 912 (480 over 912). That is what the Brick's usbdrive shows,
 * scaled to its framebuffer (panel_fb.c): a picture's width is its file's,
 * and the atlas's its size line's. On a DRM display usbdrive writes the page
 * pixel for pixel (panel.c), so the pictures and the atlas are the panel's
 * own size there (plat_save_size): 640 x 480 on the Pixel 2, 1280 x 720 on
 * the Smart Pro S. With the atlas at 480 rows on a taller panel, the page
 * was held as it was drawn, both tiles at 0 through a copy.
 * UD_PX is a place in units on them, rounded down; UD_PX_UP a length, up to
 * the pixel it ends in. */
#include "platform.h"   /* ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H */

/* The rows of every picture usbdrive shows: the device's (plat_save_size),
 * else 480, usbdrive's own, a file's format and not a place on a screen (the
 * one typed number, which the launcher's usbdrive_screen.c and the Brick's
 * plat_save_screen_hidden each typed before) */
static inline int ud_save_h(void)
{
	int w, h;

	return plat_save_size(&w, &h) ? h : 480;
}
#define UD_SAVE_H    ud_save_h()
#define UD_PX(u)     ((u) * UD_SAVE_H / ZYPEROS_SCREEN_H)
#define UD_PX_UP(u)  (((u) * UD_SAVE_H + ZYPEROS_SCREEN_H - 1) / ZYPEROS_SCREEN_H)
/* The device's own width too, which the canvas scaled to its rows can miss
 * by the grid it is rounded to */
static inline int ud_save_w(void)
{
	int w, h;

	return plat_save_size(&w, &h) ? w : UD_PX(ZYPEROS_SCREEN_W);
}
#define UD_SAVE_W    ud_save_w()

#endif
