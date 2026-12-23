/* SPDX-License-Identifier: GPL-3.0-only */
/* Get Lyrics' run (src/lyrrun.h) against a network that answers by script,
 * as check-mp4art's does: words found are written beside the song as its
 * .lrc; a 404 and an instrumental are songs with none, said to the caller
 * and no failure; a song that has its file already is asked about by nobody;
 * requests keep their gap; a 429 is given its time once and stops the run
 * the second time; and three failures in a row stop it as no network. */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../src/lyrrun.h"

static int fails;

#define CHECK(cond, ...) do { \
	if (!(cond)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
	               fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } \
} while (0)

/* What the stub network says, request by request: a status (0: nothing
 * answered), and with 200 a body */
typedef struct { int http; const char *body; } answer;
static answer   g_script[16];
static int      g_nscript, g_at, g_http = 200, g_nurls;
static char     g_path[1024], g_urls[16][600];
static unsigned g_when[16], g_now;

bool net_get_async(const char *url, const char *path, int timeout_s)
{
	(void)timeout_s;
	if (g_nurls < 16) {
		snprintf(g_urls[g_nurls], sizeof g_urls[0], "%s", url);
		g_when[g_nurls++] = g_now;
	}
	snprintf(g_path, sizeof g_path, "%s", path);
	return true;
}

int net_async_poll(void)
{
	answer a = g_at < g_nscript ? g_script[g_at] : (answer){ 0, NULL };
	FILE *f;

	g_at++;
	g_http = a.http;
	if (a.http != 200) return -1;
	if ((f = fopen(g_path, "wb"))) { fputs(a.body ? a.body : "", f); fclose(f); }
	return 1;
}

int net_async_http(void) { return g_http; }
void net_async_abort(void) { }

static char g_dir[200];

static void job(lyrrun_job *j, const char *name)
{
	memset(j, 0, sizeof *j);
	snprintf(j->song, sizeof j->song, "Music/A/B/%s.mp3", name);
	snprintf(j->title, sizeof j->title, "%s", name);
	snprintf(j->artist, sizeof j->artist, "Low Tide");
	snprintf(j->album, sizeof j->album, "First Light");
	j->seconds = 236;
	snprintf(j->lrc, sizeof j->lrc, "%s/%s.lrc", g_dir, name);
	remove(j->lrc);
}

static void script(const answer *a, int n)
{
	memcpy(g_script, a, sizeof *a * (size_t)n);
	g_nscript = n;
	g_at = g_nurls = 0;
}

/* The run to its end on a clock that goes on `step` ms a pass; the songs it
 * said have no words, joined with a comma */
static void run(lyrrun_status *st, unsigned step, char *none, size_t nn)
{
	int guard = 0;

	none[0] = '\0';
	for (;;) {
		int going = lyrrun_step(g_now);

		lyrrun_status_get(st);
		if (st->none[0]) { strncat(none, st->none, nn - strlen(none) - 1); strncat(none, ",", nn - strlen(none) - 1); }
		if (!going || ++guard > 100000) break;
		g_now += step;
	}
}

static bool file_has(const char *path, const char *want)
{
	char text[400] = "";
	FILE *f = fopen(path, "rb");
	size_t n;

	if (!f) return false;
	n = fread(text, 1, sizeof text - 1, f);
	text[n] = '\0';
	fclose(f);
	return !strcmp(text, want);
}

