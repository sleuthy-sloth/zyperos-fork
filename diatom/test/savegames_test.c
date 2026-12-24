/* SPDX-License-Identifier: GPL-3.0-only */
/* Game after game in one Diatom, as the launcher plays them, and each one's
 * battery save on the card after it: src/save.c by itself (savealone.h).
 *
 * Every game saves in play and is played on, so that the save's writer has
 * it and the way out finds nothing left to write; the last ones save as they
 * go out. Held after each: this game's file is its save, and no other game's
 * file has changed - not the one before, and not the next one's as it starts.
 * Among them a game with no battery, one whose battery comes late, the same
 * game twice, saves of other sizes, and one that saves nothing.
 *
 * Main's writer ended with the first game and was told so for good: from the
 * second on, a save made in play reached no card, and was left waiting for
 * the next game's writer, which put its own empty copy over that game's file.
 *
 * And a card that stops half way through a write, as SD cards do, for longer
 * than the second between two saves, while the game saves again: what the
 * card gets is the first save whole, then the second.
 */
#include <stdbool.h>
#include <time.h>
#include <unistd.h>

/* A second between two saves (WRITE_INTERVAL_US) goes by at once */
static time_t later;
static int card_clock(clockid_t c, struct timespec *t)
{
	int r = clock_gettime(c, t);

	t->tv_sec += later;
	return r;
}
/* On a slow card each write stops half way until `let` counts it */
static bool slow;
static int half_way, let;
static ssize_t card_write(int fd, const void *d, size_t n)
{
	size_t half = n / 2;
	int nth;

	if (!__atomic_load_n(&slow, __ATOMIC_SEQ_CST)) return write(fd, d, n);
	if (write(fd, d, half) != (ssize_t)half) return -1;
	nth = __atomic_add_fetch(&half_way, 1, __ATOMIC_SEQ_CST);
	while (__atomic_load_n(&let, __ATOMIC_SEQ_CST) < nth) usleep(500);
	if (write(fd, (const char *)d + half, n - half) != (ssize_t)(n - half)) return -1;
	return (ssize_t)n;
}
#define clock_gettime card_clock
#define write         card_write
#include "../src/save.c"
#undef clock_gettime
#undef write
#include "savealone.h"

/* What each game's file has to be */
static struct { const char *name; uint8_t b[RAM_MAX]; size_t n; bool there; } card[8];
static int ncard;

static int slot(const char *name)
{
	int i;

	for (i = 0; i < ncard; i++) if (!strcmp(card[i].name, name)) return i;
	card[ncard].name = name;
	return ncard++;
}

static bool file_is(int i)
{
	static uint8_t b[RAM_MAX + 1];
	char path[300];
	FILE *f;
	size_t n;

	snprintf(path, sizeof path, "%s/%s.srm", saves, card[i].name);
	if (!(f = fopen(path, "rb"))) return !card[i].there;
	n = fread(b, 1, sizeof b, f);
	fclose(f);
	return card[i].there && n == card[i].n && !memcmp(b, card[i].b, n);
}

/* Every file on the card is what its game last saved */
static void all_right(const char *when)
{
	int i;

	for (i = 0; i < ncard; i++)
		if (!file_is(i)) check(false, "%s: %s.srm is not its save", when, card[i].name);
}

static void frames(int n)
{
	while (n--) diatom_save_tick();
}

typedef enum { NOTHING, IN_PLAY, GOING_OUT, BOTH } how;

static void game(const char *name, size_t n, how h)
{
	static int nth;
	static const char *const HOW[] = { "saves nothing", "saves in play", "saves as it goes out",
	                                   "saves in play and again as it goes out" };
	int i = slot(name), was = fails;
	char when[120];

	nth++;
	snprintf(when, sizeof when, "game %d (%s) started", nth, name);
	game_start(name, n);
	/* The writer's thread has its time to start, as a game's first frames
	 * give it, and nothing has been saved yet */
	usleep(50000);
	all_right(when);
	if (card[i].there) check(!memcmp(ram, card[i].b, n), "game %d has its save", nth);

	if (h == IN_PLAY || h == BOTH) {
		memset(ram + n / 4, 0x10 + nth, n / 2);
		memcpy(card[i].b, ram, n);
		later += 5;
		frames(16);
		card[i].n = n;
		card[i].there = true;
		/* Played on: two seconds at most until the card has it */
		{ int k; for (k = 0; k < 2000 && !file_is(i); k++) usleep(1000); }
		snprintf(when, sizeof when, "game %d (%s) played on", nth, name);
		all_right(when);
	}
	if (h == GOING_OUT || h == BOTH) {
		memset(ram, 0x80 + nth, n / 2);
		memcpy(card[i].b, ram, n);
		card[i].n = n;
		card[i].there = true;
	}
	diatom_save_shutdown();
	snprintf(when, sizeof when, "game %d (%s) ended", nth, name);
	all_right(when);
	check(fails == was, "game %d, %s, %zu bytes of battery: it %s, and every file is right",
	      nth, name, n, HOW[h]);
}

