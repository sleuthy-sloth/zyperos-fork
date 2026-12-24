/* SPDX-License-Identifier: GPL-3.0-only */
/* A game's battery save written back to the card (src/save.c), the file
 * itself compared: this is save.c as Diatom has it, with a core of plain
 * memory and a card that can fill up or lose its power at any step.
 *
 *   - a file that is not there, one shorter than the core's save RAM and one
 *     as long: what is written is the RAM, no byte more;
 *   - one that is longer (PicoDrive's Sega CD save with its RAM cartridge,
 *     72 KB, on a core that keeps 8): the RAM, and the rest as it was, after
 *     a save in play, after the way out, and after a second game;
 *   - a game that saves nothing writes nothing, whatever the file's length;
 *   - a core that says another size once its game runs (mGBA finds a GBA
 *     game's save type then, Genesis Plus GX counts what the game used): the
 *     RAM it gave at the start, none of the old file inside it;
 *   - a card that fills up at any byte: the old file, whole, and no other;
 *   - a card that was full as the game saved, and is not any more: the save
 *     is written with no other save made, in play and on the way out, once;
 *   - a file the card can't read all of, or not open: what can be read of the
 *     old one is kept beside it before the new save takes its name, one kept
 *     before stays too, and nothing is written over one that won't open;
 *   - a write nobody asked for, before the game has saved: the RAM as it was
 *     loaded, never memory not filled yet;
 *   - the power gone at any step: the old file whole, or the new one whole,
 *     and the next game saves as ever.
 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

/* The card: room for `room` bytes more (-1: any), and the power gone at step
 * `cut` (-1: never), a step being a write (half its bytes there), a sync or
 * a rename, before it or after it */
static long room = -1, cut = -1, step;
static int renames, fulls;   /* saves in place; writes a full card refused */
static time_t later;
static long bad = -1;        /* the byte of a file the card can't read (-1: none) */
static bool shut;            /* files there can't be opened to be read */

static void power(void)
{
	if (cut >= 0 && step++ == cut) _exit(99);
}

static ssize_t card_write(int fd, const void *d, size_t n)
{
	size_t half = n / 2;

	power();
	if (room >= 0 && (long)n > room) {
		ssize_t w = write(fd, d, (size_t)room);

		/* As a full card does it: what fits, and nothing the next time */
		room = 0;
		__atomic_add_fetch(&fulls, 1, __ATOMIC_SEQ_CST);
		if (w > 0) return w;
		errno = ENOSPC;
		return -1;
	}
	if (cut >= 0) {
		if (write(fd, d, half) != (ssize_t)half) return -1;
		power();
		if (write(fd, (const char *)d + half, n - half) != (ssize_t)(n - half)) return -1;
	} else if (write(fd, d, n) != (ssize_t)n) return -1;
	if (room >= 0) room -= (long)n;
	return (ssize_t)n;
}

static int card_fsync(int fd)
{
	power();
	return fsync(fd);
}

static int card_rename(const char *a, const char *b)
{
	int r;

	power();
	r = rename(a, b);
	power();
	__atomic_add_fetch(&renames, 1, __ATOMIC_SEQ_CST);
	return r;
}

static FILE *card_fopen(const char *path, const char *how)
{
	if (shut && access(path, F_OK) == 0) { errno = EIO; return NULL; }
	return fopen(path, how);
}

static int card_open(const char *path, int how, mode_t mode)
{
	if (shut && (how & O_ACCMODE) == O_RDONLY) { errno = EIO; return -1; }
	return open(path, how, mode);
}

/* A stream gives up at the byte; a read apart from it goes on past it */
static size_t card_read(void *d, size_t one, size_t n, FILE *f)
{
	long at = ftell(f);

	if (bad >= 0 && at + (long)(one * n) > bad) n = at < bad ? (size_t)(bad - at) / one : 0;
	return n ? fread(d, one, n, f) : 0;
}

static ssize_t card_pread(int fd, void *d, size_t n, off_t at)
{
	if (bad >= at && bad < at + (off_t)n) { errno = EIO; return -1; }
	return pread(fd, d, n, at);
}

