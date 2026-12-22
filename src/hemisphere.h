/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_HEMISPHERE_H
#define ZYPEROS_HEMISPHERE_H

/* Which half of the world the player is in, by the time zone alone
 * (src/clock.h's names). No SDL and no files. */
#include <stdbool.h>

/* The zone's places are south of the equator; false for one north of it, on
 * no land (UTC) or not known */
bool zone_south(const char *zone);

#endif
