/* SPDX-License-Identifier: GPL-3.0-only */
/* See musicdl.h. */
#include "musicdl.h"

#include "db.h"
#include "i18n.h"
#include "lyrfetch.h"
#include "lyrrun.h"
#include "mp4_screen.h"
#include "mp4art.h"
#include "music_screen.h"
#include "musicseq.h"
#include "platform.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define MUSICDL_OFF_KEY "dl.off.music"

bool musicdl_in(void)
{
	char v[8];

	return !(db_get_str(db_dev(), MUSICDL_OFF_KEY, v, sizeof v, NULL) && !strcmp(v, "1"));
}

void musicdl_set(bool in)
{
	if (in) db_del(db_dev(), MUSICDL_OFF_KEY);
	else db_set_str(db_dev(), MUSICDL_OFF_KEY, "1");
}

/* ---- the run: src/musicseq.h's order, with Album Art's and Get Lyrics' runs as
 * its parts ---- */

static app     *g_app;
static unsigned g_gen;         /* the library the covers' albums are of (g_mp4_gen) */
static int      g_covers_done, g_covers_found;

static int covers_begin(void)
{
	mp4art_job *jobs;
	int n = 0;

	/* Album Art's panel is open over the lane (its turn came while the
	 * panel ran): the panel's run is the one, and a second start would end
	 * it and leave two loops on one run */
	if (mp4_art_panel()) return 0;
	if (!(jobs = calloc((size_t)(g_mp4.nalbums > 0 ? g_mp4.nalbums : 1), sizeof *jobs))) return 0;
	n = mp4_art_jobs(jobs, g_mp4.nalbums);
	if (n > 0 && !mp4art_begin(jobs, n, "/tmp/zyperos-musicbrainz-lane.json")) n = 0;
	free(jobs);
	g_gen = g_mp4_gen;
	g_covers_done = g_covers_found = 0;
	if (n > 0) fprintf(stderr, "downloads: music: %d album%s to ask about\n", n, n == 1 ? "" : "s");
	return n > 0 ? n : 0;
}

static void covers_step(unsigned now_ms, musicseq_step_t *out)
{
	mp4art_status st;

	/* The library was read again behind the run (Rescan Folder, files
	 * copied on): its albums are named by their places in the library
	 * that was, so the covers end here, as far as they got, and the
	 * lyrics, which go by their songs' paths, carry on */
	if (g_mp4_gen != g_gen) {
		mp4art_cancel();
		out->going = false;
		out->done = g_covers_done;
		out->found = g_covers_found;
		return;
	}
	out->going = mp4art_step(now_ms) != 0;
	mp4art_status_get(&st);
	if (st.landed >= 0 && g_app) mp4_art_landed(g_app, st.landed, st.rg);
	out->done = g_covers_done = st.done;
	out->found = g_covers_found = st.found;
	snprintf(out->now, sizeof out->now, "%s", st.now);
	snprintf(out->problem, sizeof out->problem, "%s", st.problem);
}

static void covers_cancel(void)
{
	mp4art_cancel();
}

static int lyrics_begin(void)
{
	const char *base = getenv("ZYPEROS_LRCLIB_URL");
	lyrrun_job *jobs;
	int n = 0;

	/* Get Lyrics' panel is open over the lane: its run is the one, as the
	 * covers' is (covers_begin), and its list of songs asked about stays
	 * open for it */
	if (music_lyrics_panel()) return 0;
	if (!(jobs = music_lyrics_jobs(&n)) || n <= 0 ||
	    !lyrrun_begin(jobs, n, "/tmp/zyperos-lrclib-lane.json", base && base[0] ? base : LF_BASE,
	                  T(S_MUSICLIB_ART_NO_NETWORK), T(S_MP4_LYR_BUSY))) {
		free(jobs);
		music_lyrics_end(false);
		return 0;
	}
	free(jobs);
	fprintf(stderr, "downloads: music: %d song%s to ask about\n", n, n == 1 ? "" : "s");
	return n;
}

