/* SPDX-License-Identifier: GPL-3.0-only */
/* See mp4sleep.h. */
#include "mp4sleep.h"

int slp_minutes(slp_kind k)
{
	return k == SLP_15 ? 15 : k == SLP_30 ? 30 : k == SLP_60 ? 60 : 0;
}

void slp_set(slp_timer *s, slp_kind k, unsigned now_ms)
{
	s->kind = k >= 0 && k < SLP_KINDS ? k : SLP_OFF;
	s->until_ms = now_ms + (unsigned)slp_minutes(s->kind) * 60000u;
}

bool slp_due(slp_timer *s, unsigned now_ms, bool playing, double at_s, double len_s)
{
	if (s->kind == SLP_OFF) return false;
	if (s->kind == SLP_SONG) {
		if (!playing || len_s <= 0 || len_s - at_s > SLP_TAIL_S) return false;
		s->kind = SLP_OFF;
		return true;
	}
	/* A difference, so the clock may wrap */
	if ((int)(now_ms - s->until_ms) < 0) return false;
	s->kind = SLP_OFF;
	return playing;
}

int slp_left_min(const slp_timer *s, unsigned now_ms)
{
	int left;

	if (!slp_minutes(s->kind)) return 0;
	left = (int)(s->until_ms - now_ms);
	return left <= 0 ? 0 : (left + 59999) / 60000;
}
