/* SPDX-License-Identifier: GPL-3.0-only */
/* See vidplace.h. */
#include "vidplace.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static void write_place(const char *track, double at, double len, vidplace_put put)
{
	char val[32] = "";

	if (at >= VIDPLACE_EDGE && (len <= 0 || at < len - VIDPLACE_EDGE))
		snprintf(val, sizeof val, "%.1f", at);
	put(track, val);
}

void vidplace_see(vidplace *v, const char *track, bool heard, bool playing, double at,
                  double len, bool now, vidplace_put put)
{
	bool fresh;

	if (!track) {
		v->track[0] = '\0';
		return;
	}
	/* The queue has moved on: the file before, at the second it was left */
	if (v->track[0] && strcmp(v->track, track)) {
		if (v->past) write_place(v->track, v->at, v->len, put);
		v->track[0] = '\0';
	}
	if (!heard) return;
	fresh = strcmp(v->track, track) != 0;
	if (fresh) {
		v->past = false;
		v->wrote = at;
	}
	if (at >= VIDPLACE_EDGE) v->past = true;
	/* Not written before the first minute is past: the row is from the time before */
	if (v->past && (now || fresh || playing != v->playing || fabs(at - v->wrote) >= VIDPLACE_EVERY)) {
		write_place(track, at, len, put);
		v->wrote = at;
	}
	snprintf(v->track, sizeof v->track, "%s", track);
	v->playing = playing;
	v->at = at;
	v->len = len;
}

void vidplace_ended(vidplace *v, const char *track, vidplace_put put)
{
	put(track, "");
	v->track[0] = '\0';
}
