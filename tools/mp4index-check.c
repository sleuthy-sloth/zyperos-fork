/* SPDX-License-Identifier: GPL-3.0-only */
/* The music index (src/mp4index.h): the file the daemon writes and the
 * launcher loads. Songs written are the songs read back, every field, with
 * the characters a name can carry; a path is found and one not there is not;
 * a file cut short, a foreign one and a bad line are no index; and the
 * numbers a tag gives ("3/12", "2021-03-05") are read as MP4 shows them. */
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../src/mp4index.h"

static int fails;

#define CHECK(cond, ...) do { \
	if (!(cond)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
	               fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } \
} while (0)

static char g_dir[256], g_file[300];

static void put(const char *text)
{
	FILE *f = fopen(g_file, "wb");

	if (!f) { perror(g_file); exit(2); }
	fputs(text, f);
	fclose(f);
}

static void round_trip(void)
{
	mi_song in[3] = {
		{ "Music/Low Tide/First Light/01 First Light.mp3", 5120000, 1766400000, 236000, 1, 1, 2021,
		  MI_LYRICS_TAG, "First Light", "Low Tide", "Low Tide", "First Light", "Indie" },
		{ "Music/Odd\tNames/A \\ B/02 Line\nBreak.flac", 1, 2, 0, 0, 0, 0, MI_LYRICS_NONE,
		  "Tab\there", "Back\\slash", "", "Return\rhere", "" },
		{ "Music/Sábado Azul/Maré Alta/03 Janela Aberta.ogg", 99, 100, 1500, 3, 0, 1999, MI_LYRICS_NONE,
		  "Janela Aberta", "Sábado Azul", "", "Maré Alta", "MPB" },
	};
	mi_index ix;
	const mi_song *g;
	int i;

	CHECK(mi_write(g_file, in, 3), "three songs were not written");
	CHECK(mi_load(g_file, &ix), "the file written is no index");
	CHECK(ix.n == 3, "%d songs read back", ix.n);
	for (i = 0; i < 3 && i < ix.n; i++) {
		g = &ix.songs[i];
		CHECK(!strcmp(g->path, in[i].path) && g->size == in[i].size && g->mtime == in[i].mtime &&
		      g->ms == in[i].ms && g->track == in[i].track && g->disc == in[i].disc &&
		      g->year == in[i].year && g->lyrics == in[i].lyrics && !strcmp(g->title, in[i].title) &&
		      !strcmp(g->artist, in[i].artist) && !strcmp(g->album_artist, in[i].album_artist) &&
		      !strcmp(g->album, in[i].album) && !strcmp(g->genre, in[i].genre),
		      "song %d came back changed: %s", i, g->path);
	}
	g = mi_find(&ix, in[1].path);
	CHECK(g && !strcmp(g->title, "Tab\there"), "the song with a tab in its path is not found");
	CHECK(mi_find(&ix, in[2].path) == &ix.songs[2], "the third song is not found at its place");
	CHECK(!mi_find(&ix, "Music/Nobody/Nothing/01.mp3"), "a song that is not there was found");
	CHECK(!mi_find(&ix, ""), "the empty path was found");
	mi_free(&ix);
	CHECK(!mi_find(&ix, in[0].path), "a freed index still finds");

	/* None at all is an index too: an empty Music folder's */
	CHECK(mi_write(g_file, in, 0) && mi_load(g_file, &ix) && ix.n == 0, "an index of no songs");
	CHECK(!mi_find(&ix, in[0].path), "an empty index found a song");
	mi_free(&ix);
}

/* A damaged file can say any length, number or year. The reader refuses a
 * file with one out of its range, so the writer must never write one: it
 * is written as not known, and the other songs keep their index */
static void impossible_numbers(void)
{
	mi_song in[3] = {
		{ "Music/A/B/01 Negative.m4a", -5, -7, -1, -3, -1, -2021, -1, "Negative", "A", "A", "B", "" },
		{ "Music/A/B/02 Huge.mp3", 10, 20, INT_MAX, INT_MAX, MI_NO_MAX + 1, MI_YEAR_MAX + 1, MI_LYRICS_TAG + 1,
		  "Huge", "A", "A", "B", "" },
		{ "Music/A/B/03 Most.mp3", 10, 20, MI_MS_MAX, MI_NO_MAX, MI_NO_MAX, MI_YEAR_MAX, MI_LYRICS_TAG,
		  "Most", "A", "A", "B", "" },
	};
	mi_index ix;
	int i;

	CHECK(mi_write(g_file, in, 3), "songs with impossible numbers were not written");
	CHECK(mi_load(g_file, &ix), "one song with an impossible number made the file no index");
	CHECK(ix.n == 3, "%d songs read back of three with impossible numbers", ix.n);
	for (i = 0; i < 2 && i < ix.n; i++) {
		const mi_song *g = &ix.songs[i];

		CHECK(!g->ms && !g->track && !g->disc && !g->year && !g->lyrics && g->size >= 0 && g->mtime >= 0,
		      "song %d kept a number the reader refuses: %d ms, track %d, disc %d, year %d", i, g->ms, g->track,
		      g->disc, g->year);
		CHECK(!strcmp(g->title, in[i].title), "song %d lost its title with its numbers", i);
	}
	if (ix.n == 3) {
		const mi_song *g = &ix.songs[2];

		CHECK(g->ms == MI_MS_MAX && g->track == MI_NO_MAX && g->disc == MI_NO_MAX && g->year == MI_YEAR_MAX &&
		      g->lyrics == MI_LYRICS_TAG, "the largest numbers the reader takes did not come back");
	}
	mi_free(&ix);
}

