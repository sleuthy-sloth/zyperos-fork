/* SPDX-License-Identifier: GPL-3.0-only */
/* MP4's record of what was played (src/mp4plays.h): a song started is
 * counted and dated; the record saved is the record loaded; the songs last
 * started come newest first and the songs started most come the most first,
 * a tie to the one started last; a file cut short keeps its whole lines and
 * a foreign one is no record. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../src/mp4plays.h"

static int fails;

#define CHECK(cond, ...) do { \
	if (!(cond)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
	               fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } \
} while (0)

int main(void)
{
	char file[128];
	mp_plays p = { 0 }, q;
	int out[8], n;
	FILE *f;

	snprintf(file, sizeof file, "/tmp/zyperos-mp4plays-check-%ld.tsv", (long)getpid());
	CHECK(!mp_load(file, &q) && q.n == 0, "a record that is not there was loaded");
	CHECK(mp_bump(&p, "Music/A/one.mp3", 100) && mp_bump(&p, "Music/B/two words.mp3", 200) &&
	      mp_bump(&p, "Music/A/one.mp3", 300) && mp_bump(&p, "Music/C/tr\xc3\xaas.mp3", 250) && p.n == 3,
	      "three songs started: %d in the record", p.n);
	CHECK(p.plays[0].count == 2 && p.plays[0].last == 300, "the song started twice: %d times, last %lld", p.plays[0].count, p.plays[0].last);
	CHECK(!mp_bump(&p, "", 1) && !mp_bump(&p, NULL, 1) && !mp_bump(&p, "Music/a\nb.mp3", 1) && p.n == 3, "no song was counted");
	n = mp_recent(&p, out, 8);
	CHECK(n == 3 && out[0] == 0 && out[1] == 2 && out[2] == 1, "the last started, newest first: %d %d %d", out[0], out[1], out[2]);
	n = mp_most(&p, out, 8);
	CHECK(n == 3 && out[0] == 0 && out[1] == 2 && out[2] == 1, "the most started, a tie to the last: %d %d %d", out[0], out[1], out[2]);
	CHECK(mp_recent(&p, out, 2) == 2 && mp_most(&p, out, 0) == 0, "no more than asked for");
	CHECK(mp_save(file, &p) && mp_load(file, &q) && q.n == 3, "the record saved is not the record loaded");
	if (q.n == 3)
		CHECK(!strcmp(q.plays[1].song, "Music/B/two words.mp3") && q.plays[0].count == 2 && q.plays[2].last == 250,
		      "a line came back changed");
	mp_free(&q);
	/* Cut short: its whole lines stand, the cut one does not */
	f = fopen(file, "wb");
	if (f) { fputs("ZyperOS music plays 1\nplay\t3\t50\tMusic/A/one.mp3\nplay\t1\t60\tMusic/B/tw", f); fclose(f); }
	CHECK(mp_load(file, &q) && q.n == 1 && q.plays[0].count == 3, "a file cut short: %d lines", q.n);
	mp_free(&q);
	f = fopen(file, "wb");
	if (f) { fputs("ZyperOS music index 1\nplay\t3\t50\tMusic/A/one.mp3\n", f); fclose(f); }
	CHECK(!mp_load(file, &q) && q.n == 0, "another file was taken for the record");
	f = fopen(file, "wb");
	if (f) { fputs("ZyperOS music plays 1\nplay\tx\t50\tMusic/A/one.mp3\nplay\t0\t5\tMusic/z.mp3\nplay\t2\t70\t\nplay\t2\t70\tMusic/ok.mp3\n", f); fclose(f); }
	CHECK(mp_load(file, &q) && q.n == 1 && !strcmp(q.plays[0].song, "Music/ok.mp3"), "bad lines are passed over: %d kept", q.n);
	mp_free(&q);
	/* A song on two lines is in the record once */
	f = fopen(file, "wb");
	if (f) { fputs("ZyperOS music plays 1\nplay\t2\t70\tMusic/a.mp3\nplay\t3\t90\tMusic/a.mp3\nplay\t1\t80\tMusic/b.mp3\n", f); fclose(f); }
	CHECK(mp_load(file, &q) && q.n == 2 && q.plays[0].count == 5 && q.plays[0].last == 90, "a song on two lines: %d in the record", q.n);
	mp_free(&q);
	mp_free(&p);
	unlink(file);
	if (fails) { fprintf(stderr, "mp4plays-check: %d failed\n", fails); return 1; }
	printf("mp4plays-check: a song started is counted and dated, saved and loaded, newest first and most first, "
	       "a cut file's whole lines, a foreign file no record\n");
	return 0;
}
