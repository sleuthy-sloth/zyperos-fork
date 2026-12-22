/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_IMMICHFIND_H
#define ZYPEROS_IMMICHFIND_H

/* Immich's server looked for on the network the handheld is on (DESIGN.md
 * 11.68, "Connecting"): each address of its own /24 is asked once, on
 * Immich's port, for Immich's greeting (GET /api/server/ping, which answers
 * {"res":"pong"}), and nothing else is said to anybody. Only when the player
 * presses A on Connect. A worker's: it takes IMMF_MS at most. */
#include <stdbool.h>

#define IMMF_MAX 4        /* the servers found that are kept */
#define IMMF_MS  3500
/* The asks that begin together, and how long after each such wave the next
 * does: 254 of them over about half a second, never all in one moment */
#define IMMF_WAVE    32
#define IMMF_WAVE_MS 60

/* The servers on the /24 of each of `own` (host order), at `port`: their
 * addresses into `out`; how many. `stop` ends it early (NULL for never). */
int immf_look(const unsigned *own, int nown, int port, unsigned *out, int max,
              bool (*stop)(void *ctx), void *ctx);

#endif
