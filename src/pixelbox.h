/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_PIXELBOX_H
#define ZYPEROS_PIXELBOX_H

/* A box drawn as pixel art, for words over a picture (DESIGN.md 11.37): the
 * theme's surface in a dark outline with stepped corners, light along its
 * top and shaded along its foot, its hard shadow a cell down and right. Its
 * cells are the clock's (src/clockscene.h), whole pixels of the panel. */
#include <SDL.h>
#include <stdbool.h>

/* A cell's side in units, and the cells that hold `units` */
float pixelbox_cell(void);
int   pixelbox_cells(float units);

typedef struct {
	SDL_Texture *t;
	int          w, h, tile, theme;
	unsigned     tint;
	bool         key;
} pixelbox;

/* Its picture in `b`, kept until what it is of changes: `w` by `h` cells,
 * outline and all, at (x, y) in units, at `alpha`. The first `tile` cells of
 * it stand on `tint`, woven up into the surface. `key` is a button's cap: raised,
 * its foot two cells deep, no shadow. */
void pixelbox_draw(SDL_Renderer *r, pixelbox *b, float x, float y, int w, int h, int tile, unsigned tint, bool key, Uint8 alpha);
void pixelbox_free(pixelbox *b);

/* A key's cap in cells, and as wide for START's play mark where the handheld
 * prints one: the mark on the cap at (x, y) in units */
#define PIXELBOX_KEY_H 9
void pixelbox_play(SDL_Renderer *r, float x, float y, SDL_Color c);

#endif
