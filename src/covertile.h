/* SPDX-License-Identifier: GPL-3.0-only */
/* A cover as a small square tile, for a row of a list (the Search page,
 * DESIGN.md 11.89): the whole cover in the middle of a square of its own
 * blurred colors, as a cell of the Grid shows art of another shape than its
 * own (src/gamegrid.c), a square one filling it, a cut-out on a plain card.
 *
 * Made once at the panel's own pixels from the picture as it lands: a cover
 * of 500 drawn at 43 by the renderer alone takes one texel in ten and
 * sparkles; here every pixel is the mean of what it covers. A picture this
 * small is also a small texture, so a list of hundreds costs the card's
 * read and no more. The caller gives the colors: no theme read here. */
#ifndef ZYPEROS_COVERTILE_H
#define ZYPEROS_COVERTILE_H

#include <SDL.h>

#include "theme.h"

typedef struct {
	int side;            /* pixels */
	float corner;        /* the tile's corners, in pixels (0 with Square) */
	float inner;         /* the cover's own corners in it */
	ds_rgb ground;       /* what the blurred colors are toned toward... */
	int tone;            /* ...by this much of 255 */
	ds_rgb card;         /* under a cut-out */
} cover_tile_look;

/* The tile of `art` (ARGB8888), the caller's to free; NULL without one */
SDL_Surface *cover_tile(const SDL_Surface *art, const cover_tile_look *l);

#endif
