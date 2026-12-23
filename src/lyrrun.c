/* SPDX-License-Identifier: GPL-3.0-only */
/* See lyrrun.h. */
#include "lyrrun.h"

#include "atomic.h"
#include "fileio.h"
#include "lyrfetch.h"
#include "net.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

enum { S_NEXT, S_ASK, S_DONE };

static lyrrun_job   *g_jobs;
static int           g_n, g_i, g_state = S_DONE, g_fails, g_busy;
static bool          g_asked;
static unsigned      g_last_ms, g_until;
static char          g_reply[LIB_PATH], g_base[160], g_no_network[96], g_busy_text[96];
static lyrrun_status g_st;

static void finish(void)
{
	free(g_jobs);
	g_jobs = NULL;
	g_state = S_DONE;
}

bool lyrrun_begin(const lyrrun_job *jobs, int n, const char *reply, const char *base,
                  const char *no_network, const char *busy)
{
	lyrrun_cancel();
	memset(&g_st, 0, sizeof g_st);
	if (n <= 0) return false;
	g_jobs = malloc(sizeof *g_jobs * (size_t)n);
	if (!g_jobs) return false;
	memcpy(g_jobs, jobs, sizeof *g_jobs * (size_t)n);
	g_n = g_st.n = n;
	g_i = g_fails = g_busy = 0;
	g_asked = false;
	g_until = 0;
	g_state = S_NEXT;
	snprintf(g_reply, sizeof g_reply, "%s", reply);
	snprintf(g_base, sizeof g_base, "%s", base);
	snprintf(g_no_network, sizeof g_no_network, "%s", no_network);
	snprintf(g_busy_text, sizeof g_busy_text, "%s", busy);
	return true;
}

/* On to the next song, counting this one as `outcome` said */
static void next(int *outcome)
{
	if (outcome) (*outcome)++;
	g_fails = outcome == &g_st.failed ? g_fails + 1 : 0;
	g_i++;
	g_st.done = g_i;
	g_busy = 0;
	g_state = S_NEXT;
	if (g_fails >= 3) {
		snprintf(g_st.problem, sizeof g_st.problem, "%s", g_no_network);
		finish();
	}
}

/* The words into the song's .lrc, whole or not at all */
static bool keep(const char *file, const char *words)
{
	FILE *f = atomic_open(file, 0644);
	size_t len = strlen(words);

	if (!f) return false;
	if (fwrite(words, 1, len, f) != len) { atomic_abort(f, file); return false; }
	if (len && words[len - 1] != '\n') fputc('\n', f);
	return atomic_commit(f, file);
}

int lyrrun_step(unsigned now)
{
	lyrrun_job *j;
	char url[2400], *body, *words;
	struct stat st;
	size_t len;
	lf_kind kind;
	int r, http;

	g_st.none[0] = '\0';
	g_st.landed = false;
	if (g_state == S_DONE) return 0;
	if (g_i >= g_n) { finish(); return 0; }
	j = &g_jobs[g_i];
	snprintf(g_st.now, sizeof g_st.now, "%s - %s", j->title, j->artist);
	switch (g_state) {
	case S_NEXT:
		/* Its words came since the run was listed (copied on, or got by
		 * an earlier run that was stopped): nothing to ask */
		if (stat(j->lrc, &st) == 0 && st.st_size > 0) { next(&g_st.had); return g_state != S_DONE; }
		if (g_asked && (int)(now - g_last_ms) < LR_GAP_MS) return 1;
		if (g_until && (int)(now - g_until) < 0) return 1;
		g_until = 0;
		if (!lf_url(g_base, j->title, j->artist, j->album, j->seconds, url, sizeof url)) {
			next(&g_st.missing);
			return g_state != S_DONE;
		}
		if (!net_get_async(url, g_reply, 20)) { next(&g_st.failed); return g_state != S_DONE; }
		g_last_ms = now;
		g_asked = true;
		g_state = S_ASK;
		return 1;
	case S_ASK:
		if ((r = net_async_poll()) == 0) return 1;
		if (r < 0) {
			http = net_async_http();
			if (http == 404) {
				/* LRCLIB does not have the song: no failure, and remembered */
				snprintf(g_st.none, sizeof g_st.none, "%s", j->song);
				next(&g_st.missing);
				return g_state != S_DONE;
			}
			if (http == 429) {
				/* Asked to slow down: given time once, then the run stops
				 * and says so, rather than ask on against its word */
				if (!g_busy) {
					g_busy = 1;
					g_until = now + LR_BUSY_MS;
					g_state = S_NEXT;
					return 1;
				}
				snprintf(g_st.problem, sizeof g_st.problem, "%s", g_busy_text);
				finish();
				return 0;
			}
			next(&g_st.failed);
			return g_state != S_DONE;
		}
		body = file_read(g_reply, 1024L * 1024 + 1, &len);
		remove(g_reply);
		if (!body) { next(&g_st.failed); return g_state != S_DONE; }
		kind = lf_words(body, len, &words);
		free(body);
		if (kind == LF_SYNCED || kind == LF_PLAIN) {
			if (keep(j->lrc, words)) { g_st.landed = true; next(&g_st.found); }
			else next(&g_st.failed);
			free(words);
		} else {
			snprintf(g_st.none, sizeof g_st.none, "%s", j->song);
			next(&g_st.missing);
		}
		return g_state != S_DONE;
	}
	return 1;
}

void lyrrun_status_get(lyrrun_status *st)
{
	*st = g_st;
}

void lyrrun_cancel(void)
{
	if (g_state == S_ASK) net_async_abort();
	if (g_reply[0]) remove(g_reply);
	finish();
}
