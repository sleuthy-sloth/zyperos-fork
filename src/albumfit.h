/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_ALBUMFIT_H
#define ZYPEROS_ALBUMFIT_H

/* A picture made small for Album (DESIGN.md 11.68), on an art worker, never
 * on a frame: a screenshot is a few hundred pixels a side and is left as it
 * is, but a file of the player's own in Pictures/ can be a camera's twelve
 * megapixels, 48 MB as a texture, on a handheld whose screen is 640 wide.
 * The page asks for its tiles at 256 a side at most and the viewer at the
 * panel's longer side.
 *
 * Made smaller by the mean of the pixels each new one covers, so a photo is
 * smooth and not a sample of every fifteenth pixel. Never made larger: that
 * is the draw's, by the nearest pixel. Only SDL's surfaces, no renderer:
 * tools/albumfit-check.c holds it (make check-albumfit). */
#include <stdbool.h>
#include <stddef.h>

#include <SDL.h>

/* `src` no larger than `max_side` on its longer side. A picture that
 * already is comes back as it is, the same surface. Otherwise a new ARGB8888
 * surface, `src` freed. NULL for NULL, and NULL (with `src` freed) when
 * there was no memory for the smaller one. */
SDL_Surface *albumfit_shrink(SDL_Surface *src, int max_side);

/* The same for a tile, which is cut square from the picture's middle: no
 * smaller on the shorter side than a 4:3 photo made to `side` is, so a
 * panorama is not a few lines drawn large; never wider than four of it. */
SDL_Surface *albumfit_tile(SDL_Surface *src, int side);

/* A picture's width and height, read from the file's first bytes with no
 * decode: a PNG's header, a JPEG's frame part past its EXIF, or a WebP's
 * first part (a still one's: one that moves is no picture here). By what the
 * file is, whatever its name says. False for a file that is none of them, that
 * is cut short of them, or that is not there; and for a JPEG with anything
 * before its frame that a JPEG does not have there, since its decoder could
 * then find another frame than this did. Opened as the picture itself is
 * (src/card2io.h): on the second card never a link, a FIFO or a device. */
bool albumfit_size(const char *path, int *w, int *h);
/* The same of a picture in memory, by the same reader, and which of them it
 * is */
typedef enum { ALBUMFIT_NONE, ALBUMFIT_PNG, ALBUMFIT_JPEG, ALBUMFIT_WEBP } albumfit_kind;
albumfit_kind albumfit_size_mem(const void *bytes, size_t n, int *w, int *h);
/* Which of them a file is */
albumfit_kind albumfit_kind_of(const char *path);

/* A decode holds the whole picture, three or four bytes a pixel, before it
 * is made small: 25 megapixels is 175 MB for a moment, and a handheld has
 * 1 GB for everything. So a picture over this is not read, and shows as one
 * that cannot be shown: a phone's 12 and 24 megapixels are under it, its 48
 * and 50 are over. */
#define ALBUMFIT_MAX_PIXELS 25000000L
/* ...and one over this is read alone, never two of them at a time
 * (src/texload.c's workers) */
#define ALBUMFIT_ALONE_PIXELS 2000000L
/* Whether Album reads the file at all: a picture by albumfit_size, of some
 * width and height, of ALBUMFIT_MAX_PIXELS at most. *pixels (NULL for no
 * interest) how many it has. */
bool albumfit_reads_n(const char *path, long *pixels);
static inline bool albumfit_reads(const char *path)
{
	return albumfit_reads_n(path, NULL);
}

#endif
