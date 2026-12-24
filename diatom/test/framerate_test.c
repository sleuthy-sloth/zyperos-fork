/* The PSP's Frame Rate on Auto (src/framerate.h): made-up play in, the rate
 * and its changes out. Each number of the rule has a case that fails without
 * it (test/framerate_mutate.py takes them out one at a time). */
#include <stdio.h>
#include <string.h>

#include "framerate.h"

#define P 16683.0
static int failed, changes;
static framerate f;
static double debt;

static void ck(bool ok, const char *what)
{
	printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) failed++;
}

/* `secs` of play, as the frame loop has it with frameskip=late: a drawn
 * picture's work, one left out's, the GPU's a picture (ms; under 0 not
 * known), and `own` 2 for a game that shows 30 itself */
static void play(double secs, double drawn, double left, double gpu, int own)
{
	double g = 0, gpu_us = 0;

	drawn *= 1000; left *= 1000;
	while (g < secs * 1e6) {
		fr_turn t = { 0 };

		t.undrawn = f.rate == 60 && debt > P / 2;
		t.limited = f.rate == 30 && !f.own_wait && own == 1;
		t.busy_us = drawn + (t.undrawn || t.limited ? left : 0);
		t.sound_us = P * own * (t.undrawn ? 2 : 1);
		if (f.rate == 30 && own == 1) t.sound_us = P * 2;
		t.wall_us = t.sound_us - debt > t.busy_us ? t.sound_us - debt : t.busy_us;
		debt += t.busy_us - t.sound_us;
		if (debt < 0) debt = 0;
		if (debt > 4 * P) debt = 4 * P;
		g += t.sound_us;
		gpu_us += gpu * 1000;
		if (framerate_turn(&f, &t)) {
			if (framerate_second(&f, gpu < 0 ? -1 : gpu_us)) changes++;
			gpu_us = 0;
		}
	}
}
static void start(int rate, bool own) { framerate_begin(&f, rate, P, own); changes = 0; debt = 0; }

#define FIGHT 24, 17, 14, 1      /* God of War's, about 0.8x */
#define CALM  19, 12, 14, 1      /* 47 pictures a second, full speed */
#define LIGHT 10, 6, 7, 1        /* room */
#define FILM  3, 2, 2, 2
#define MENU  3, 2, 2, 1

int main(void)
{
	start(60, true); play(4, FIGHT); ck(changes == 0, "a few slow seconds change nothing");
	play(8, FIGHT); ck(changes == 1 && f.rate == 30, "a slow fight goes down to 30");
	play(600, FIGHT); play(600, CALM); ck(changes == 1, "and stays there, in the fight and in a calm scene at 47");
	play(120, 14, 9, 8, 1); ck(changes == 1, "14 ms a picture is not room enough");
	play(300, FILM); play(300, MENU); ck(changes == 1, "a film and a menu prove no room");
	play(50, LIGHT); ck(changes == 1, "50 s of room is not enough");
	play(20, LIGHT); ck(changes == 2 && f.rate == 60, "a minute of room goes up to 60");
	play(600, LIGHT); ck(changes == 2, "and stays there");
	play(15, FIGHT); ck(changes == 3 && f.rate == 30, "a later heavy scene goes down again");
	play(70, LIGHT); ck(changes == 4 && f.rate == 60, "a second climb");
	play(100, LIGHT); play(15, FIGHT); play(600, LIGHT);
	ck(changes == 5 && f.rate == 30, "and no third: five changes in a play at most");

	start(30, true); play(70, LIGHT); play(15, FIGHT); ck(changes == 2 && f.rate == 30, "a climb that fails");
	play(600, LIGHT); ck(changes == 2, "ends climbing for this play");

	start(60, false); play(300, 60, 40, 30, 2); ck(changes == 0, "a slow game that shows 30 itself is left alone (GTA)");
	start(60, false); play(300, 17.0, 11, 9, 1); ck(changes == 0, "a few pictures left out are no trouble (Tekken 6, 53 a second)");
	start(60, false); play(300, 21, 13, 9, 1); ck(changes == 1 && f.rate == 30, "36 to 40 pictures a second go to an even 30");
	start(60, false);
	for (int i = 0; i < 30; i++) { play(27, LIGHT); play(3, FIGHT); }
	ck(changes == 0, "a heavy effect of 3 s in a light game changes nothing");

	start(60, false); play(20, 20, 12, 9, 1); play(70, 10, 6, 7, 1); ck(f.rate == 60, "a game with pictures left out climbs by the drawn one's share");
	start(30, false); play(300, 10, 6, 7, 2); ck(changes == 0, "a 30 of the game's own proves nothing");
	start(30, true); play(300, 10, 6, 15, 1); ck(changes == 0, "no climb with the GPU full");
	start(30, true); play(300, 10, 6, -1, 1); ck(changes == 0, "nor with the GPU's time not known");

	start(60, true); play(5, FIGHT); framerate_moved(&f); play(4, FIGHT); ck(changes == 0, "a state loaded starts the judging again");
	start(30, true); play(50, LIGHT); framerate_moved(&f); play(50, LIGHT); ck(changes == 0, "and the room");
	start(30, true); play(50, LIGHT); framerate_pause(&f); play(15, LIGHT); ck(changes == 1, "the menu does not");
	start(60, true);
	for (int i = 0; i < 200; i++) {
		const fr_turn slept = { 9e6, 9e6, P, false, 0 };

		play(0.2, LIGHT); if (framerate_turn(&f, &slept) && framerate_second(&f, 0)) changes++;
	}
	ck(changes == 0, "a turn the handheld slept in is nobody's work");
	if (failed) { printf("%d failed\n", failed); return 1; }
	printf("ok: Frame Rate's rule\n");
	return 0;
}
