/* SPDX-License-Identifier: GPL-3.0-only */
/* A song's words (src/lyrics.h): an .lrc text's lines each at its time, a
 * line with several times sung at each, tags that are no words passed over,
 * the offset moving every time, a line that comes out of order put in its
 * place; a text with no times kept in its order with its pauses; the line
 * sung at a moment; no words at all is no text; and a song's .lrc file's
 * name. */
#include <stdio.h>
#include <string.h>

#include "../src/lyrics.h"

static int fails;

#define CHECK(cond, ...) do { \
	if (!(cond)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
	               fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } \
} while (0)

int main(void)
{
	lyr_text l;
	char o[64];

	CHECK(lyr_parse("[ar:Low Tide]\r\n[ti:First Light]\r\n[00:08.00]Kettle on, the street is still\r\n"
	                "[00:14.50] Blue behind the window sill\r\n[00:21]\r\n[01:02.345]Here it comes, the first light\n", &l),
	      "an .lrc was not read");
	CHECK(l.timed && l.n == 4, "%d lines of 4, timed %d", l.n, l.timed);
	if (l.n == 4) {
		CHECK(l.lines[0].ms == 8000 && !strcmp(l.lines[0].text, "Kettle on, the street is still"), "the first line: %d %s", l.lines[0].ms, l.lines[0].text);
		CHECK(l.lines[1].ms == 14500 && !strcmp(l.lines[1].text, "Blue behind the window sill"), "a space after the time: '%s'", l.lines[1].text);
		CHECK(l.lines[2].ms == 21000 && !l.lines[2].text[0], "a pause between verses: %d '%s'", l.lines[2].ms, l.lines[2].text);
		CHECK(l.lines[3].ms == 62345, "thousandths: %d", l.lines[3].ms);
	}
	CHECK(lyr_at(&l, 0) == -1 && lyr_at(&l, 7999) == -1 && lyr_at(&l, 8000) == 0 && lyr_at(&l, 14499) == 0 &&
	      lyr_at(&l, 14500) == 1 && lyr_at(&l, 30000) == 2 && lyr_at(&l, 999999) == 3, "the line sung at a moment");
	lyr_free(&l);
	CHECK(!l.lines && !l.buf && !l.n, "a freed text keeps something");

	/* A chorus with its three times, a line out of order, and an offset */
	CHECK(lyr_parse("[offset:+500]\n[00:30.00][01:00.00][01:30.00]Home again, home again\n[00:10.00]Same old porch\n", &l) &&
	      l.n == 4 && l.timed, "a line with several times: %d lines", l.n);
	if (l.n == 4)
		CHECK(l.lines[0].ms == 9500 && !strcmp(l.lines[0].text, "Same old porch") && l.lines[1].ms == 29500 &&
		      l.lines[3].ms == 89500 && !strcmp(l.lines[3].text, "Home again, home again"),
		      "in time order, each sooner by the offset: %d %d %d", l.lines[0].ms, l.lines[1].ms, l.lines[3].ms);
	lyr_free(&l);
	/* A heading with no time in a timed text has no place in the song */
	CHECK(lyr_parse("First Light\n\n[00:05.00]Kettle on\n", &l) && l.n == 1 && l.lines[0].ms == 5000, "a timed text's line with no time");
	lyr_free(&l);
	/* A time before the offset's reach is the song's start */
	CHECK(lyr_parse("[offset:5000]\n[00:02.00]Early\n", &l) && l.lines[0].ms == 0, "a time moved before the start");
	lyr_free(&l);

	/* Plain words: the text's order, the pauses between verses kept, none at the ends */
	CHECK(lyr_parse("\n\nMap is folded, tank is full\nSun is low\n\nOpen road, carry me\n\n", &l) && !l.timed && l.n == 4,
	      "plain words: %d lines", l.n);
	if (l.n == 4)
		CHECK(l.lines[0].ms == -1 && !strcmp(l.lines[0].text, "Map is folded, tank is full") && !l.lines[2].text[0] &&
		      !strcmp(l.lines[3].text, "Open road, carry me"), "plain words keep their order and their pause");
	CHECK(lyr_at(&l, 5000) == -1, "plain words have a line sung");
	lyr_free(&l);
	/* What looks like a time and is not one is words */
	CHECK(lyr_parse("[Chorus]\n[1:2]\n[00:75.00]x\nla la\n", &l) && !l.timed && l.n == 4 && !strcmp(l.lines[0].text, "[Chorus]"),
	      "brackets that are no time: %d lines, timed %d", l.n, l.timed);
	lyr_free(&l);

	CHECK(!lyr_parse("", &l) && !lyr_parse(NULL, &l) && !lyr_parse("\n\n  \n", &l) && !lyr_parse("[ar:Nobody]\n[00:10.00]\n", &l),
	      "no words at all was read as a text");
	CHECK(!l.lines && !l.buf, "no text left something behind");

	CHECK(!lyr_file_for("Music/Low Tide/First Light/01 First Light.mp3", o, 16), "a name that does not fit was given");
	{
		char big[128];

		CHECK(lyr_file_for("Music/A/01 Song.flac", big, sizeof big) && !strcmp(big, "Music/A/01 Song.lrc"), "a song's .lrc: %s", big);
		CHECK(lyr_file_for("Music/A.b/Song", big, sizeof big) && !strcmp(big, "Music/A.b/Song.lrc"), "a song with no end: %s", big);
	}
	if (fails) { fprintf(stderr, "lyrics-check: %d failed\n", fails); return 1; }
	printf("lyrics-check: an .lrc's lines at their times, several times a line, notes and the offset, plain words "
	       "with their pauses, the line sung at a moment, no words no text, a song's .lrc name\n");
	return 0;
}
