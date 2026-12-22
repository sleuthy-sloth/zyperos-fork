/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_PIXELBOX_H
#define ZYPEROS_PIXELBOX_H

/* A box drawn as pixel art, for words over a picture (DESIGN.md 11.37): the
 * theme's surface in a dark outline with stepped corners, light along its
 * top and shaded along its foot, its hard shadow a cell down and right. Its
 * cells are the clock's (src/clockscene.h), whole pixels of the panel. */
#include <SDL.h>
#include <stdbool.h>
#include <time.h>

/* A cell's side in units, and the cells that hold `units` */
float pixelbox_cell(void);
int   pixelbox_cells(float units);

typedef struct {
	SDL_Texture *t;
	int          w, h, tile, theme;
	unsigned     tint;
	int          told;    /* the time it tells, 0 for none */
} pixelbox;

/* Its picture in `b`, kept until what it is of changes: `w` by `h` cells,
 * outline and all, at (x, y) in units, at `alpha`. The first `tile` cells of
 * it stand on `tint`, woven up into the surface. */
void pixelbox_draw(SDL_Renderer *r, pixelbox *b, float x, float y, int w, int h, int tile, unsigned tint, Uint8 alpha);
void pixelbox_free(pixelbox *b);

/* A box `h` cells tall that tells the time in pixel digits, `pad` cells to each
 * side of them, its colon beating once a second; how wide it is
 * in cells, and the fewest it is tall */
int  pixelbox_time_h(void);
int  pixelbox_time_w(const struct tm *tm, bool h24, int pad);
void pixelbox_time(SDL_Renderer *r, pixelbox *b, float x, float y, int h, int pad, const struct tm *tm, bool h24);

#endif
