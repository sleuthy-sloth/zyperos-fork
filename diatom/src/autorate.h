/* Frame Rate on Auto, between the frame loop, the rule (framerate.h), the
 * core that does the 30 (diatom_rate.h) and the launcher. Quiet for every
 * core that does not ask for diatom_rate, and while the player's Frame Rate
 * is not Auto.
 *
 * Each change is one line in the log and a "RATE\tfps=30" (or 60) to the
 * launcher, which starts the game there the next time (RUN framerate=). */
#ifndef DIATOM_AUTORATE_H
#define DIATOM_AUTORATE_H

#include <stdbool.h>

#include "diatom_rate.h"

/* The core's ask (env.c) */
diatom_rate *autorate_shared(void);

/* A game is about to be loaded, to start at `rate`, 30 or anything else for
 * up to 60: before the core's first frame, so a game that starts at 30 has no
 * frame at 60 */
void autorate_load(int rate);

/* Its frame loop starts, at `fps`; and has ended */
void autorate_begin(double fps);
void autorate_end(void);

/* A turn at 1x of a core paced by its sound: framerate.h, fr_turn */
void autorate_turn(double wall_us, double busy_us, double sound_us, bool undrawn);

/* framerate_pause and framerate_moved */
void autorate_pause(void);
void autorate_moved(void);

#endif /* DIATOM_AUTORATE_H */
