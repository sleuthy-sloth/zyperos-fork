/* The PSP's Frame Rate on Auto: the rule. See framerate.h. */
#include "framerate.h"

#include <stdlib.h>
#include <string.h>

/* The share of a pair of pictures (one left out, one drawn) that the drawn
 * one takes, before this game has shown it: Tekken 6's is 0.62 (17.5 of
 * 28.4 ms) */
#define DRAWN_SHARE 0.70

static void second_new(framerate *f)
{
	f->wall = f->sound = 0.0;
	f->turns = f->flips = f->undrawn = f->limited = f->n = 0;
}

void framerate_begin(framerate *f, int rate, double period_us, bool own_wait)
{
	memset(f, 0, sizeof *f);
	f->rate = rate == 30 ? 30 : 60;
	f->period_us = period_us;
	f->own_wait = own_wait;
	f->why = "";
	f->climbed = -2.0 * FR_FAIL_S;
	f->settle = FR_SETTLE_S;
}

void framerate_pause(framerate *f) { second_new(f); }

void framerate_moved(framerate *f)
{
	second_new(f);
	f->bad = f->slow = 0;
	f->judged = 0;
	f->room = 0.0;
	f->settle = f->t + FR_SETTLE_S;
}

bool framerate_turn(framerate *f, const fr_turn *t)
{
	double w = t->busy_us;

	if (t->wall_us > FR_STALL_US) { second_new(f); return false; }
	if (f->rate == 60) {
		/* What a drawn picture costs beside one left out, for later */
		if (t->undrawn) f->pair = f->pair > 0 ? f->pair + (w - f->pair) / 20 : w;
		else            f->drawn = f->drawn > 0 ? f->drawn + (w - f->drawn) / 20 : w;
	} else if (t->limited > 0) {
		double share = f->pair > 0 && f->drawn > 0 ? f->drawn / f->pair : DRAWN_SHARE;

		w *= share < 0.5 ? 0.5 : share > 1.0 ? 1.0 : share;
	}
	f->turns++;
	f->flips += t->undrawn ? 2 : 1;
	f->undrawn += t->undrawn;
	f->limited += t->limited;
	f->wall += t->wall_us;
	f->sound += t->sound_us;
	if (f->n < FR_WORKS) f->work[f->n++] = (float)w;
	return f->wall >= 1e6;
}

static int smaller(const void *a, const void *b)
{
	const float x = *(const float *)a, y = *(const float *)b;

	return (x > y) - (x < y);
}

static bool to(framerate *f, int rate, const char *why)
{
	f->rate = rate;
	f->why = why;
	f->since = f->t;
	f->bad = f->slow = 0;
	f->judged = 0;
	f->room = 0.0;
	return true;
}

static int ones(unsigned v) { int n = 0; for (; v; v &= v - 1) n++; return n; }

static bool judge_60(framerate *f, double speed)
{
	const double own = f->flips * 1e6 / f->sound;
	const bool slow = speed < FR_SLOW_SPEED;
	const bool bad = slow || speed < FR_BAD_SPEED || f->undrawn >= FR_BAD_SHARE * f->flips;

	if (own <= FR_OWN_FPS) return false;
	f->bad = (f->bad << 1 | bad) & ((1u << FR_BAD_OF) - 1);
	f->slow = (f->slow << 1 | slow) & ((1u << FR_SLOW) - 1);
	f->judged++;
	if (ones(f->slow) < FR_SLOW && ones(f->bad) < FR_BAD) return false;
	if (f->climbs >= FR_CLIMBS || f->t - f->climbed < FR_FAIL_S) f->stay = true;
	return to(f, 30, ones(f->slow) >= FR_SLOW ? "too slow at up to 60"
	                                          : "too few pictures at up to 60");
}

static bool judge_30(framerate *f, double speed, double gpu_us)
{
	const double room = FR_ROOM * f->period_us, light = FR_LIGHT * f->period_us;
	double work, gpu;

	if (f->stay || f->climbs >= FR_CLIMBS || !f->n) return false;
	/* A 30 that is the game's own there (a film between two scenes): the
	 * limit left nothing out, and it says nothing of the 60's */
	if (!f->own_wait && !f->limited) return false;
	qsort(f->work, (size_t)f->n, sizeof f->work[0], smaller);
	work = f->work[(int)(f->n * 0.9)];
	gpu = gpu_us / f->turns;
	if (gpu_us < 0 || f->undrawn || speed < 0.97 || work > room || gpu > room) {
		f->room = 0.0;
		return false;
	}
	if (work < light && gpu < light) return false;
	f->room += f->wall / 1e6;
	if (f->room < FR_UP_S) return false;
	f->climbs++;
	f->climbed = f->t;
	return to(f, 60, "room for 60 for a minute");
}

bool framerate_second(framerate *f, double gpu_us)
{
	bool changed = false;

	f->t += f->wall / 1e6;
	if (f->t > f->settle && f->sound > 0)
		changed = f->rate == 60 ? judge_60(f, f->sound / f->wall)
		                        : judge_30(f, f->sound / f->wall, gpu_us);
	second_new(f);
	return changed;
}
