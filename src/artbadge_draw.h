/* SPDX-License-Identifier: GPL-3.0-only */
/* The art badge (src/artbadge.h) on screen, in the theme the launcher is in. */
#ifndef ZYPEROS_ARTBADGE_DRAW_H
#define ZYPEROS_ARTBADGE_DRAW_H

#include <SDL.h>

#include "artbadge.h"

/* Badge `kind` centered on (cx, cy), for a card drawn at `k` of its focused
 * size (ab_diameter), at `alpha` as the card is. Nothing for AB_NONE, or a
 * card too small for one. */
void ab_draw(SDL_Renderer *r, ab_kind kind, float cx, float cy, float k, Uint8 alpha);

/* The same at the top left corner of art whose own top left is (x, y), inset
 * as ab_center says */
void ab_draw_at(SDL_Renderer *r, ab_kind kind, float x, float y, float k, Uint8 alpha);

/* All Games' system pill (DESIGN.md 11.88): the system's short name on the
 * badge's ground, its top left at (x, y), for a card drawn at `k` of its
 * focused size, at `alpha`; nothing under the badge's smallest size */
void ab_pill_draw(SDL_Renderer *r, const char *label, float x, float y, float k, Uint8 alpha);
/* The same at the art's top left corner (x, y), inset as the badge is */
void ab_pill_draw_at(SDL_Renderer *r, const char *label, float x, float y, float k, Uint8 alpha);

#endif
