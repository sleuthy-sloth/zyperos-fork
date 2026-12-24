/* SPDX-License-Identifier: GPL-3.0-only */
/* A video's place (src/vidplace.h): sessions walked look by look against a
 * table of rows in memory - the queue moving on, a file played out, a
 * power-off, a restart from the beginning, and how often it writes. */
#include <stdio.h>
#include <string.h>

#include "../src/vidplace.h"

static int fails, checks;

#define A "Videos/Planet/01 Poles.mp4"
#define B "Videos/Planet/02 Caves.mp4"
#define LEN 2700.0

static struct { const char *track; char value[32]; } rows[] = { { A, "" }, { B, "" } };
static vidplace v;
static int writes;

static void put(const char *track, const char *value)
{
	writes++;
	for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++)
		if (!strcmp(rows[i].track, track)) snprintf(rows[i].value, sizeof rows[i].value, "%s", value);
}

static void begin(const char *what, const char *a, const char *b)
{
	printf("%s:\n", what);
	memset(&v, 0, sizeof v);
	put(A, a);
	put(B, b);
	writes = 0;
}

static void rows_say(const char *a, const char *b, const char *what)
{
	checks++;
	if (!strcmp(rows[0].value, a) && !strcmp(rows[1].value, b)) return;
	printf("  FAIL %s: rows '%s' and '%s', want '%s' and '%s'\n", what, rows[0].value,
	       rows[1].value, a, b);
	fails++;
}

static void playing(const char *track, double at)
{
	vidplace_see(&v, track, true, true, at, LEN, false, put);
}

static void power_off(const char *track, double at)
{
	vidplace_see(&v, track, true, true, at, LEN, true, put);
}

static void writes_say(int want, const char *what)
{
	checks++;
	if (writes == want) return;
	printf("  FAIL %s: %d writes, want %d\n", what, writes, want);
	fails++;
}

/* The file on the player second by second, from `from` to `to` */
static void watch(const char *track, double from, double to)
{
	for (double at = from; at <= to; at += 1) playing(track, at);
}

int main(void)
{
	begin("the queue moves on in a file's middle (R1, L1)", "", "900.0");
	watch(A, 0, 0);
	playing(A, 1200);
	playing(B, 0);
	rows_say("1200.0", "900.0", "the place left is kept, the place arrived at too");
	watch(B, 1, 30);
	playing(A, 0);
	rows_say("1200.0", "900.0", "left again in its first minute, each keeps its own");

	begin("past its first minute, a file takes a new place", "", "900.0");
	watch(B, 0, 75);
	playing(A, 0);
	rows_say("", "75.0", "written as it is left, over the old one");

	/* A battery that dies says nothing more: the row is what there is */
	begin("played on with no pause", "", "900.0");
	watch(A, 0, 200);
	rows_say("180.0", "900.0", "written as it plays, half a minute behind at most");
	writes_say(5, "no more often than a book: at 60, 90, 120, 150 and 180");
	watch(B, 0, 59);
	rows_say("200.0", "900.0", "nothing in the first minute of the next");
	writes_say(6, "but the one left, once");

	begin("a file picked at its place, played on", "600.0", "");
	watch(A, 600, 700);
	rows_say("690.0", "", "written as it plays from there");
	writes_say(4, "at the start, then every 30 s");

	begin("small seeks add up", "", "");
	playing(A, 100);
	playing(A, 120);
	rows_say("100.0", "", "not before half a minute from the last write");
	playing(A, 140);
	rows_say("140.0", "", "written once it is that far");

	begin("left in its last minute", "", "");
	playing(A, 1200);
	playing(A, LEN - 40);
	playing(B, 0);
	rows_say("", "", "no place");

	begin("played out, the queue going on by itself", "1200.0", "700.0");
	playing(A, 1200);
	vidplace_ended(&v, A, put);
	playing(B, 0);
	rows_say("", "700.0", "none for the one that ended, the next keeps its own");

	begin("played out with a length the file does not reach", "", "");
	vidplace_see(&v, A, true, true, 3000, 0, false, put);
	vidplace_ended(&v, A, put);
	rows_say("", "", "none, whatever the length said");

	begin("repeat one", "1200.0", "");
	playing(A, 1200);
	vidplace_ended(&v, A, put);
	watch(A, 0, 20);
	rows_say("", "", "the file again from its start, with no place");

	begin("a power-off", "", "900.0");
	playing(A, 1200);
	power_off(A, 1210);
	rows_say("1210.0", "900.0", "keeps the second");
	playing(B, 0);
	power_off(B, 20);
	rows_say("1210.0", "900.0", "in the first minute of a file just arrived at, its place stays");

	begin("a restart from the beginning", "1200.0", "");
	playing(A, 1200);
	playing(A, 0);
	playing(B, 0);
	rows_say("", "", "left in its first minute after being past it: no place");

	begin("a pause and a length not known", "", "");
	vidplace_see(&v, A, true, true, 100, 0, false, put);
	vidplace_see(&v, A, true, false, 101, 0, false, put);
	rows_say("101.0", "", "written at the pause");

	begin("nothing of the videos plays", "1200.0", "900.0");
	playing(A, 1200);
	vidplace_see(&v, NULL, true, true, 3, 200, true, put);
	rows_say("1200.0", "900.0", "nothing written");

	printf("vidplace: %d checks, %d failed\n", checks, fails);
	return fails ? 1 : 0;
}