int main(void)
{
	static const char SYNCED[] = "{\"instrumental\":false,\"plainLyrics\":\"Kettle on\\n\",\"syncedLyrics\":\"[00:08.00] Kettle on\"}";
	static const char PLAIN[] = "{\"instrumental\":false,\"plainLyrics\":\"Map is folded\\n\",\"syncedLyrics\":null}";
	static const char INSTR[] = "{\"instrumental\":true,\"plainLyrics\":null,\"syncedLyrics\":null}";
	lyrrun_job j[5];
	lyrrun_status st;
	char reply[260], cmd[300], none[600];
	FILE *f;

	snprintf(g_dir, sizeof g_dir, "/tmp/zyperos-lyrrun-check-%ld", (long)getpid());
	snprintf(cmd, sizeof cmd, "mkdir -p '%s'", g_dir);
	if (system(cmd)) return 2;
	snprintf(reply, sizeof reply, "%s/reply.json", g_dir);

	/* Five songs: found with times, found plain, not in LRCLIB, an
	 * instrumental, and one that has its file already */
	job(&j[0], "First Light"); job(&j[1], "Open Road"); job(&j[2], "Home Again"); job(&j[3], "Seedling"); job(&j[4], "Salt Air");
	if ((f = fopen(j[4].lrc, "wb"))) { fputs("[00:01.00] Mine\n", f); fclose(f); }
	script((answer[]){ { 200, SYNCED }, { 200, PLAIN }, { 404, NULL }, { 200, INSTR } }, 4);
	g_now = 1000;
	CHECK(lyrrun_begin(j, 5, reply, "http://lrclib.test/api/get", "no network", "busy"), "a run of five did not begin");
	run(&st, 50, none, sizeof none);
	CHECK(st.done == 5 && st.n == 5 && st.found == 2 && st.missing == 2 && st.failed == 0 && st.had == 1 && !st.problem[0],
	      "five songs: %d done, %d found, %d missing, %d failed, %d had, '%s'", st.done, st.found, st.missing, st.failed, st.had, st.problem);
	CHECK(file_has(j[0].lrc, "[00:08.00] Kettle on\n"), "the synced words were not written as the song's .lrc");
	CHECK(file_has(j[1].lrc, "Map is folded\n"), "the plain words were not written");
	CHECK(access(j[2].lrc, F_OK) != 0 && access(j[3].lrc, F_OK) != 0, "a song with no words got a file");
	CHECK(file_has(j[4].lrc, "[00:01.00] Mine\n"), "a song's own file was written over");
	CHECK(!strcmp(none, "Music/A/B/Home Again.mp3,Music/A/B/Seedling.mp3,"), "the songs with no words, said once each: %s", none);
	CHECK(g_nurls == 4, "%d requests for four songs to ask about", g_nurls);
	CHECK(strstr(g_urls[0], "http://lrclib.test/api/get?track_name=First%20Light&artist_name=Low%20Tide&album_name=First%20Light&duration=236"),
	      "the first request: %s", g_urls[0]);
	CHECK(g_when[1] - g_when[0] >= LR_GAP_MS && g_when[2] - g_when[1] >= LR_GAP_MS && g_when[3] - g_when[2] >= LR_GAP_MS,
	      "requests closer than their gap: %u %u %u", g_when[1] - g_when[0], g_when[2] - g_when[1], g_when[3] - g_when[2]);
	CHECK(access(reply, F_OK) != 0, "a reply was left behind");

	/* Asked to slow down once: given its time, then the same song again */
	job(&j[0], "First Light"); job(&j[1], "Open Road");
	script((answer[]){ { 429, NULL }, { 200, SYNCED }, { 200, PLAIN } }, 3);
	CHECK(lyrrun_begin(j, 2, reply, "http://lrclib.test/api/get", "no network", "busy"), "begin");
	run(&st, 500, none, sizeof none);
	CHECK(st.found == 2 && st.failed == 0 && !st.problem[0] && g_nurls == 3, "a 429 once: %d found, %d requests, '%s'", st.found, g_nurls, st.problem);
	CHECK(g_when[1] - g_when[0] >= LR_BUSY_MS, "asked again %u ms after a 429", g_when[1] - g_when[0]);
	/* ...twice for one song: the run stops and says so */
	job(&j[0], "First Light"); job(&j[1], "Open Road");
	script((answer[]){ { 429, NULL }, { 429, NULL }, { 200, PLAIN } }, 3);
	CHECK(lyrrun_begin(j, 2, reply, "http://lrclib.test/api/get", "no network", "busy"), "begin");
	run(&st, 500, none, sizeof none);
	CHECK(!strcmp(st.problem, "busy") && st.found == 0 && g_nurls == 2, "a 429 twice: '%s', %d requests", st.problem, g_nurls);

	/* Three with no answer in a row: the network has gone */
	job(&j[0], "A"); job(&j[1], "B"); job(&j[2], "C"); job(&j[3], "D");
	script((answer[]){ { 0, NULL }, { 500, NULL }, { 0, NULL }, { 200, SYNCED } }, 4);
	CHECK(lyrrun_begin(j, 4, reply, "http://lrclib.test/api/get", "no network", "busy"), "begin");
	run(&st, 500, none, sizeof none);
	CHECK(!strcmp(st.problem, "no network") && st.failed == 3 && st.done == 3 && g_nurls == 3 && !none[0],
	      "three failures: '%s', %d failed, %d requests", st.problem, st.failed, g_nurls);
	/* A failure between answers is one failure, and the run goes on */
	job(&j[0], "A"); job(&j[1], "B"); job(&j[2], "C");
	script((answer[]){ { 0, NULL }, { 404, NULL }, { 200, SYNCED } }, 3);
	CHECK(lyrrun_begin(j, 3, reply, "http://lrclib.test/api/get", "no network", "busy"), "begin");
	run(&st, 500, none, sizeof none);
	CHECK(!st.problem[0] && st.failed == 1 && st.missing == 1 && st.found == 1, "one failure in three: %d %d %d", st.failed, st.missing, st.found);
	/* A song with no artist is asked about by nobody */
	job(&j[0], "A");
	j[0].artist[0] = '\0';
	script((answer[]){ { 200, SYNCED } }, 1);
	CHECK(lyrrun_begin(j, 1, reply, "http://lrclib.test/api/get", "no network", "busy"), "begin");
	run(&st, 500, none, sizeof none);
	CHECK(g_nurls == 0 && st.missing == 1 && st.done == 1, "a song with no artist: %d requests", g_nurls);
	CHECK(!lyrrun_begin(j, 0, reply, "x", "", ""), "a run of no songs began");
	lyrrun_cancel();

	snprintf(cmd, sizeof cmd, "rm -rf '%s'", g_dir);
	if (system(cmd)) return 2;
	if (fails) { fprintf(stderr, "lyrrun-check: %d failed\n", fails); return 1; }
	printf("lyrrun-check: words written as the song's .lrc, a 404 and an instrumental said and no failure, a song's own "
	       "file left alone, the gap kept, a 429 waited for once, three failures stop the run\n");
	return 0;
}
