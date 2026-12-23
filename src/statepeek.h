/* SPDX-License-Identifier: GPL-3.0-only */
/* The first bytes of the core's part of a Diatom state file, and the name
 * of the core that wrote it, without reading the rest.
 *
 * The file is Diatom's (diatom/src/statefile.h): its header, then the
 * core's bytes as they are or an LZ4 block since 2026-11-12, of which only
 * as much is unpacked as is asked for. For the launcher's looks at a resume
 * before the game starts: the BIOS a DS state (src/dsbios.h) or a Game Boy
 * Advance state (src/gbabios.h) was made with.
 *
 * Plain C, no SDL: tools/dsbios-check.c and tools/gbabios-check.c hold it. */
#ifndef ZYPEROS_STATEPEEK_H
#define ZYPEROS_STATEPEEK_H

#include <stddef.h>
#include <stdint.h>

/* The first `want` bytes (at most 4096) of the core's part of the state at
 * `path` into `out`, and the core's name into `core` (`core_n` bytes; NULL
 * when not wanted). How many bytes it gave: fewer than `want` for a state
 * that short or cut, 0 for no Diatom state of a version known here, or a
 * file that cannot be read. */
size_t sp_peek(const char *path, uint8_t *out, size_t want, char *core, size_t core_n);

#endif
