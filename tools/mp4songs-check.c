/* SPDX-License-Identifier: GPL-3.0-only */
/* MP4's music as its pages browse it (src/mp4songs.h): a library of folders
 * and an index of tags make the songs, the artists and each album's playing
 * order. A card with no index browses by its folders' names; the tags give
 * titles, numbers, lengths and years; an album is by what its songs agree
 * on; Singles' songs are each by their own artist; books and videos are left
 * out; and the letter a name is filed under. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../src/mp4songs.h"

static int fails;

#define CHECK(cond, ...) do { \
	if (!(cond)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
	               fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } \
} while (0)

/* The card: two artists' folders, a flat folder, Singles, and a book */
static ml_track T[] = {
	{ "First Light", "Music/Low Tide/First Light/01 First Light.mp3" },      /* 0 */
	{ "Open Road", "Music/Low Tide/First Light/02 Open Road.mp3" },
	{ "Home Again", "Music/Low Tide/First Light/03 Home Again.mp3" },
	{ "Blue Hour", "Music/Low Tide/Blue Hour/A Blue Hour.mp3" },              /* 3 */
	{ "Windows Down", "Music/Low Tide/Blue Hour/B Windows Down.mp3" },
	{ "Track A", "Music/Mixtape/a.mp3" },                                     /* 5 */
	{ "Track B", "Music/Mixtape/b.mp3" },
	{ "Loose One", "Music/Singles/Loose One.mp3" },                           /* 7 */
	{ "Loose Two", "Music/Singles/Loose Two.mp3" },
	{ "Loose Three", "Music/Singles/Loose Three.mp3" },
	{ "Chapter 1", "Audiobooks/Treasure Island/01.mp3" },                     /* 10 */
	{ "Quiet", "Music/kestrel/Northbound/01 Quiet.mp3" },                     /* 11 */
};
static ml_album AL[] = {
	{ "First Light", 0, 3, false, false, false, ML_MUSIC },
	{ "Blue Hour", 3, 2, false, false, false, ML_MUSIC },
	{ "Mixtape", 5, 2, false, false, false, ML_MUSIC },
	{ "Singles", 7, 3, false, true, false, ML_MUSIC },
	{ "Treasure Island", 10, 1, true, false, false, ML_BOOKS },
	{ "Northbound", 11, 1, false, false, false, ML_MUSIC },
};
static ml_artist AR[] = {
	{ "Low Tide", 0, 2, false, ML_MUSIC },
	{ "Mixtape", 2, 1, false, ML_MUSIC },
	{ "Singles", 3, 1, false, ML_MUSIC },
	{ "R. L. Stevenson", 4, 1, true, ML_BOOKS },
	{ "kestrel", 5, 1, false, ML_MUSIC },
};
static ml_lib L = { AR, 5, AL, 6, T, 12 };

static int artist_named(const ms_lib *m, const char *name)
{
	int i;

	for (i = 0; i < m->nartists; i++)
		if (!strcmp(m->artists[i].name, name)) return i;
	return -1;
}

