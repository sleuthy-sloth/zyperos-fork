/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "db.h"
#include "design.h"   /* rest-read, hold-steady */

/* Each stick direction's calibration (#597): a stick's two halves reach
 * different lengths on each unit (an R36S-V21, 2026-12-01: X -1304..1800,
 * RX -1800..1230 of -1800..1800 at the board's gain), so a game read the
 * short side as a part push. The calibration measures how far each
 * direction reaches and keeps that reach in the handheld's database
 * ("stick.x.neg"...); at each start the launcher gives each direction the
 * gain that takes its reach to full scale to what reads the sticks, below
 * every program, so every program reading the pad gets it. Nothing kept,
 * nothing given: the reader's own, as before.
 *
 * What reads the sticks is the handheld's own: a stick reader
 * (stickcal_gains, below), each in a file of its own,
 * src/device/<name>_sticks.c, that its build names (src/device/build.h,
 * `sticks`) and that answers plat_stick_gains. Nothing here or in the
 * screen names one (make check-stickcal), so a handheld with sticks of
 * another kind adds its file and nothing else.
 *
 * The screen that measures is src/stickcal_screen.h (DESIGN.md 11.74); the
 * measure itself, below, is plain C with no SDL, so tools/stickcal-check.c
 * drives it. */

#define STICKCAL_DIRS 8
/* Full scale each way, as every reader reports a stick: -1800..1800 */
#define STICKCAL_FULL 1800
/* Of a direction's furthest point, the share that meets full scale: a push
 * to the edge seldom comes back to the very furthest point measured, so
 * 2% of travel is kept spare, as muOS's joycal keeps (its 0.02 margin) */
#define STICKCAL_KEEP 98
/* The gains a reader takes, percent */
#define STICKCAL_GAIN_MAX 1000
/* The scale taken for a direction whose reader says no gain (stickcal_begin) */
#define STICKCAL_SCALE_DEFAULT 180

/* Direction i (0..7): x neg, x pos, y neg, y pos, rx neg, rx pos, ry neg,
 * ry pos, as the input device reports them */
const char *stickcal_name(int i);   /* "abs_x_neg" */
/* Its reach's key in the database where the reader counts in the first unit:
 * "stick.x.neg". In another (stickcal_gains' unit) it is "stick.mv.x.neg". */
const char *stickcal_key(int i);

/* A handheld's stick reader, as the calibration drives it. A gain is
 * percent of a read at the measure, one each direction in stickcal_name's
 * order, 1 to STICKCAL_GAIN_MAX. A reader that learns a direction's reach
 * as it goes, where it has no gain of its own, says minus the gain its reach
 * so far comes to; given back below 0, the direction learns again. */
typedef struct stickcal_gains {
	/* Whether its sticks take gains now */
	bool (*here)(void);
	/* Every direction read for the measure: its distance from the middle as
	 * the reader has it, unscaled, no clamp short of full scale; how many */
	int  (*measure)(void);
	/* The gains in force into g, 0 where one is not known; true when all
	 * eight are */
	bool (*read)(int g[STICKCAL_DIRS]);
	/* g in force: 1 to STICKCAL_GAIN_MAX that gain, below 0 learned as it
	 * goes where the reader learns, anything else left as it is; how many
	 * directions took theirs */
	int  (*write)(const int g[STICKCAL_DIRS]);
	/* The reader's own, as before any calibration; how many directions */
	int  (*own)(void);
	/* What a read at the measure counts in, where that changed after
	 * calibrations were first kept (a driver that reads its sticks in
	 * other units now): its name, part of the reaches' keys. NULL, or no
	 * function, for what the first calibrations counted in. */
	const char *(*unit)(void);
	/* A reach the first calibrations kept, in `unit`'s unit now; 0 for one
	 * that cannot be. NULL, or no function, where none can. */
	int  (*from_first)(int reach);
} stickcal_gains;

/* This handheld's stick reader: its sticks file's (src/device/build.h,
 * `sticks`), the host's its profile's (src/device/brick.c); NULL: no sticks
 * to calibrate */