/* New memory with something in it, as it has on a handheld */
static void *full_malloc(size_t n)
{
	void *p = malloc(n);

	if (p) memset(p, 0xee, n);
	return p;
}

static int card_clock(clockid_t c, struct timespec *t)
{
	int r = clock_gettime(c, t);

	t->tv_sec += later;
	return r;
}

#define write         card_write
#define fsync         card_fsync
#define rename        card_rename
#define fopen         card_fopen
#define fread         card_read
#define pread         card_pread
#define open(p, how, ...) card_open(p, how, 0644)
#define malloc        full_malloc
#define clock_gettime card_clock
#include "../src/save.c"
#undef write
#undef fsync
#undef rename
#undef fopen
#undef fread
#undef pread
#undef open
#undef malloc
#undef clock_gettime

#include "savealone.h"
#define BIG RAM_MAX

static char dir[] = "/tmp/diatom-savetail-XXXXXX", srm[600], tmp[620];

static uint8_t old_at(size_t i) { return (uint8_t)(i * 7 + i / 256 + 3); }

static void put(size_t n)
{
	FILE *f = fopen(srm, "wb");
	size_t i;

	for (i = 0; i < n; i++) fputc(old_at(i), f);
	fclose(f);
}

static size_t get(uint8_t *b)
{
	FILE *f = fopen(srm, "rb");
	size_t n;

	if (!f) return 0;
	n = fread(b, 1, BIG + 100, f);
	fclose(f);
	return n;
}

static void start(size_t n)
{
	static diatom_core c;

	c.get_memory_data = core_data;
	c.get_memory_size = core_size;
	ram_n = ram_then = n;
	running = false;
	memset(ram, 0xff, sizeof ram);
	diatom_save_init(&c, dir, "/roms/Game.chd");
	running = true;
}

/* The game saves `v` over a part of its RAM; what the RAM is then, kept */
static uint8_t want[BIG + 100];
static void game_saves(uint8_t v)
{
	memset(ram + ram_n / 4, v, ram_n / 2);
	memcpy(want, ram, ram_n);
}

/* Play on until the writer has written, the second between two writes over */
static bool play_on(void)
{
	int was = __atomic_load_n(&renames, __ATOMIC_SEQ_CST), i;

	later += 5;
	for (i = 0; i < 16; i++) diatom_save_tick();
	for (i = 0; i < 2000 && __atomic_load_n(&renames, __ATOMIC_SEQ_CST) == was; i++) usleep(1000);
	return i < 2000;
}

/* The file is the RAM, and then the old file from there to its end */
static bool is_saved(size_t n, size_t file_n)
{
	static uint8_t b[BIG + 200];
	size_t total = file_n > n ? file_n : n, i;

	if (get(b) != total || memcmp(b, want, n)) return false;
	for (i = n; i < total; i++) if (b[i] != old_at(i)) return false;
	return true;
}

static bool is_old(size_t file_n)
{
	static uint8_t b[BIG + 200];
	size_t i;

	if (get(b) != file_n) return false;
	for (i = 0; i < file_n; i++) if (b[i] != old_at(i)) return false;
	return true;
}

static void both_ways(const char *what, size_t n, size_t file_n)
{
	int was;

	unlink(srm);
	if (file_n) put(file_n);
	start(n);
	was = renames;
	diatom_save_shutdown();
	check(renames == was && (file_n ? is_old(file_n) : access(srm, F_OK) != 0),
	      "%s: a game that saves nothing writes nothing", what);

	start(n);
	game_saves(0xa1);
	check(play_on() && is_saved(n, file_n), "%s: saved in play", what);
	game_saves(0xa2);
	diatom_save_shutdown();
	check(is_saved(n, file_n), "%s: saved on the way out", what);

	start(n);
	check(!memcmp(ram, want, n), "%s: the next game has it", what);
	game_saves(0xa3);
	diatom_save_shutdown();
	check(is_saved(n, file_n), "%s: and saves as the first did", what);
}

