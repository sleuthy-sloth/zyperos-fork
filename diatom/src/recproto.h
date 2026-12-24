/* SPDX-License-Identifier: GPL-3.0-only OR MPL-2.0 */
/* Vendored from ZyperOS src/recproto.h, which is where it is changed. Copy it
 * back here whole, below this note, when it changes there: make check fails
 * while the two differ (tools/check-copies.py). */
#ifndef ZYPEROS_RECPROTO_H
#define ZYPEROS_RECPROTO_H

/* A screen recording, on its way from Diatom to zyrec (DESIGN.md 11.61).
 *
 * Diatom starts zyrec (src/zyrec/zyrec.c) with one end of a socket pair as
 * its descriptor RECP_FD and hands it each frame and the sound as they are,
 * in messages: a head, then `bytes` of payload. Both run on one handheld, so
 * a number is the machine's own.
 *
 *   RECP_FRAME  a recp_frame, then h rows of w pixels with nothing between
 *               them, as the core drew them
 *   RECP_SOUND  the core's sound, 16-bit stereo
 *   RECP_END    no payload: the recording stops at `at`. The socket closed
 *               with none (Diatom gone) stops it at the last of what came
 *
 * Time is the sound's: `at` is counted in sound frames at the core's own rate
 * since the recording began (--rate), the place in the sound where a frame is
 * shown or a piece of sound starts. A piece that never came is silence there,
 * and a frame that never came leaves the one before it on the screen, so what
 * is dropped never moves what follows.
 *
 * zyrec answers in lines, on the same socket:
 *
 *   FULL                          the card has less than --min-free left: it
 *                                 takes no more, and saves what it has. Said
 *                                 before the first frame, there is no file,
 *                                 and FAILED follows
 *   BIG                           the file is as large as one can be, 4 GB:
 *                                 the same
 *   SAVED ms= frames= bytes= cpu_ms=   the file is in its place
 *   FAILED why=                   there is none
 *
 * Diatom carries a copy of this file in its src/. */

#include <stdint.h>

#define RECP_FD 3

/* What stays free on the card for the player's own files, saves first: a
 * recording ends there, and Album's kept pictures (src/immichcache.h) give way */
#define RECP_MIN_FREE (200ull * 1000 * 1000)

enum { RECP_FRAME = 1, RECP_SOUND = 2, RECP_END = 3 };

/* recp_frame.fmt: a pixel is 2 bytes, or 4 with the top one unused */
enum { RECP_RGB565 = 0, RECP_XRGB8888 = 1 };

typedef struct {
	uint32_t kind, bytes;
	int64_t  at;
} recp_head;

typedef struct {
	uint32_t w, h, fmt, pad;
} recp_frame;

/* The largest side a frame can have, and the largest payload there is */
#define RECP_MAX_SIDE  2048u
#define RECP_MAX_BYTES (RECP_MAX_SIDE * RECP_MAX_SIDE * 4u + (uint32_t)sizeof(recp_frame))

/* A recording is written beside its place, under a name nothing lists: a dot
 * before the file's own and this after it ("Zelda 2026-12-22 21.40.05.mp4" is
 * ".Zelda 2026-12-22 21.40.05.mp4.part"), locked (flock) while zyrec writes
 * it. One that is not locked was cut short, by a power-off or a crash: as it
 * counts the pictures the launcher has zyrec make it whole (--finish) from the
 * list beside it, RECP_LIST in place of RECP_PART, and gives it its name, or
 * takes it off the card where there is too little (src/album.c's part_end). */
#define RECP_PART ".part"
#define RECP_LIST ".list"

#endif