static void lyrics_step(unsigned now_ms, musicseq_step_t *out)
{
	lyrrun_status st;

	out->going = lyrrun_step(now_ms) != 0;
	lyrrun_status_get(&st);
	music_lyrics_took(&st);
	out->done = st.done;
	out->found = st.found;
	snprintf(out->now, sizeof out->now, "%s", st.now);
	snprintf(out->problem, sizeof out->problem, "%s", st.problem);
	/* Over by itself: the songs asked about lately are kept, and their
	 * list let go */
	if (!out->going) music_lyrics_end(st.done > 0);
}

static void lyrics_cancel(void)
{
	lyrrun_status st;

	lyrrun_status_get(&st);
	lyrrun_cancel();
	music_lyrics_end(st.done > 0);
}

static const musicseq_part PARTS[MUSICSEQ_PARTS] = {
	{ covers_begin, covers_step, covers_cancel },
	{ lyrics_begin, lyrics_step, lyrics_cancel },
};

bool musicdl_begin(app *a)
{
	g_app = a;
	return musicseq_begin(PARTS);
}

int musicdl_step(unsigned now_ms)
{
	return musicseq_step(now_ms);
}

void musicdl_end(void)
{
	musicdl_status st;

	musicseq_end();
	musicdl_status_get(&st);
	if (st.part) fprintf(stderr, "downloads: music: %d cover%s, %d lyrics\n", st.covers, st.covers == 1 ? "" : "s", st.lyrics);
	/* What it got is no longer to get */
	musicdl_count_again();
}

bool musicdl_running(void)
{
	return musicseq_running();
}

void musicdl_status_get(musicdl_status *st)
{
	musicseq_status q;

	musicseq_status_get(&q);
	memset(st, 0, sizeof *st);
	st->part = q.part;
	st->done = q.done;
	st->n = q.n;
	st->covers = q.found[0];
	st->lyrics = q.found[1];
	snprintf(st->now, sizeof st->now, "%s", q.now);
	snprintf(st->problem, sizeof st->problem, "%s", q.problem);
}

/* ---- the count ---------------------------------------------------------------------- */

static struct {
	lyrrun_job *jobs;        /* the songs that may lack words, their .lrc looked for one by one */
	int n, at;
	int covers, lyrics;
	bool started, known;
} g_cnt;

void musicdl_count_again(void)
{
	free(g_cnt.jobs);
	memset(&g_cnt, 0, sizeof g_cnt);
}

bool musicdl_count_step(unsigned budget_ms)
{
	const unsigned t0 = plat_now_ms();
	struct stat sb;

	if (g_cnt.known) return false;
	/* A run has the lists: counted again when it ends (musicdl_end) */
	if (musicdl_running()) return false;
	if (!g_cnt.started) {
		mp4art_job *aj = calloc((size_t)(g_mp4.nalbums > 0 ? g_mp4.nalbums : 1), sizeof *aj);

		g_cnt.started = true;
		if (aj) g_cnt.covers = mp4_art_jobs(aj, g_mp4.nalbums);
		free(aj);
		g_cnt.jobs = music_lyrics_jobs(&g_cnt.n);
		/* The list of songs asked about lately was only read: let it go */
		music_lyrics_end(false);
		if (!g_cnt.jobs) g_cnt.n = 0;
		return true;
	}
	while (g_cnt.at < g_cnt.n) {
		const lyrrun_job *j = &g_cnt.jobs[g_cnt.at++];

		if (stat(j->lrc, &sb) != 0 || sb.st_size <= 0) g_cnt.lyrics++;
		if (plat_now_ms() - t0 >= budget_ms) return true;
	}
	free(g_cnt.jobs);
	g_cnt.jobs = NULL;
	g_cnt.known = true;
	return false;
}

int musicdl_count(int *covers, int *lyrics, bool *known)
{
	if (covers) *covers = g_cnt.covers;
	if (lyrics) *lyrics = g_cnt.lyrics;
	if (known) *known = g_cnt.known;
	return g_cnt.covers + g_cnt.lyrics;
}
