/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SPRITETEX_H
#define ZYPEROS_SPRITETEX_H

/* A sprite of design/pixel, as src/pixelart.h has it, drawn by the launcher
 * itself: Album's own albums with no picture to show, and the tiles of
 * Immich's pages. */
#include <SDL.h>

/* As a texture, a texel a cell, with the one cell of outline round it that
 * design/tools/pixelart.py's outlined() adds for every other place that
 * draws one. The caller's to free; NULL with no memory. */
SDL_Texture *sprite_texture(SDL_Renderer *r, const char *const *rows, int w, int h);

/* One of `w` by `h` cells in the middle of `room`, a cell about `cell` units:
 * a whole number of the panel's pixels, and the sprite starts on one, so no
 * edge is blurred */
void sprite_draw_in(SDL_Renderer *r, SDL_Texture *t, int w, int h, int cell, const SDL_Rect *room);

#endif
