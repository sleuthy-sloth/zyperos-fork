/* SPDX-License-Identifier: GPL-3.0-only */
/* See musicseq.h. */
#include "musicseq.h"

#include <stdio.h>
#include <string.h>

static const musicseq_part *g_parts;
static int                  g_at = -1;     /* the part that runs; -1 none */
static int                  g_before;      /* asked about by the parts that are over */
static int                  g_count;       /* how many the part that runs asks about */
static musicseq_status      g_st;

/* The next part that has something to ask about, from `from`: false when
 * none has */
static bool next_part(int from)
{
	int k;

	for (k = from; k < MUSICSEQ_PARTS; k++) {
		int n = g_parts[k].begin();

		if (n <= 0) continue;
		g_at = k;
		g_count = n;
		g_st.part = k + 1;
		g_st.n = g_before + n;
		return true;
	}
	g_at = -1;
	g_st.part = MUSICSEQ_PARTS + 1;
	return false;
}

bool musicseq_begin(const musicseq_part parts[MUSICSEQ_PARTS])
{
	if (g_at >= 0) return false;
	g_parts = parts;
	g_before = 0;
	memset(&g_st, 0, sizeof g_st);
	return next_part(0);
}

int musicseq_step(unsigned now_ms)
{
	musicseq_step_t s;

	if (g_at < 0) return 0;
	memset(&s, 0, sizeof s);
	g_parts[g_at].step(now_ms, &s);
	g_st.found[g_at] = s.found;
	g_st.done = g_before + s.done;
	snprintf(g_st.now, sizeof g_st.now, "%s", s.now);
	if (s.going) return 1;
	if (s.problem[0]) {
		snprintf(g_st.problem, sizeof g_st.problem, "%s", s.problem);
		g_at = -1;
		g_st.part = MUSICSEQ_PARTS + 1;
		return 0;
	}
	/* Over by itself: every one of its count asked about, and the next */
	g_before += g_count;
	g_st.done = g_before;
	return next_part(g_at + 1) ? 1 : 0;
}

void musicseq_end(void)
{
	if (g_at >= 0) g_parts[g_at].cancel();
	g_at = -1;
	if (g_st.part) g_st.part = MUSICSEQ_PARTS + 1;
}

bool musicseq_running(void)
{
	return g_at >= 0;
}

void musicseq_status_get(musicseq_status *st)
{
	*st = g_st;
}
