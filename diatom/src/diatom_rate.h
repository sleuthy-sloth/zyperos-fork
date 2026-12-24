/* Between Diatom and a core that can hold a game at 30 pictures a second:
 * ZyperOS's PPSSPP (mk/patches/ppsspp-frame-rate.patch holds the same text).
 *
 * The core asks for this once, as it is loaded, and keeps the pointer: the
 * frontend writes `limit`, the core reads it at each of the game's frames
 * and writes the rest. A frontend that does not know the call answers false,
 * and the core's Auto is then up to 60, as upstream; a core that never asks
 * is never judged. The words are read and written from two threads, each by
 * itself (__atomic, relaxed). */
#ifndef DIATOM_RATE_H
#define DIATOM_RATE_H

#include <stdint.h>

/* RETRO_ENVIRONMENT_PRIVATE | 0x5A01. data: diatom_rate **, the frontend's */
#define DIATOM_ENVIRONMENT_GET_RATE (0x20000 | 0x5A01)

typedef struct {
	uint32_t limit;     /* frontend: 1 to hold the game at 30, 0 not to */
	uint32_t judged;    /* core: 1 while the player's Frame Rate is Auto */
	uint32_t own_wait;  /* core: 1 for a game whose own wait makes the 30 */
	uint32_t left_out;  /* core: pictures left out for the 30, counted up */
} diatom_rate;

#endif
