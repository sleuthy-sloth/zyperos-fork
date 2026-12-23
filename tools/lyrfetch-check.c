/* SPDX-License-Identifier: GPL-3.0-only */
/* A song's words from LRCLIB (src/lyrfetch.h): the request for a song as a
 * URL, its names escaped, its album and its length only where they are
 * known; and the words out of a reply as LRCLIB gives one: the synced ones
 * before the plain, an instrumental, a reply with neither, and what is no
 * reply at all (a 404's body). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/lyrfetch.h"
#include "../src/lyrics.h"

static int fails;

#define CHECK(cond, ...) do { \
	if (!(cond)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
	               fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } \
} while (0)

int main(void)
{
	static const char FOUND[] =
		"{\"id\":3396226,\"name\":\"First Light\",\"trackName\":\"First Light\",\"artistName\":\"Low Tide\","
		"\"albumName\":\"First Light\",\"duration\":236,\"instrumental\":false,"
		"\"plainLyrics\":\"Kettle on, the street is still\\nBlue behind the window sill\\n\","
		"\"syncedLyrics\":\"[00:08.00] Kettle on, the street is still\\n[00:14.50] Blue behind the \\\"window\\\" sill\\n\"}";
	static const char PLAIN[] =
		"{\"id\":9,\"trackName\":\"Maré Alta\",\"instrumental\":false,\"plainLyrics\":\"A mar\\u00e9 sobe devagar\\n\","
		"\"syncedLyrics\":null}";
	static const char INSTRUMENTAL[] = "{\"id\":7,\"instrumental\":true,\"plainLyrics\":null,\"syncedLyrics\":null}";
	static const char NEITHER[] = "{\"id\":8,\"instrumental\":false,\"plainLyrics\":\"\",\"syncedLyrics\":\"  \\n\"}";
	static const char MISSING[] = "{\"code\":404,\"name\":\"TrackNotFound\",\"message\":\"Failed to find specified track\"}";
	char url[512], small[40], *w;
	lyr_text l;

	CHECK(lf_url(LF_BASE, "First Light", "Low Tide", "First Light", 236, url, sizeof url) &&
	      !strcmp(url, "https://lrclib.net/api/get?track_name=First%20Light&artist_name=Low%20Tide&album_name=First%20Light&duration=236"),
	      "a song's request: %s", url);
	CHECK(lf_url(LF_BASE, "Rock & Roll?", "AC/DC", "", 0, url, sizeof url) && !strstr(url, "album_name") && !strstr(url, "duration") &&
	      strstr(url, "track_name=Rock%20%26%20Roll%3F") && strstr(url, "artist_name=AC%2FDC"), "names escaped, no album, no length: %s", url);
	CHECK(lf_url("http://127.0.0.1:8099/api/get", "A", "B", NULL, 4000, url, sizeof url) &&
	      !strcmp(url, "http://127.0.0.1:8099/api/get?track_name=A&artist_name=B"), "another base, a length past the hour: %s", url);
	CHECK(!lf_url(LF_BASE, "", "Low Tide", "", 0, url, sizeof url) && !lf_url(LF_BASE, "First Light", "", "", 0, url, sizeof url) &&
	      !lf_url(LF_BASE, NULL, "x", "", 0, url, sizeof url), "a song with no title or no artist was asked about");
	CHECK(!lf_url(LF_BASE, "First Light", "Low Tide", "First Light", 236, small, sizeof small), "a request that does not fit was given");

	CHECK(lf_words(FOUND, sizeof FOUND - 1, &w) == LF_SYNCED && w && strstr(w, "[00:14.50] Blue behind the \"window\" sill"),
	      "the synced words before the plain: %s", w ? w : "(none)");
	/* ...and they are an .lrc's text as they are */
	CHECK(w && lyr_parse(w, &l) && l.timed && l.n == 2 && l.lines[1].ms == 14500, "the synced words read as an .lrc");
	if (w) lyr_free(&l);
	free(w);
	CHECK(lf_words(PLAIN, sizeof PLAIN - 1, &w) == LF_PLAIN && w && !strcmp(w, "A mar\xc3\xa9 sobe devagar\n"), "plain words: %s", w ? w : "(none)");
	free(w);
	CHECK(lf_words(INSTRUMENTAL, sizeof INSTRUMENTAL - 1, &w) == LF_INSTRUMENTAL && !w, "an instrumental");
	CHECK(lf_words(NEITHER, sizeof NEITHER - 1, &w) == LF_NONE && !w, "words of nothing but space");
	CHECK(lf_words(MISSING, sizeof MISSING - 1, &w) == LF_NONE && !w, "a 404's body");
	CHECK(lf_words("", 0, &w) == LF_NONE && lf_words(NULL, 5, &w) == LF_NONE && lf_words("<html>", 6, &w) == LF_NONE && !w, "no reply at all");
	if (fails) { fprintf(stderr, "lyrfetch-check: %d failed\n", fails); return 1; }
	printf("lyrfetch-check: a song's request with its names escaped, the synced words before the plain, an instrumental, "
	       "a reply with no words, a 404's body\n");
	return 0;
}
