/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SAVER_PICK_H
#define ZYPEROS_SAVER_PICK_H

/* The picture of each of Screensaver Shows' choices (DESIGN.md 11.37), for
 * its list in MENU and the tutorial's step: the clock itself, telling the
 * time, and for the two that show what is on the card their pixel art on the
 * ink. */
#include <SDL.h>

/* `shows` a saver_shows, on the small screen `screen` (src/ds/preview.h) */
void saver_pick_draw(SDL_Renderer *r, int shows, const SDL_Rect *screen);
/* Its textures let go, before the renderer they are of is: made again by the
 * next draw */
void saver_pick_free(void);

#endif
