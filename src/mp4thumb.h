/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_MP4THUMB_H
#define ZYPEROS_MP4THUMB_H

#include <SDL.h>
#include <stdbool.h>

#include "app.h"

/* An album's cover at the size a page draws it, decoded behind the frame.
 *
 * MP4's shelf has its cards from the launcher's loader, keyed by a shelf's
 * place; Now Playing decodes its one cover on the frame, 30 to 100 ms on the
 * Pixel 2 for a cover of 1400 pixels. A page of rows shows seven covers at
 * once and a new seven a press later, so these are decoded by one thread of
 * their own, made small there (a row's is 56 units), and only made into
 * textures on the frame. A list never waits for one: a row's box stays empty
 * until its cover is in, and mp4thumb_landed says to draw again.
 *
 * An album with no picture gets the cover ZyperOS draws (ui_make_cover).
 * Kept by album and size, the least lately drawn dropped past MP4THUMB_KEEP;
 * all dropped when the library is read again. */

#define MP4THUMB_KEEP 48

/* Album `al`'s cover, `side` pixels square at most; NULL while it is not in.
 * The texture is the keeper's: do not destroy it. */
SDL_Texture *mp4thumb(app *a, int al, int side);
/* True once after covers came in: the page is to be drawn again */
bool mp4thumb_landed(void);
void mp4thumb_forget(void);

#endif
