/* A screen recording (ZyperOS's DESIGN.md 11.61): the core's own frames and
 * its own sound, handed as they are to a program of the launcher's that makes
 * the video (zyrec, RUN rec=), over a socket pair, in the messages of
 * recproto.h.
 *
 * THE GAME NEVER WAITS FOR IT. A frame or a piece of sound is copied into a
 * ring here and the frame loop goes on; a thread of this file's writes the
 * ring to the socket and does all the waiting there is: for the encoder, for
 * the program to start, for the file to be closed. A frame the ring has no
 * room for is dropped and counted. The sound keeps a part of the ring frames
 * are not given, so it is the last thing lost.
 *
 * THE CLOCK IS THE SOUND, counted in the core's own frames of it since the
 * start: every message says its place there, so nothing dropped moves what
 * comes after, and a frame is on the screen as long as the sound that came
 * with it.
 *
 *   At full speed and under it, that is the game's own time: a game the
 *   handheld runs at 50 of 60 frames a second plays at its right speed in the
 *   file, picture and sound together, where the wall clock's would stutter.
 *   Fast forward is muted, and the frame loop makes silence for the time each
 *   fast turn takes (main.c): the file has the same silence, so the game is
 *   as fast in it as it was on the screen.
 *   A state loaded, or a reset, is a cut in the picture and in the sound and
 *   nothing to the clock.
 *   A core that makes no sound at all is given silence for the turns it runs
 *   (REC_STILL).
 *
 * With no recording there is no ring, no thread, no socket and no program,
 * and the frame loop's cost is a flag it reads. */
#ifndef DIATOM_REC_H
#define DIATOM_REC_H

#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "diatom_port.h"

/* How long a recording is at most, and what it leaves free on the card */
#define REC_MAX_MS   (5 * 60 * 1000)
#define REC_MIN_FREE (200ull * 1000 * 1000)

/* Turns with no sound at all before a core is one that makes none: more than
 * the longest a core keeps its sound to hand it over at once */
#define REC_STILL 12

typedef struct {
	const char   *bin;       /* the encoder */
	const char   *base;      /* RUN shots=: the file is this, the time and .mp4 */
	double        rate;      /* the core's sound, frames a second */
	double        fps;       /* its pictures */
	double        aspect;    /* the shape the screen shows them at */
	int           w, h;      /* a frame now, and the largest the core says it has */
	int           max_w, max_h;
	diatom_pixfmt fmt;
} rec_spec;

typedef enum { REC_BY_HAND, REC_BY_LIMIT, REC_BY_ROOM, REC_BY_ERROR, REC_BY_PAUSE, REC_BY_GAME } rec_end;

typedef struct {
	bool    saved;
	bool    full;            /* the card had no room: for the rest of it, or for any */
	char    path[1100];
	char    why[160];        /* not saved: what the encoder said */
	rec_end end;
	long    ms, frames, bytes, cpu_ms;
	long    dropped, sound_dropped;   /* frames, and pieces of sound, with no room */
	int     w, h;            /* the picture's size as it began */
	/* The clock above against the time it took, the first turn to the
	 * stop: 100 is the game at its full speed, and less is a game this
	 * handheld ran slower than that while it recorded */
	double  speed;
} rec_result;

/* Read on every push of sound: the one cost of not recording */
extern atomic_bool rec_running;
static inline bool rec_on(void) { return atomic_load_explicit(&rec_running, memory_order_relaxed); }

/* Begins; false with the last one still being closed, no memory or no thread.
 * The program is started by the thread, never here. */
bool rec_start(const rec_spec *s);

/* The core's sound as it hands it over, on whatever thread it does; NULL for
 * silence that long */
void rec_sound(const int16_t *s, size_t frames);

/* One turn of the frame loop, after its sound: the picture the panel gets in
 * it (NULL where it gets none), and how long the turn is on the clock above */
void rec_turn(const void *px, int w, int h, size_t pitch, diatom_pixfmt fmt, double lasts);

/* Ends it, at once here: the thread closes the file. Nothing when none runs. */
void rec_stop(rec_end why);

/* Once a turn: true the one time a recording ended is closed, with how it
 * went. It ends one that ran its time out, or whose program is through (the
 * card full, an error). */
bool rec_poll(rec_result *out);

/* As rec_poll, waiting for the file: for the end of a game, before the
 * launcher hears of it. False with nothing to wait for. */
bool rec_finish(rec_result *out);

#endif
