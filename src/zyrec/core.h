/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYREC_CORE_H
#define ZYREC_CORE_H

/* The encoder held to one core, the one the others leave most of. Left to the
 * scheduler it goes from core to core and shares each with the game's threads
 * in turn: God of War on the Pixel 2 lost 10.8 of 100 pictures beside it, and
 * 5.7 with it held to the first core (2026-12-23, one run). */
#include <stdbool.h>

#define CORE_MOST 16
#define CORE_BETTER 15            /* points of 100 less than on this one, to go there */

/* `load`: what each of `n` cores did for others, 0 to 100, in the last while;
 * `at` the one that is held, -1 for none. The one to hold now. */
int core_pick(const int *load, int n, int at);

/* Now and then, `ms` any clock: looks, and goes where it is better every two
 * seconds. Nothing where the system has no such thing. */
void core_turn(long ms);

#endif