static bool comes_true(bool (*f)(int), int i)
{
	int k;

	for (k = 0; k < 2000 && !f(i); k++) usleep(1000);
	return f(i);
}

static bool is_half_way(int nth) { return __atomic_load_n(&half_way, __ATOMIC_SEQ_CST) >= nth; }
static bool is_there(int i)
{
	char path[300];

	snprintf(path, sizeof path, "%s/%s.srm", saves, card[i].name);
	return access(path, F_OK) == 0;
}

/* The game saves, all of its battery, and is played on for a look or two */
static void saves_now(uint8_t with, size_t n)
{
	memset(ram, with, n);
	later += 5;
	frames(16);
}

static void slow_card(void)
{
	const size_t n = 0x8000;
	int i = slot("Slow");

	card[i].n = n;
	card[i].there = true;
	game_start("Slow", n);
	__atomic_store_n(&slow, true, __ATOMIC_SEQ_CST);
	saves_now(0x11, n);
	check(comes_true(is_half_way, 1), "a slow card: half of a save is written");
	saves_now(0x22, n);
	/* The first one goes on; one after it stops half way, not in place yet */
	__atomic_store_n(&let, 1, __ATOMIC_SEQ_CST);
	comes_true(is_there, i);
	memset(card[i].b, 0x11, n);
	check(file_is(i), "the game saves again meanwhile: the first save is on the card, whole");
	later += 5;
	frames(16);
	__atomic_store_n(&let, 2, __ATOMIC_SEQ_CST);
	memset(card[i].b, 0x22, n);
	check(comes_true(file_is, i), "and then the second, the game having saved no more");

	/* Left while the card still writes */
	saves_now(0x33, n);
	comes_true(is_half_way, 3);
	saves_now(0x44, n);
	__atomic_store_n(&slow, false, __ATOMIC_SEQ_CST);
	__atomic_store_n(&let, 1000, __ATOMIC_SEQ_CST);
	diatom_save_shutdown();
	memset(card[i].b, 0x44, n);
	check(file_is(i), "left while the card still writes: the last save is on it");
	all_right("the slow card's game ended");
}

int main(void)
{
	int i;
	char path[300];

	if (!mkdtemp(saves)) { perror(saves); return 2; }
	printf("battery saves, game after game in one Diatom:\n");

	game("Gold", 0x8000, IN_PLAY);
	game("Zelda", 0x2000, IN_PLAY);
	game("Metroid", 0x2000, IN_PLAY);
	/* The next one starts with a save it does not touch */
	game("Gold", 0x8000, NOTHING);
	/* No battery in between, after a game that saved in play */
	game("Kirby", 0x800, IN_PLAY);
	game("Tetris", 0, NOTHING);
	game("Zelda", 0x2000, NOTHING);
	/* The same game twice */
	game("Metroid", 0x2000, IN_PLAY);
	game("Metroid", 0x2000, IN_PLAY);
	game("Metroid", 0x2000, NOTHING);
	game("Sonic", 0x10000, BOTH);
	game("Kirby", 0x800, GOING_OUT);
	game("Sonic", 0x10000, IN_PLAY);
	game("Gold", 0x8000, NOTHING);

	/* A battery the core has only once the game saves (late_look), after
	 * other games, and the game after it */
	{
		int d = slot("Picross");

		game_start("Picross", 0);
		frames(130);
		memset(ram, 0x5a, 0x200);
		memcpy(card[d].b, ram, 0x200);
		card[d].n = 0x200;
		card[d].there = true;
		ram_n = ram_then = 0x200;
		later += 5;
		frames(130);
		for (i = 0; i < 2000 && !file_is(d); i++) usleep(1000);
		check(file_is(d), "a battery that comes late: its save is on the card in play");
		diatom_save_shutdown();
		all_right("the late battery's game ended");
	}
	game("Zelda", 0x2000, NOTHING);
	slow_card();
	game("Gold", 0x8000, IN_PLAY);

	for (i = 0; i < ncard; i++) {
		snprintf(path, sizeof path, "%s/%s.srm", saves, card[i].name);
		unlink(path);
	}
	rmdir(saves);
	if (fails) { printf("\n%d check(s) of the saves of game after game failed\n", fails); return 1; }
	printf("\nok: each game's save is on the card, and only its own\n");
	return 0;
}