static void folders_only(void)
{
	ms_lib m;
	int low, i;

	CHECK(ms_build(&L, NULL, &m), "no library built with no index");
	CHECK(m.nsongs == 11, "%d songs, the book's file left out of 12", m.nsongs);
	CHECK(m.nalbums == 6 && m.albums[4].artist == -1 && m.albums[4].n == 0, "the book is an album of music");
	/* Low Tide, Mixtape, kestrel; Singles is nobody, and its songs have no artist */
	CHECK(m.nartists == 3, "%d artists from the folders", m.nartists);
	low = artist_named(&m, "Low Tide");
	CHECK(low >= 0 && m.artists[low].n == 2 && m.artists[low].nsongs == 5, "Low Tide's albums and songs");
	CHECK(m.albums[3].artist == -1, "Singles is by somebody");
	CHECK(artist_named(&m, "kestrel") == 0 && low == 1 && artist_named(&m, "Mixtape") == 2,
	      "the artists are not by name, case aside");
	for (i = 0; i < m.nsongs; i++) {
		const ms_song *s = &m.songs[i];

		CHECK(!strcmp(s->title, T[s->track].name) && !s->ms && !s->no, "song %d has more than its file's name", i);
		CHECK(s->album != 3 || !s->artist[0], "a single with no tags is by %s", s->artist);
	}
	/* The folder's order, with no numbers to go by */
	CHECK(m.order[m.albums[0].first] == m.albums[0].first && m.order[m.albums[0].first + 2] == m.albums[0].first + 2,
	      "an album with no numbers is not in its folder's order");
	/* By title: Blue Hour first, Windows Down last */
	CHECK(!strcmp(m.songs[m.az[0]].title, "Blue Hour") && !strcmp(m.songs[m.az[m.nsongs - 1]].title, "Windows Down"),
	      "A to Z runs %s to %s", m.songs[m.az[0]].title, m.songs[m.az[m.nsongs - 1]].title);
	CHECK(!m.albums[0].ms && !m.albums[0].year && !m.total_ms, "lengths with no index");
	ms_free(&m);
	CHECK(!m.songs && !m.nsongs, "a freed library keeps something");
}

static void with_tags(const char *file)
{
	/* First Light's numbers run against its file names; Blue Hour's songs
	 * disagree on the artist and agree on the album artist; Mixtape's
	 * disagree on both; two singles are by Ada, one has no tags; Kestrel's
	 * tag spells it with a capital */
	mi_song in[] = {
		{ T[0].path, 1, 1, 236000, 3, 1, 2021, 0, "First Light (Tag)", "Low Tide", "", "First Light", "" },
		{ T[1].path, 1, 1, 200000, 1, 1, 2021, 0, "Open Road", "Low Tide", "", "First Light", "" },
		{ T[2].path, 1, 1, 180000, 2, 1, 2021, 0, "", "Low Tide", "", "First Light", "" },
		{ T[3].path, 1, 1, 100000, 1, 1, 2023, 0, "Blue Hour", "Low Tide", "Low Tide", "Blue Hour", "" },
		{ T[4].path, 1, 1, 0, 2, 1, 2023, 0, "Windows Down", "Low Tide feat. Ada", "Low Tide", "Blue Hour", "" },
		{ T[5].path, 1, 1, 60000, 0, 0, 0, 0, "Track A", "One", "", "", "" },
		{ T[6].path, 1, 1, 60000, 0, 0, 0, 0, "Track B", "Two", "", "", "" },
		{ T[7].path, 1, 1, 30000, 0, 0, 0, 0, "Loose One", "Ada", "", "", "" },
		{ T[8].path, 1, 1, 30000, 0, 0, 0, 0, "Alpha Loose", "Ada", "", "", "" },
		{ T[11].path, 1, 1, 90000, 1, 0, 2017, 0, "Quiet", "Kestrel", "", "Northbound", "" },
	};
	mi_index ix;
	ms_lib m;
	int low, ada, out[16], n;

	CHECK(mi_write(file, in, 10) && mi_load(file, &ix), "the index for the check");
	CHECK(ms_build(&L, &ix, &m), "no library built with an index");
	CHECK(m.nsongs == 11, "%d songs", m.nsongs);
	/* Ada (singles only), Kestrel (the tag's spelling), Low Tide, Mixtape (its folder: the songs disagree) */
	CHECK(m.nartists == 4 && artist_named(&m, "Kestrel") >= 0 && artist_named(&m, "kestrel") < 0 &&
	      artist_named(&m, "Mixtape") >= 0 && artist_named(&m, "One") < 0, "%d artists with the tags", m.nartists);
	low = artist_named(&m, "Low Tide");
	ada = artist_named(&m, "Ada");
	CHECK(low >= 0 && m.albums[0].artist == low && m.albums[1].artist == low, "Low Tide's two albums are not both its");
	CHECK(ada == 0 && m.artists[ada].n == 0 && m.artists[ada].nsongs == 2, "Ada: two singles and no album");
	/* Oldest first: First Light (2021) before Blue Hour (2023) */
	CHECK(m.albums_of[m.artists[low].first] == 0 && m.albums_of[m.artists[low].first + 1] == 1, "an artist's albums are not oldest first");
	/* The numbers' order: Open Road (1), Home Again (2), First Light (3) */
	CHECK(m.songs[m.order[m.albums[0].first]].track == 1 && m.songs[m.order[m.albums[0].first + 1]].track == 2 &&
	      m.songs[m.order[m.albums[0].first + 2]].track == 0, "First Light does not play by its numbers");
	CHECK(!strcmp(m.songs[0].title, "First Light (Tag)") && !strcmp(m.songs[2].title, "Home Again"),
	      "a title is the tag's, and the file's name where the tag has none");
	CHECK(m.albums[0].ms == 616000 && m.albums[0].year == 2021, "First Light is %d ms of %d", m.albums[0].ms, m.albums[0].year);
	CHECK(m.albums[1].ms == 0 && m.albums[1].year == 2023, "an album with a length not known has a whole length");
	CHECK(!strcmp(m.songs[4].artist, "Low Tide feat. Ada"), "a song is by its album's artist over its own tag");
	CHECK(!strcmp(m.songs[5].artist, "One"), "a mixtape's song lost its artist");
	CHECK(!m.songs[9].artist[0] && !strcmp(m.songs[9].title, "Loose Three"), "the single with no tags");
	CHECK(!strcmp(m.songs[m.az[0]].title, "Alpha Loose"), "A to Z does not go by the tags' titles");
	n = ms_songs_by(&L, &m, low, out, 16);
	CHECK(n == 5 && m.songs[out[0]].track == 1 && m.songs[out[3]].track == 3, "Low Tide's %d songs, album by album", n);
	n = ms_songs_by(&L, &m, ada, out, 16);
	CHECK(n == 2 && !strcmp(m.songs[out[0]].title, "Alpha Loose") && !strcmp(m.songs[out[1]].title, "Loose One"),
	      "Ada's singles, by title");
	CHECK(ms_songs_by(&L, &m, ada, out, 1) == 1 && ms_songs_by(&L, &m, -1, out, 16) == 0 &&
	      ms_songs_by(&L, &m, m.nartists, out, 16) == 0, "the songs of nobody, or past the room");
	CHECK(m.total_ms == 236000 + 200000 + 180000 + 100000 + 60000 * 2 + 30000 * 2 + 90000, "every song's length together");
	ms_free(&m);
	mi_free(&ix);
}

