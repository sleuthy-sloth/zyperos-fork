/* SPDX-License-Identifier: GPL-3.0-only */
/* See ear.h. */
#include "ear.h"

#include <string.h>

void ear_start(ear *e, unsigned ring)
{
	memset(e, 0, sizeof *e);
	/* The end of the ring is where the kernel writes its silence */
	e->ahead = ring - ring / 4 < EAR_AHEAD ? ring - ring / 4 : EAR_AHEAD;
}

int ear_turn(ear *e, const ear_codec *c, int64_t *from, int16_t *out, int64_t *at)
{
	int16_t now[2 * EAR_AHEAD];
	const int64_t p = c->at(c->me);
	int64_t lo, end, q;
	int n;

	if (p < 0 || (e->on && p < e->last)) return -1;
	end = p + e->ahead;
	c->copy(c->me, p, now, e->ahead);
	/* It went on as the ring was read: what it reached meanwhile may be
	 * silence already, and the turn before has it */
	q = c->at(c->me);
	if (q < p) return -1;
	e->last = q;
	*at = lo = q;
	if (!e->on) {
		e->on = true;
		e->read = e->given = q;
	}
	/* A turn too late: what nobody read in time is silence */
	if (lo > e->read) {
		e->missed += lo - e->read;
		for (int64_t i = e->read; i < lo && i < e->read + (int64_t)EAR_KEEP; i++)
			memset(e->kept + 2 * (i % EAR_KEEP), 0, 4);
	}
	/* Later than all that is kept: the hole is the caller's, by `from` */
	if (lo - e->given > (int64_t)EAR_KEEP) e->given = lo - (int64_t)EAR_KEEP;
	*from = e->given;
	n = lo > e->given ? (int)(lo - e->given) : 0;
	for (int i = 0; i < n; i++) memcpy(out + 2 * i, e->kept + 2 * ((e->given + i) % EAR_KEEP), 4);
	e->given += n;
	/* Only now what is ahead: it lies where the oldest of those were */
	for (int64_t i = lo; i < end; i++) memcpy(e->kept + 2 * (i % EAR_KEEP), now + 2 * (i - p), 4);
	if (end > e->read) e->read = end;
	if (lo > e->read) e->read = lo;
	return n;
}

int64_t ear_clock_at(const ear_clock *c, int64_t ns, unsigned rate)
{
	return c->on ? (int64_t)(c->at + (double)(ns - c->ns) * rate / 1e9) : 0;
}

void ear_clock_said(ear_clock *c, int64_t ns, int64_t at, unsigned rate)
{
	const double was = c->at + (double)(ns - c->ns) * rate / 1e9, off = (double)at - was;

	/* A quarter of a millisecond a second is more than any two clocks drift
	 * apart; a second's difference is another start */
	if (!c->on || off > rate || off < -(double)rate) c->at = (double)at;
	else if (off > 0) c->at = was + off;
	else c->at = was - (double)(ns - c->ns) * rate / 1e9 * 0.00025;
	c->ns = ns;
	c->on = true;
}