static void full_card(size_t n, size_t file_n)
{
	size_t total = file_n > n ? file_n : n;
	size_t at[] = { 0, 1, n / 2, n - 1, n, n + 1, total - 1 };
	unsigned i;
	bool in_play = true, out = true;

	for (i = 0; i < sizeof at / sizeof *at; i++) {
		if (at[i] >= total) continue;
		put(file_n);
		start(n);
		game_saves(0xb1);
		room = (long)at[i];
		later += 5;
		{ int k; for (k = 0; k < 16; k++) diatom_save_tick(); }
		/* The writer is done with it once it is stopped */
		diatom_save_shutdown();
		if (!is_old(file_n) || access(tmp, F_OK) == 0) in_play = false;
		put(file_n);
		start(n);
		game_saves(0xb2);
		room = (long)at[i];
		diatom_save_shutdown();
		if (!is_old(file_n) || access(tmp, F_OK) == 0) out = false;
		room = -1;
	}
	check(in_play, "a full card in play, a file of %zu on a core's %zu: the old one whole", file_n, n);
	check(out, "and on the way out");
}

/* Play on, `secs` going by, until the writer has met a full card */
static bool refused(int secs)
{
	int was = __atomic_load_n(&fulls, __ATOMIC_SEQ_CST), i;

	later += secs;
	for (i = 0; i < 16; i++) diatom_save_tick();
	for (i = 0; i < 300 && __atomic_load_n(&fulls, __ATOMIC_SEQ_CST) == was; i++) usleep(1000);
	/* and is waiting again */
	usleep(20000);
	return i < 300;
}

static void room_again(size_t n, size_t file_n)
{
	int was, said;

	put(file_n);
	start(n);
	game_saves(0xe1);
	room = 0;
	said = errors;
	check(refused(5) && is_old(file_n), "a full card as the game saves, a file of %zu on a core's %zu", file_n, n);
	check(!refused(2), "not tried again at every look");
	check(refused(20), "tried again after a while, still full");
	check(refused(20) && errors == said + 1, "and said in the log once: %d", errors - said);
	room = -1;
	later += 15;
	check(play_on() && is_saved(n, file_n), "room again: the save is written, the game having saved no more");
	said = errors;
	game_saves(0xe4);
	room = 0;
	check(refused(5) && errors == said + 1, "full again after that: said again");
	room = -1;
	later += 15;
	check(play_on() && is_saved(n, file_n), "and written again");
	was = renames;
	later += 60;
	{ int k; for (k = 0; k < 64; k++) diatom_save_tick(); }
	usleep(50000);
	diatom_save_shutdown();
	check(renames == was && is_saved(n, file_n), "and once");

	put(file_n);
	start(n);
	game_saves(0xe2);
	room = 0;
	check(refused(5), "a full card as the game saves");
	room = -1;
	diatom_save_shutdown();
	check(is_saved(n, file_n), "room again as it is left: written on the way out");

	/* The next game starts with nothing left over from one never written */
	put(file_n);
	start(n);
	game_saves(0xe3);
	room = 0;
	refused(5);
	diatom_save_shutdown();
	room = -1;
	put(file_n);
	start(n);
	was = renames;
	later += 60;
	{ int k; for (k = 0; k < 64; k++) diatom_save_tick(); }
	usleep(50000);
	diatom_save_shutdown();
	check(renames == was && is_old(file_n), "full to the end: the next game writes nothing it did not save");
}

/* The old file kept beside the save: all of it but the 4 KB with the bad byte */
static bool kept(const char *end, size_t file_n, long at)
{
	static uint8_t b[BIG + 200];
	char path[640];
	FILE *f;
	size_t i, n, hole = at < 0 ? file_n : (size_t)at / 4096 * 4096;

	snprintf(path, sizeof path, "%s%s", srm, end);
	if (!(f = fopen(path, "rb"))) return false;
	n = fread(b, 1, sizeof b, f);
	fclose(f);
	if (n != file_n) return false;
	for (i = 0; i < n; i++)
		if (b[i] != (i >= hole && i < hole + 4096 ? 0 : old_at(i))) return false;
	return true;
}