const struct stickcal_gains *plat_stick_gains(void);   /* optional: NULL */

/* The gain, in percent, that takes a reach measured at the measure to full
 * scale at STICKCAL_KEEP of it: 0 when it would fall outside the 1..1000 a
 * reader takes */
int stickcal_gain(int reach);

/* Whether the sticks can be calibrated here: a reader whose sticks take
 * gains now (plat_stick_tuning_here) */
bool stickcal_here(void);

/* The gains of the reaches d keeps, given to the reader; how many took
 * theirs. A direction with none kept is left as it is; a measure the
 * reader was left in ends. Where the reader counts in another unit than
 * the first calibrations, theirs are converted and kept beside them
 * (from_first), so an older version keeps its own: once, and again for a
 * stick an older version calibrated since, after a Roll Back or in the other
 * slot, so the newer calibration counts. */
int stickcal_apply(db *d);

/* Every direction read for the measure; how many */
int stickcal_measure(void);

/* The gains in force now, into g; true when all eight are known. Taken
 * before a measure, so a cancel puts back exactly what was there. */
bool stickcal_read(int g[STICKCAL_DIRS]);

/* g given to the reader (as stickcal_gains' write); how many took theirs */
int stickcal_write(const int g[STICKCAL_DIRS]);

/* Whether d keeps a calibration: any of the eight reaches */
bool stickcal_kept(db *d);

/* Stick `stick`'s four reaches (0 the left: x neg, x pos, y neg, y pos; 1
 * the right: rx..., ry...) kept in d, in the reader's unit */
void stickcal_keep(db *d, int stick, const int reach[4]);

/* Reset: the kept reaches, the first unit's too, deleted from d and the
 * reader's own put back; how many directions */
int stickcal_reset(db *d);

/* ---- the measure (my picks in the stick calibration lab, 2026-12-01) ------
 *
 * Both sticks let go first: every read within STICKCAL_REST_SPREAD of the
 * others for STICKCAL_REST_MS and within STICKCAL_REST_FAR of the middle (a
 * stick held pushed is no rest). Then one stick at a time, the left and then
 * the right, spun round its edge: each of the eight ways (45 degrees each)
 * counts once the stick has been out that way twice past half the range,
 * the second time adding under 2% to the first, and its furthest past 60%
 * (the shortest side measured, 68%, passes; a gentle spin does not). Once
 * every way counts, a ring fills for STICKCAL_HOLD_MS; a reach 2% further
 * starts it again, a way that stops counting stops it; full, the stick is
 * done, and after the right one the measure is.
 *
 * The reads are the measure's (stickcal_measure), where no clamp at full
 * scale hides an end; the rules above and the outline are on the scale a
 * game gets with the gains that were in force before (`scale`), so the shape
 * is what a game reads today. What is kept is each axis's furthest each way
 * at the measure, from the reader's own middle. */

#define STICKCAL_BINS        64     /* the outline: one furthest point a bin of angle */
#define STICKCAL_WAYS        8
#define STICKCAL_REST_MS     DS_MS_REST_READ
#define STICKCAL_HOLD_MS     DS_MS_HOLD_STEADY
#define STICKCAL_REST_SPREAD 160    /* units on today's scale */
#define STICKCAL_REST_FAR    600
#define STICKCAL_WAY_IN      0.5f   /* out that way: past half the range */
#define STICKCAL_WAY_MIN     0.6f   /* a way counts only past 60% */
#define STICKCAL_WAY_GREW    0.02f  /* the second visit adds under 2% */
#define STICKCAL_OUTLINE_MIN 0.2f   /* the outline starts past a fifth */
#define STICKCAL_OUTLINE_CAP 1.25f

typedef enum { SC_REST, SC_GO, SC_HOLD, SC_DONE } sc_stage;

/* One of the eight ways: its furthest, and before this visit; how many
 * visits; out that way now; counted */
typedef struct {
	float max, before;
	int   visits;
	bool  inside, steady;
} stickcal_way;