static void initials(void)
{
	char o[5];

	ms_initial("first light", o); CHECK(!strcmp(o, "F"), "a small letter: %s", o);
	ms_initial("Zebra", o);       CHECK(!strcmp(o, "Z"), "a capital: %s", o);
	ms_initial("99 Problems", o); CHECK(!strcmp(o, "#"), "a digit: %s", o);
	ms_initial("(Intro)", o);     CHECK(!strcmp(o, "#"), "a sign: %s", o);
	ms_initial("", o);            CHECK(!strcmp(o, "#"), "nothing: %s", o);
	ms_initial(NULL, o);          CHECK(!strcmp(o, "#"), "no name: %s", o);
	ms_initial("\xc3\x81gua", o); CHECK(!strcmp(o, "\xc3\x81"), "a letter with an accent keeps itself");
	ms_initial("\xe6\x9d\xb1\xe4\xba\xac", o); CHECK(!strcmp(o, "\xe6\x9d\xb1"), "a character of three bytes");
}

int main(void)
{
	char file[128];

	snprintf(file, sizeof file, "/tmp/zyperos-mp4songs-check-%ld.tsv", (long)getpid());
	folders_only();
	with_tags(file);
	initials();
	unlink(file);
	if (fails) { fprintf(stderr, "mp4songs-check: %d failed\n", fails); return 1; }
	printf("mp4songs-check: a card with no index by its folders, the tags' titles, numbers, lengths and years, "
	       "who an album is by, Singles' own artists, books left out, the letter of a name\n");
	return 0;
}