static bool beside(const char *end)
{
	char path[640];

	snprintf(path, sizeof path, "%s%s", srm, end);
	return access(path, F_OK) == 0;
}

static void unkeep(void)
{
	char path[640];

	snprintf(path, sizeof path, "%s.unread", srm);
	unlink(path);
	snprintf(path, sizeof path, "%s.unread2", srm);
	unlink(path);
	snprintf(path, sizeof path, "%s.unread.tmp", srm);
	unlink(path);
}

/* The save is the RAM, whatever of the old end is after it */
static bool has_save(size_t n)
{
	static uint8_t b[BIG + 200];

	return get(b) >= n && !memcmp(b, want, n);
}

static void bad_spot(size_t n, size_t file_n, long at)
{
	put(file_n);
	bad = at;
	start(n);
	diatom_save_shutdown();
	check(is_old(file_n) && !beside(".unread"),
	      "byte %ld of %zu can't be read, on a core's %zu: a game that saves nothing leaves the file", at, file_n, n);

	start(n);
	game_saves(0xf1);
	room = 0;
	refused(5);
	check(is_old(file_n) && !beside(".unread"), "nor is it touched by a save the card has no room for");
	room = -1;
	later += 15;
	/* two saves in place: the old file's, and the game's */
	check(play_on() && (usleep(50000), has_save(n)), "a save in play is written");
	bad = -1;
	check(kept(".unread", file_n, at), "and what can be read of the old file is beside it");
	game_saves(0xf2);
	diatom_save_shutdown();
	check(has_save(n) && kept(".unread", file_n, at) && !beside(".unread2"), "the next save is an ordinary one");

	put(file_n);
	bad = at;
	start(n);
	game_saves(0xf3);
	diatom_save_shutdown();
	bad = -1;
	check(has_save(n) && kept(".unread", file_n, at) && kept(".unread2", file_n, at),
	      "a second time, on the way out: the one kept before stays too");
	unkeep();
}

static void wont_open(size_t n)
{
	put(n);
	shut = true;
	start(n);
	game_saves(0xf5);
	later += 5;
	{ int k; for (k = 0; k < 16; k++) diatom_save_tick(); }
	usleep(50000);
	check(is_old(n) && !beside(".unread"), "a file that won't open: nothing is written over it");
	shut = false;
	later += 15;
	check(play_on() && (usleep(50000), has_save(n)) && kept(".unread", n, -1),
	      "it opens again: the save is written, and all of the old file is beside it");
	diatom_save_shutdown();
	unkeep();
	put(n);
	shut = true;
	start(n);
	game_saves(0xf6);
	diatom_save_shutdown();
	shut = false;
	check(is_old(n) && !beside(".unread"), "nor on the way out");
	unlink(srm);
	start(n);
	game_saves(0xf7);
	diatom_save_shutdown();
	check(has_save(n) && !beside(".unread"), "no file at all is none to keep");
}

/* What a write asked for too early puts on the card */
static void stray_write(size_t n, size_t file_n)
{
	put(file_n);
	start(n);
	pthread_mutex_lock(&g_mx);
	g_pending = true;
	pthread_cond_signal(&g_cv);
	pthread_mutex_unlock(&g_mx);
	{ int was = renames, i; for (i = 0; i < 2000 && __atomic_load_n(&renames, __ATOMIC_SEQ_CST) == was; i++) usleep(1000); }
	check(is_old(file_n), "a write nobody asked for as the game starts, a file of %zu: the file is as it was", file_n);
	diatom_save_shutdown();
	check(is_old(file_n), "and after it");
}

/* The same for a battery the core has only once its game runs (late_look):
 * the writer's copy, before the first look hands it one */
static void stray_late(size_t n)
{
	int i;

	unlink(srm);
	start(0);
	ram_n = ram_then = n;
	memset(ram, 0x33, n);
	for (i = 0; i < LATE_EVERY; i++) late_look();
	check(g_staging && !memcmp(g_staging, ram, n), "a battery that comes late: the writer's copy is the RAM too");
	diatom_save_shutdown();
}