/* One stick's record */
typedef struct {
	int          lo[2], hi[2];          /* x and y's furthest each way, at the measure */
	float        bins[STICKCAL_BINS];   /* the outline: of full scale, today's */
	stickcal_way way[STICKCAL_WAYS];    /* 0 right, then clockwise (y down) */
	/* The last read past the outline's floor, for the bins a spin passes
	 * between two reads: its bin and its reach (last_on: there is one) */
	int          last_bin;
	float        last_rr;
	bool         last_on;
} stickcal_rec;

typedef struct {
	sc_stage     stage;
	int          stick;                 /* the one measured: 0 left, 1 right */
	stickcal_rec rec[2];
	bool         skipped[2];            /* a stick given up on: its calibration stays as it was */
	int          scale[STICKCAL_DIRS];  /* the gains a game had before, percent */
	/* The rest: since when the reads have held still, and their spread */
	uint32_t     rest_t0;
	bool         rest_on;
	int          rest_lo[4], rest_hi[4];
	long         rest_sum[4];
	int          rest_n;
	/* The hold: since when, and each way's furthest when it began */
	uint32_t     hold_t0;
	float        hold_base[STICKCAL_WAYS];
	uint32_t     go_t0;                 /* when this stick's spin began */
} stickcal_run;

/* What a frame of the measure did, for its sound */
typedef enum {
	SC_EV_NONE,
	SC_EV_RESTED,   /* the rest is read: the spin begins (move) */
	SC_EV_WAY,      /* a way began to count (move, soft) */
	SC_EV_NEXT,     /* the left stick is done: the right one's turn (accept) */
	SC_EV_DONE      /* both done (reward): the caller keeps and applies */
} sc_event;

/* A new measure at `now`, with the gains a game had (scale, percent, as
 * stickcal_read gives them, a learned one's size; NULL or a gain of 0:
 * STICKCAL_SCALE_DEFAULT) */
void stickcal_begin(stickcal_run *r, const int scale[STICKCAL_DIRS], uint32_t now);

/* One read of both sticks at the measure (x then y, each -1800..1800) at
 * `now`: the measure's step, and what it did */
sc_event stickcal_step(stickcal_run *r, const int left[2], const int right[2], uint32_t now);

/* The stick being measured given up on (a stick that is broken never
 * finishes its spin): its calibration stays as it was, kept or Default, and
 * the other one's measure goes on (the left skipped: the right's turn,
 * SC_EV_NEXT; the right skipped: the measure is over, SC_EV_DONE). Only in
 * a stick's spin or hold: the rest has no stick yet, and SC_EV_NONE. */
sc_event stickcal_skip(stickcal_run *r, uint32_t now);

/* Whether stick `stick` was skipped */
bool stickcal_skipped(const stickcal_run *r, int stick);

/* The measure over (SC_EV_DONE): the reaches of each stick not skipped kept
 * in d and every direction given its gain; the gains `before` (as
 * stickcal_read took them, NULL when none were read) put back first, so a
 * stick skipped keeps what it had, its calibration or the reader's own,
 * and not the measure's gain 100. How many sticks were kept: none when both
 * were skipped, which changes nothing. */
int stickcal_finish(stickcal_run *r, db *d, const int before[STICKCAL_DIRS]);

/* A read of stick `stick` on today's scale, of full scale (1 the end) */
void stickcal_today(const stickcal_run *r, int stick, const int raw[2], float *x, float *y);

/* The rest's ring, 0 to 1; the hold's, 0 to 1 (0 outside them) */
float stickcal_rest_fill(const stickcal_run *r, uint32_t now);
float stickcal_hold_fill(const stickcal_run *r, uint32_t now);

/* Whether way `w` (0 right, clockwise) of stick `stick` counts */
bool stickcal_way_steady(const stickcal_run *r, int stick, int w);

/* Stick `stick`'s four reaches measured (x neg, x pos, y neg, y pos), as
 * stickcal_keep takes them */
void stickcal_reaches(const stickcal_run *r, int stick, int reach[4]);
