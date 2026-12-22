/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_CLOCK_SAVER_H
#define ZYPEROS_CLOCK_SAVER_H

/* The clock screensaver on the screen (DESIGN.md 11.37): src/clockscene.h's
 * picture, each of its cells a whole number of the panel's pixels, and the
 * day in words under the time. A mode of the shelf's loop, as the other
 * screensavers are (src/saver_screen.c calls it). */
#include "app.h"

/* Whether a frame is due at `now`: ten a second */
bool clock_saver_step(unsigned now);
void clock_saver_draw(app *a, unsigned now);
void clock_saver_end(void);

/* The picture alone in a small screen of a list (Screensaver Shows) */
void clock_saver_small(SDL_Renderer *r, const SDL_Rect *in, unsigned now);

/* For a host shot (--saver clock HH:MM): the time it tells; the ms it is at,
 * and the southern half of the world (--saver-at MS, --saver-south) */
extern const char *g_shot_clock;
extern int g_shot_clock_ms;
extern bool g_shot_clock_south;

#endif