static void many(void)
{
	enum { N = 10000 };
	mi_song *in = calloc(N, sizeof *in);
	char (*path)[64] = calloc(N, sizeof *path);
	mi_index ix;
	int i, lost = 0;

	if (!in || !path) { fprintf(stderr, "no memory\n"); exit(2); }
	for (i = 0; i < N; i++) {
		snprintf(path[i], sizeof path[i], "Music/Artist %d/Album %d/%02d Song.mp3", i / 100, i / 10, i % 10 + 1);
		in[i] = (mi_song){ path[i], i, i * 2, 180000 + i, i % 10 + 1, 1, 2000 + i % 25, 0, "Song", "Artist",
		                   "", "Album", "" };
	}
	CHECK(mi_write(g_file, in, N) && mi_load(g_file, &ix), "ten thousand songs");
	CHECK(ix.n == N, "%d of ten thousand read back", ix.n);
	for (i = 0; i < N && ix.n == N; i++) {
		const mi_song *g = mi_find(&ix, path[i]);

		if (!g || g->size != i || g->ms != 180000 + i) lost++;
	}
	CHECK(!lost, "%d of ten thousand not found by their paths", lost);
	mi_free(&ix);
	free(in);
	free(path);
}

static void not_an_index(void)
{
	static const char *const BAD[] = {
		"",                                                             /* empty */
		"ZyperOS music index 2\n",                                      /* another version's */
		"ZyperOS saved library 3\n",                                    /* another file */
		"ZyperOS music index 1",                                        /* no line end */
		"ZyperOS music index 1\nsong\tMusic/a.mp3\t1\t2\t3\t1\t1\t2000\t0\tT\tA\t\tAl\tG",   /* cut short */
		"ZyperOS music index 1\nsong\tMusic/a.mp3\t1\t2\t3\t1\t1\t2000\t0\tT\tA\t\tAl\n",    /* a field short */
		"ZyperOS music index 1\nsong\tMusic/a.mp3\t1\t2\t3\t1\t1\t2000\t0\tT\tA\t\tAl\tG\tX\n", /* one too many */
		"ZyperOS music index 1\nsong\tMusic/a.mp3\tx\t2\t3\t1\t1\t2000\t0\tT\tA\t\tAl\tG\n", /* not a number */
		"ZyperOS music index 1\nsong\tMusic/a.mp3\t1\t2\t3\t1\t1\t2000\t9\tT\tA\t\tAl\tG\n", /* no such lyrics */
		"ZyperOS music index 1\nsong\tMusic/a.mp3\t1\t2\t3\t1\t1\t2000\t0\tT\\q\tA\t\tAl\tG\n", /* bad escape */
		"ZyperOS music index 1\nsong\t\t1\t2\t3\t1\t1\t2000\t0\tT\tA\t\tAl\tG\n",            /* no path */
		"ZyperOS music index 1\ngame\tMusic/a.mp3\t1\t2\t3\t1\t1\t2000\t0\tT\tA\t\tAl\tG\n", /* not a song */
	};
	mi_index ix;
	size_t i;

	for (i = 0; i < sizeof BAD / sizeof BAD[0]; i++) {
		put(BAD[i]);
		CHECK(!mi_load(g_file, &ix), "bad file %zu was taken for an index", i);
		CHECK(!ix.n && !ix.songs && !ix.buf, "bad file %zu left something behind", i);
	}
	CHECK(!mi_load("/nonexistent/zyperos/index.tsv", &ix), "a file that is not there is an index");
	put("ZyperOS music index 1\nsong\tMusic/a.mp3\t1\t2\t3\t1\t1\t2000\t0\tT\tA\t\tAl\tG\n");
	CHECK(mi_load(g_file, &ix) && ix.n == 1 && !ix.songs[0].album_artist[0], "the good line of the bad ones");
	mi_free(&ix);
}

static void numbers(void)
{
	CHECK(mi_number("3") == 3 && mi_number("03") == 3 && mi_number("3/12") == 3 && mi_number(" 7") == 7,
	      "a track's number");
	CHECK(mi_number("") == 0 && mi_number(NULL) == 0 && mi_number("A1") == 0 && mi_number("/12") == 0,
	      "no number");
	CHECK(mi_year("2021") == 2021 && mi_year("2021-03-05") == 2021 && mi_year("05/03/2021") == 2021 &&
	      mi_year("1999-12-31T23:59:59Z") == 1999, "a date's year");
	CHECK(mi_year("") == 0 && mi_year(NULL) == 0 && mi_year("21") == 0 && mi_year("20211") == 0 &&
	      mi_year("0000") == 0 && mi_year("3021") == 0 && mi_year("May") == 0, "no year");
	CHECK(mi_year("12345 2020") == 2020, "the year after a longer number");
}

int main(void)
{
	snprintf(g_dir, sizeof g_dir, "/tmp/zyperos-mp4index-check-%ld", (long)getpid());
	snprintf(g_file, sizeof g_file, "%s/index.tsv", g_dir);
	{ char cmd[300]; snprintf(cmd, sizeof cmd, "mkdir -p '%s'", g_dir); if (system(cmd)) return 2; }
	round_trip();
	impossible_numbers();
	many();
	not_an_index();
	numbers();
	{ char cmd[300]; snprintf(cmd, sizeof cmd, "rm -rf '%s'", g_dir); if (system(cmd)) return 2; }
	if (fails) { fprintf(stderr, "mp4index-check: %d failed\n", fails); return 1; }
	printf("mp4index-check: songs written are the songs read, ten thousand found by their paths, "
	       "a cut, foreign or bad file is no index, a tag's number and a date's year\n");
	return 0;
}
