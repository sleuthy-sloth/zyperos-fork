/* SPDX-License-Identifier: GPL-3.0-only */
/* See pace.h. */
#include "pace.h"

#include <stdlib.h>
#include <string.h>

#define SECOND 1000000000ll

static const int STEPS[] = { 60, 30, 20, 15, 10 };
enum { STEPS_N = sizeof STEPS / sizeof *STEPS };

static int down(int fps, int least)
{
	for (int i = 0; i < STEPS_N; i++)
		if (STEPS[i] < fps && STEPS[i] >= least) return STEPS[i];
	return fps;
}

static int up(int fps, int most)
{
	for (int i = STEPS_N - 1; i >= 0; i--)
		if (STEPS[i] > fps && STEPS[i] < most) return STEPS[i];
	return most;
}

void pace_open(pace *p, int most)
{
	memset(p, 0, sizeof *p);
	p->most = p->fps = most;
	p->least = PACE_LEAST;
	p->needs = PACE_CALM_S;
	p->up_at = -1;
}

void pace_most(pace *p, int most)
{
	if (most == p->most) return;
	/* At its most it goes along; held lower, it stays there till it is quiet */
	if (p->fps == p->most || p->fps > most) p->fps = most;
	p->most = most;
}

void pace_least(pace *p, int least) { p->least = least; }

static int order(const void *a, const void *b)
{
	const double x = *(const double *)a, y = *(const double *)b;

	return (x > y) - (x < y);
}

bool pace_took(pace *p, int64_t ns, double ms)
{
	const int was = p->fps;
	bool whole;

	if (!p->n) p->from = ns;
	if (p->n < (int)(sizeof p->took / sizeof *p->took)) p->took[p->n++] = ms;
	whole = ns - p->from >= SECOND;
	/* The first second says what it can before it is over */
	if (!whole && (p->mid > 0 || p->n < PACE_KNOWN)) return false;
	qsort(p->took, (size_t)p->n, sizeof *p->took, order);
	p->mid = p->took[p->n / 2];
	if (p->mid < PACE_NONE) p->mid = PACE_NONE;
	if (!whole) return false;
	p->n = 0;
	if (p->mid > PACE_BUSY_MS) {
		p->calm = 0;
		/* The last step up was too much: the next waits longer */
		if (p->up_at >= 0 && ns - p->up_at < 10 * SECOND && p->needs < PACE_CALM_MOST) p->needs *= 2;
		p->up_at = -1;
		p->fps = down(p->fps, p->least);
	} else if (p->mid >= PACE_CALM_MS) {
		p->calm = 0;
	} else if (p->fps < p->most && ++p->calm >= p->needs) {
		p->calm = 0;
		p->up_at = ns;
		p->fps = up(p->fps, p->most);
	}
	return p->fps != was;
}