static void power_cut(size_t n, size_t file_n, long at)
{
	int olds = 0, news = 0, s;
	/* what the core gets of it, and how long the new one is */
	size_t got = at >= 0 && (size_t)at < file_n ? (size_t)at : file_n;
	bool whole = true, after = true;

	for (s = 0; s < 40; s++) {
		int st = 0;
		pid_t p;

		put(file_n);
		unlink(tmp);
		unkeep();
		fflush(stdout);
		if (!(p = fork())) {
			cut = s;
			step = 0;
			bad = at;
			start(n);
			game_saves(0xc1);
			diatom_save_shutdown();
			_exit(0);
		}
		waitpid(p, &st, 0);
		memset(ram, 0, sizeof ram);
		{ size_t i; for (i = 0; i < n; i++) ram[i] = i < got ? old_at(i) : 0xff; }
		ram_n = n;
		game_saves(0xc1);
		if (is_old(file_n)) {
			olds++;
			bad = at;
		} else if (is_saved(n, got) && (at < 0 || kept(".unread", file_n, at))) news++;
		else whole = false;
		/* The next game, on what the cut left there */
		start(n);
		game_saves(0xc2);
		diatom_save_shutdown();
		bad = -1;
		if (!is_saved(n, got) || access(tmp, F_OK) == 0) after = false;
		if (at >= 0 && !kept(".unread", file_n, at)) after = false;
		if (WEXITSTATUS(st) == 0) break;
	}
	check(whole && olds > 3 && news > 0,
	      "the power gone at each of %d steps, a file of %zu on a core's %zu%s: whole each time, "
	      "the old one %d times, the new one %d", s, file_n, n, at < 0 ? "" : ", a byte of it unreadable",
	      olds, news);
	check(after, "and the next game saves over what it left");
}

int main(void)
{
	if (!mkdtemp(dir)) { perror(dir); return 2; }
	snprintf(srm, sizeof srm, "%s/Game.srm", dir);
	snprintf(tmp, sizeof tmp, "%s.tmp", srm);

	printf("a battery save on the card:\n");
	both_ways("no file yet", 0x2000, 0);
	both_ways("a shorter file", 0x2000, 0x800);
	both_ways("a file as long", 0x2000, 0x2000);
	both_ways("a longer one (Sega CD, 72 KB on 8)", 0x2000, 0x12000);
	both_ways("one byte longer", 0x2000, 0x2001);
	both_ways("a Game Boy .sav with its clock at the end", 0x8000, 0x8030);

	/* mGBA: 128 KB asked for at load, 512 bytes once it knows the save */
	unlink(srm);
	put(0x10010);
	start(0x10000);
	ram_then = 0x200;
	game_saves(0xd1);
	check(play_on() && is_saved(0x10000, 0x10010), "a core that says less once its game runs: "
	      "all it gave at the start, then the rest of the file");
	ram_then = 0;
	game_saves(0xd2);
	diatom_save_shutdown();
	check(is_saved(0x10000, 0x10010), "and on the way out, when it says none");

	full_card(0x2000, 0x2000);
	full_card(0x2000, 0x12000);
	room_again(0x2000, 0x2000);
	room_again(0x2000, 0x12000);
	bad_spot(0x2000, 0x12000, 0x9000);
	bad_spot(0x2000, 0x2000, 0x100);
	wont_open(0x2000);
	stray_write(0x2000, 0x2000);
	stray_write(0x2000, 0x12000);
	stray_late(0x200);
	power_cut(0x2000, 0x2000, -1);
	power_cut(0x2000, 0x12000, -1);
	power_cut(0x2000, 0x2000, 0x100);
	power_cut(0x2000, 0x12000, 0x9000);
	unkeep();

	unlink(srm);
	unlink(tmp);
	rmdir(dir);
	if (fails) { printf("\n%d battery save check(s) failed\n", fails); return 1; }
	printf("\nok: a save is the core's bytes, and never less of the file than there was\n");
	return 0;
}
