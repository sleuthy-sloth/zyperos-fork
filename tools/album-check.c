/* SPDX-License-Identifier: GPL-3.0-only */
/* Album's model (src/album.h, DESIGN.md 11.68): the files it lists, the
 * days' headings, the albums, favorites, and a deleted picture's 30 days;
 * and the grid's cells, moves and scroll (src/albumgrid.h). */
#include <fcntl.h>
#include <ftw.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "../src/album.h"
#include "../src/albumgrid.h"
#include "../src/albumkeys.h"
#include "../src/albumshow.h"
#include "../src/design.h"
#include "../src/db.h"
#include "../src/shotname.h"

static int checks, failures;

static void ck(int ok, const char *what)
{
	checks++;
	if (!ok) {
		failures++;
		fprintf(stderr, "FAIL: %s\n", what);
	}
}

static void listed(void)
{
	ck(alb_listed("a.png") && alb_listed("A.PNG") && alb_listed("b.jpg") && alb_listed("c.JPEG"),
	   "a PNG and a JPEG are listed, in capitals too");
	ck(!alb_listed(".DS_Store") && !alb_listed("._a.png") && !alb_listed(".hidden.png"),
	   "a file that starts with a dot is never listed: a Mac leaves ._name.png beside a picture");
	ck(!alb_listed("a.png.part") && !alb_listed("a.bmp") && !alb_listed("a.mp4"),
	   "nor a file of another kind, or one still being copied");
	ck(!alb_listed("png") && !alb_listed("") && !alb_listed(".png"),
	   "nor a name that is only the ending, or no name");
}

static alb_head head(int y, int mo, int d, int h, int mi, int s, long now)
{
	alb_head o;

	alb_head_of(shot_secs(y, mo, d, h, mi, s), now, ALB_G_RECENT, &o);
	return o;
}

static void days(void)
{
	long now = shot_secs(2026, 12, 22, 22, 0, 0);   /* a Tuesday */
	alb_head a, b;

	a = head(2026, 12, 22, 0, 0, 1, now);
	b = head(2026, 12, 23, 9, 0, 0, now);
	ck(a.kind == ALB_H_TODAY, "a picture of this day is under Today");
	ck(b.kind == ALB_H_TODAY && b.key == a.key, "and one from the future too: a clock that was wrong");
	a = head(2026, 12, 21, 23, 59, 59, now);
	ck(a.kind == ALB_H_YESTERDAY, "the last second of the day before is Yesterday");
	a = head(2026, 12, 19, 12, 0, 0, now);
	ck(a.kind == ALB_H_WEEKDAY && a.wday == 6, "three days ago is its weekday, a Saturday");
	a = head(2026, 12, 16, 12, 0, 0, now);
	ck(a.kind == ALB_H_WEEKDAY && a.wday == 3, "six days ago still is");
	a = head(2026, 12, 15, 12, 0, 0, now);
	ck(a.kind == ALB_H_DAY && a.mon == 12 && a.day == 15, "seven days ago is its day, December 15");
	b = head(2026, 12, 15, 1, 0, 0, now);
	ck(b.key == a.key && head(2026, 12, 14, 1, 0, 0, now).key != a.key, "one heading a day");
	a = head(2026, 11, 23, 12, 0, 0, now);
	ck(a.kind == ALB_H_DAY, "29 days ago is the last with a day of its own");
	a = head(2026, 11, 22, 12, 0, 0, now);
	b = head(2026, 11, 1, 0, 0, 0, now);
	ck(a.kind == ALB_H_MONTH && a.mon == 11 && a.year == 2026, "30 days ago is under its month");
	ck(b.kind == ALB_H_MONTH && b.key == a.key && head(2026, 10, 31, 0, 0, 0, now).key != a.key,
	   "one heading a month of this year");
	a = head(2025, 12, 30, 12, 0, 0, now);
	b = head(2025, 1, 2, 0, 0, 0, now);
	ck(a.kind == ALB_H_YEAR && a.year == 2025 && b.key == a.key, "and one a year before that");

	now = shot_secs(2027, 1, 5, 12, 0, 0);
	a = head(2026, 12, 20, 12, 0, 0, now);
	ck(a.kind == ALB_H_DAY && a.mon == 12 && a.day == 20, "across a new year, a day of the last 30 keeps its day");
	a = head(2026, 11, 30, 12, 0, 0, now);
	ck(a.kind == ALB_H_YEAR && a.year == 2026, "and an older one of last year is under its year");
}

/* A heading as another zoom of the grid groups the days */
static alb_head head_in(alb_group g, int y, int mo, int d, long now)
{
	alb_head o;

	alb_head_of(shot_secs(y, mo, d, 12, 0, 0), now, g, &o);
	return o;
}

/* Zoomed in every day has its heading, zoomed out the months do, then the
 * years, whatever their age */
static void groups(void)
{
	long now = shot_secs(2026, 12, 22, 22, 0, 0);
	alb_head a, b;

	a = head_in(ALB_G_DAYS, 2024, 3, 9, now);
	b = head_in(ALB_G_DAYS, 2024, 3, 8, now);
	ck(a.kind == ALB_H_DAY && a.day == 9 && a.mon == 3 && a.year == 2024 && a.dated && b.key < a.key,
	   "nearest: an old day has a heading of its own, with its year");
	ck(head_in(ALB_G_DAYS, 2026, 12, 22, now).kind == ALB_H_TODAY && head_in(ALB_G_DAYS, 2026, 12, 21, now).kind == ALB_H_YESTERDAY &&
	   !head_in(ALB_G_DAYS, 2026, 3, 9, now).dated, "and the new ones their words; a day of this year says no year");
	a = head_in(ALB_G_MONTHS, 2026, 12, 22, now);
	b = head_in(ALB_G_MONTHS, 2026, 12, 1, now);
	ck(a.kind == ALB_H_MONTH && a.mon == 12 && !a.dated && b.key == a.key, "farther: this month is one heading, today in it");
	a = head_in(ALB_G_MONTHS, 2025, 11, 30, now);
	ck(a.kind == ALB_H_MONTH && a.mon == 11 && a.dated && a.key != head_in(ALB_G_MONTHS, 2025, 10, 31, now).key &&
	   a.key != head_in(ALB_G_MONTHS, 2026, 11, 30, now).key, "a month of another year is its own, with its year");
	a = head_in(ALB_G_YEARS, 2026, 12, 22, now);
	ck(a.kind == ALB_H_YEAR && a.year == 2026 && a.key == head_in(ALB_G_YEARS, 2026, 1, 1, now).key &&
	   a.key > head_in(ALB_G_YEARS, 2025, 12, 31, now).key, "farthest: a heading a year, this one too");
	ck(head_in(ALB_G_MONTHS, 2027, 1, 3, now).key == head_in(ALB_G_MONTHS, 2026, 12, 22, now).key &&
	   head_in(ALB_G_YEARS, 2027, 1, 3, now).year == 2026, "a picture from the future is under now's in each");
}

/* The slideshow: a picture stays, then fades into the next, round */
static void slideshow(void)
{
	const unsigned t0 = 0xfffff000u;   /* the clock wraps on the way */
	ashow s;

	ashow_begin(&s, 3, 2, t0);
	ck(s.at == 2 && s.next == 0 && ashow_part(&s, t0) == 0, "it starts on the picture asked for, the first after the last");
	ck(!ashow_step(&s, t0 + DS_MS_HOLD_SHOW - 1, true, false) && !s.fading, "which stays its time");
	ck(!ashow_step(&s, t0 + DS_MS_HOLD_SHOW + 5000, false, false) && !s.fading, "and longer, while the next is not read");
	ck(!ashow_step(&s, t0 + DS_MS_HOLD_SHOW + 5000, true, false) && s.fading, "then it fades");
	ck(ashow_part(&s, t0 + DS_MS_HOLD_SHOW + 5000 + DS_MS_SHOW_FADE / 2) == .5f, "half way at half the time");
	ck(ashow_step(&s, t0 + DS_MS_HOLD_SHOW + 5000 + DS_MS_SHOW_FADE, true, false) && s.at == 0 && s.next == 1 && !s.fading, "and the next is on");
	ck(ashow_step(&s, t0 + 20000, false, true) && s.at == 0 && s.next == 2, "one that cannot be read is passed over");
	ck(ashow_step(&s, t0 + 20001, false, true) && s.next == 0 && !ashow_step(&s, t0 + 90000, true, false), "with none that reads, the one on stays");
	ashow_begin(&s, 1, 0, t0);
	ck(s.next == 0 && !ashow_step(&s, t0 + 60000, true, false), "one picture alone stays");
}

/* The buttons Album's shortcuts are on */
static void shortcuts(void)
{
	abk_keys k, d;
	char s[64];

	abk_default(&d);
	ck(d.key[ABK_OUT] == IN_L2 && d.key[ABK_IN] == IN_R2 &&
	   d.key[ABK_PREV] == IN_L1 && d.key[ABK_NEXT] == IN_R1, "as they ship: L2 and R2 zoom");
	abk_text(&d, s, sizeof s);
	ck(!strcmp(s, "L2 R2 L1 R1") && abk_read(&k, s) && !memcmp(&k, &d, sizeof k), "written and read back");
	ck(abk_of(&d, IN_L1) == ABK_PREV && abk_of(&d, IN_START) == -1, "what a button does, and one that does nothing");
	k = d;
	abk_give(&k, ABK_OUT, IN_START);
	ck(k.key[ABK_OUT] == IN_START && abk_of(&k, IN_L2) == -1, "a free button is given, and the old one is free");
	abk_give(&k, ABK_IN, IN_L1);
	ck(k.key[ABK_IN] == IN_L1 && k.key[ABK_PREV] == IN_R2, "one another shortcut has: the two trade");
	ck(!abk_can(IN_ACCEPT) && !abk_can(IN_BACK) && !abk_can(IN_MENU) && !abk_can(IN_SELECT) && !abk_can(IN_UP) &&
	   !abk_can(IN_X) && !abk_can(IN_Y) && abk_can(IN_START), "A, B, X, Y, MENU, SELECT and the d-pad are never one");
	abk_give(&k, ABK_IN, IN_BACK);
	abk_give(&k, ABK_IN, IN_X);
	ck(k.key[ABK_IN] == IN_L1, "nor by being given");
	ck(!abk_read(&k, "L2 L2 L1 R1") && !memcmp(&k, &d, sizeof k), "one button twice: as they ship");
	ck(!abk_read(&k, "L2 R2") && !abk_read(&k, "L2 R2 L1 X") && !abk_read(&k, NULL) && !abk_read(&k, "L2 R2 L1 R1 START") &&
	   !memcmp(&k, &d, sizeof k), "too few, too many, one that cannot be, none: as they ship");
}

/* ---- a card the check makes ------------------------------------------------ */

static char g_card[512];

static int rm_one(const char *path, const struct stat *st, int flag, struct FTW *f)
{
	(void)st; (void)flag; (void)f;
	return remove(path);
}

static void card_rm(void)
{
	if (g_card[0]) {
		chmod(g_card, 0755);
		nftw(g_card, rm_one, 16, FTW_DEPTH | FTW_PHYS);
	}
}

static void mkdirs(const char *path)
{
	char b[1024];

	snprintf(b, sizeof b, "%s", path);
	for (char *s = b + 1; *s; s++)
		if (*s == '/') { *s = 0; mkdir(b, 0755); *s = '/'; }
}

/* A file on the card, its folders made; its own time when y is not 0 */
static void put(const char *rel, int y, int mo, int d)
{
	char p[1024];
	int fd;

	snprintf(p, sizeof p, "%s/%s", g_card, rel);
	mkdirs(p);
	fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd < 0) { perror(p); exit(2); }
	if (write(fd, "x", 1) != 1) { perror(p); exit(2); }
	close(fd);
	if (y) {
		struct tm tm = { .tm_year = y - 1900, .tm_mon = mo - 1, .tm_mday = d, .tm_hour = 12, .tm_isdst = -1 };
		struct timespec ts[2] = { { mktime(&tm), 0 }, { mktime(&tm), 0 } };

		utimensat(AT_FDCWD, p, ts, 0);
	}
}

static bool on_card(const char *rel)
{
	char p[1024];

	snprintf(p, sizeof p, "%s/%s", g_card, rel);
	return access(p, F_OK) == 0;
}

static const alb_item *item(const alb_item *it, int n, const char *path)
{
	for (int i = 0; i < n; i++)
		if (!strcmp(it[i].path, path)) return &it[i];
	return NULL;
}

#define SM1 "Screenshots/SNES/Super Metroid 2026-12-22 21.40.05.png"
#define SM2 "Screenshots/SNES/Super Metroid 2026-12-21 10.00.00.png"
#define MF  "Screenshots/GBA/Metroid Fusion 2026-12-22 21.50.00.png"
#define ZY  "Screenshots/ZyperOS/ZyperOS 2026-12-20 08.00.00.png"
#define BOR "Saves/openbor/ScreenShots/He-Man - 0000.png"

static const alb_sys SYS[] = { { "SNES" }, { "GBA" }, { "OPENBOR" } };

static void scan(void)
{
	alb_item *it = (alb_item *)1;
	alb_album al[16];
	const alb_item *x;
	int n, na;

	ck(alb_scan(g_card, SYS, 3, 2, NULL, &it) == 0 && it == NULL, "a card with no Screenshots and no Pictures has none");

	put(SM1, 0, 0, 0); put(SM2, 0, 0, 0); put(MF, 0, 0, 0); put(ZY, 0, 0, 0);
	put("Screenshots/SNES/._Super Metroid 2026-12-22 21.40.05.png", 0, 0, 0);
	put("Screenshots/SNES/notes.txt", 0, 0, 0);
	put("Screenshots/Other/X 2026-12-22 10.00.00.png", 0, 0, 0);
	put("Pictures/map.jpg", 2026, 12, 2);
	put("Pictures/trip/day 1.PNG", 2026, 12, 1);
	put("Pictures/.thumbs/x.png", 2026, 12, 3);
	put(BOR, 2026, 11, 30);

	n = alb_scan(g_card, SYS, 3, 2, NULL, &it);
	ck(n == 7, "seven pictures: not the Mac's ._ file, the text file, a folder no system has, or a hidden folder");
	if (n != 7) { free(it); return; }
	ck(!strcmp(it[0].path, MF) && !strcmp(it[1].path, SM1) && !strcmp(it[2].path, SM2) && !strcmp(it[3].path, ZY),
	   "the newest first, by the time in the name");
	ck(!strcmp(it[4].path, "Pictures/map.jpg") && !strcmp(it[5].path, "Pictures/trip/day 1.PNG") && !strcmp(it[6].path, BOR),
	   "and by the file's own time where the name has none");
	ck(it[0].owner == 1 && it[0].kind == ALB_SHOT && it[0].glen == 14, "a shot has its system and its game's part");
	ck(it[1].owner == 0 && it[1].glen == 13, "of each system");
	x = item(it, n, ZY);
	ck(x && x->owner == -1 && x->kind == ALB_SHOT && x->glen == 7, "the launcher's own screens are no system's");
	x = item(it, n, "Pictures/trip/day 1.PNG");
	ck(x && x->kind == ALB_PIC && x->owner == -1 && x->glen == 0, "one of Pictures has no game, in a folder of its own too");
	x = item(it, n, BOR);
	ck(x && x->owner == 2 && x->kind == ALB_SHOT && x->glen == 6, "OpenBOR's own are OpenBOR's, by the module");

	ck(on_card("Screenshots/SNES/notes.txt") && on_card("Screenshots/Other/X 2026-12-22 10.00.00.png"),
	   "a file that is not listed is left where it is");
	na = alb_albums(it, n, NULL, 0, al, 16);
	ck(na == 7, "seven albums");
	if (na == 7) {
		ck(al[0].kind == ALB_A_FAV && al[0].count == 0 && al[0].first == -1, "Favorites first, empty");
		ck(al[1].kind == ALB_A_PICS && al[1].count == 2 && al[1].first == 4, "then Pictures, on its newest");
		ck(al[2].kind == ALB_A_GAME && !strcmp(al[2].game, "Metroid Fusion") && al[2].count == 1 && al[2].owner == 1 &&
		   !strcmp(al[3].game, "Super Metroid") && al[3].count == 2 && al[3].first == 1 &&
		   !strcmp(al[4].game, "ZyperOS") && al[4].owner == -1 && !strcmp(al[5].game, "He-Man"),
		   "then a game each, the one with the newest picture first");
		ck(al[6].kind == ALB_A_DELETED && al[6].count == 0 && al[6].first == -1, "Recently Deleted last, always");
		ck(alb_in_album(&al[3], &it[1]) && alb_in_album(&al[3], &it[2]) && !alb_in_album(&al[3], &it[0]) &&
		   alb_in_album(&al[1], &it[4]) && !alb_in_album(&al[1], &it[1]), "and each picture in its album");
	}
	free(it);

	/* Two games of one name on two systems are two albums */
	put("Screenshots/GBA/Super Metroid 2026-12-19 10.00.00.png", 0, 0, 0);
	n = alb_scan(g_card, SYS, 3, 2, NULL, &it);
	na = alb_albums(it, n, NULL, 0, al, 16);
	ck(n == 8 && na == 8, "a game of the same name on another system has an album of its own");
	free(it);
	ck(alb_albums(NULL, 0, NULL, 0, al, 16) == 3, "with no picture: Favorites, Pictures and Recently Deleted");
}

#define DEL_SM1 ".album/deleted/" SM1

/* The home's count: names alone, the same number as the scan's. A scan told
 * to stop. A picture put back in its place. */
static void counted(void)
{
	alb_item *it = NULL, x;
	atomic_bool stop = true;
	int n = alb_scan(g_card, SYS, 3, 2, NULL, &it), k = n / 2;
	bool sorted = true;

	ck(n > 3 && alb_count(g_card, SYS, 3, 2) == n, "the count of the names is the scan's");
	{
		char p[1024];
		alb_item *with = NULL;

		snprintf(p, sizeof p, "%s/Pictures/link.png", g_card);
		ck(symlink("/etc/hosts", p) == 0 && alb_scan(g_card, SYS, 3, 2, NULL, &with) == n && alb_count(g_card, SYS, 3, 2) == n, "a link is not a picture");
		free(with);
		remove(p);
	}
	x = it[k];
	memmove(&it[k], &it[k + 1], (size_t)(n - k - 1) * sizeof *it);
	n--;
	ck(alb_put_in(&it, &n, &x) == k && !strcmp(it[k].path, x.path), "a picture comes back to the place it had");
	x.when = 0;
	ck(alb_put_in(&it, &n, &x) == n - 1, "the oldest to the end");
	x.when = shot_secs(2090, 1, 1, 0, 0, 0);
	ck(alb_put_in(&it, &n, &x) == 0, "the newest to the front");
	for (int i = 1; i < n; i++) sorted = sorted && it[i - 1].when >= it[i].when;
	ck(sorted, "and the stream is in order");
	free(it);
	it = NULL;
	n = 0;
	ck(alb_put_in(&it, &n, &x) == 0 && n == 1, "one into none");
	free(it);
	ck(alb_scan(g_card, SYS, 3, 2, &stop, &it) == -1 && it == NULL, "a scan told to stop gives nothing");
}

static void favorites_and_deleted(void)
{
	char p[1024];
	alb_item *it = NULL, *del = NULL;
	alb_item sm1;
	long D = shot_secs(2026, 12, 22, 22, 0, 0) / 86400;
	int n, nd;
	db *lib;
	FILE *f;

	snprintf(p, sizeof p, "%s/lib.db", g_card);
	lib = db_open(p, DB_LIBRARY);
	ck(lib != NULL, "the card's database opens");
	if (!lib) return;

	/* Favorites */
	n = alb_scan(g_card, SYS, 3, 2, NULL, &it);
	sm1 = *item(it, n, SM1);
	ck(alb_fav_set(lib, &it[item(it, n, SM1) - it], true) && item(it, n, SM1)->fav, "a favorite is marked");
	free(it);
	n = alb_scan(g_card, SYS, 3, 2, NULL, &it);
	alb_fav_load(lib, g_card, it, n);
	{
		int favs = 0;

		for (int i = 0; i < n; i++) favs += it[i].fav;
		ck(item(it, n, SM1)->fav && favs == 1, "and read back on a new scan: that one and no other");
	}
	db_set_int(lib, "album.fav:Screenshots/SNES/gone 2026-01-01 00.00.00.png", 1);
	alb_fav_load(lib, g_card, it, n);
	ck(!db_has(lib, "album.fav:Screenshots/SNES/gone 2026-01-01 00.00.00.png"), "a favorite of a file that is gone is dropped");
	/* A system with no games now: its folder is not read, its pictures are
	 * there all the same, and so are their hearts */
	{
		alb_item *few = NULL;
		int m = alb_scan(g_card, SYS + 1, 0, -1, NULL, &few);

		alb_fav_load(lib, g_card, few, m);
		free(few);
		ck(db_has(lib, "album.fav:" SM1), "a favorite whose system is not read now keeps its mark");
		/* A folder the card would not give is not one with no files */
		snprintf(p, sizeof p, "%s/Screenshots", g_card);
		chmod(p, 0);
		alb_fav_load(lib, g_card, NULL, 0);
		chmod(p, 0755);
		ck(db_has(lib, "album.fav:" SM1), "nor is one dropped for a folder that cannot be read");
	}
	ck(alb_fav_set(lib, &it[item(it, n, SM1) - it], false) && !db_has(lib, "album.fav:" SM1), "taken off, its key is gone");
	alb_fav_set(lib, &it[item(it, n, SM1) - it], true);
	free(it);

	/* Delete */
	ck(alb_delete(lib, g_card, &sm1, D), "Delete moves a picture");
	ck(on_card(DEL_SM1) && !on_card(SM1), "to .album/deleted, under its own path");
	ck(!db_has(lib, "album.fav:" SM1), "and it is no favorite any more");
	n = alb_scan(g_card, SYS, 3, 2, NULL, &it);
	ck(n == 7 && !item(it, n, SM1), "the Library has one fewer");
	free(it);
	nd = alb_deleted(g_card, D, &del);
	ck(nd == 1 && !strcmp(del[0].path, SM1) && del[0].days == 30 && del[0].kind == ALB_SHOT && del[0].glen == 13,
	   "Recently Deleted has it, with 30 days left");
	free(del);
	nd = alb_deleted(g_card, D + 29, &del);
	ck(nd == 1 && del[0].days == 1, "one day left on the 29th day after");
	free(del);
	nd = alb_deleted(g_card, D - 3, &del);
	ck(nd == 1 && del[0].days == 30, "a clock that went back never shows more than 30");
	free(del);

	/* Restore */
	put(SM1, 0, 0, 0);
	ck(!alb_restore(g_card, &sm1) && on_card(DEL_SM1) && on_card(SM1), "Restore over a file of that name is refused, and both stay");
	snprintf(p, sizeof p, "%s/%s", g_card, SM1);
	remove(p);
	ck(alb_restore(g_card, &sm1) && on_card(SM1) && !on_card(DEL_SM1), "Restore puts it back where it was");
	ck(alb_deleted(g_card, D, &del) == 0 && del == NULL, "and Recently Deleted is empty again");

	/* The 30 days */
	alb_delete(lib, g_card, &sm1, D);
	ck(alb_purge(g_card, D + 29, true) == 0 && on_card(DEL_SM1), "nothing goes before its 30 days are over");
	ck(alb_purge(g_card, D + 30, false) == 0 && on_card(DEL_SM1), "nor ever while the clock is not known to be right");
	ck(alb_purge(g_card, D + 30, true) == 1 && !on_card(DEL_SM1), "then it is taken off the card");
	ck(alb_deleted(g_card, D + 30, &del) == 0, "and off the list");
	/* One start under a clock years ahead, then the right one */
	put(SM1, 0, 0, 0);
	alb_delete(lib, g_card, &sm1, D);
	ck(alb_purge(g_card, D + 2000, true) == 0 && on_card(DEL_SM1), "a clock that jumped ahead empties nothing at its first look");
	ck(alb_purge(g_card, D + 3, true) == 0 && alb_purge(g_card, D + 28, true) == 0 && on_card(DEL_SM1), "and leaves no trace once it is right");
	nd = alb_deleted(g_card, D + 28, &del);
	ck(nd == 1 && del[0].days == 2, "its days as they were");
	free(del);
	ck(alb_purge(g_card, D + 90, true) == 0 && on_card(DEL_SM1), "a handheld put away for months says 1 day first");
	ck(alb_purge(g_card, D + 90, true) == 0 && alb_purge(g_card, D + 91, true) == 1 && !on_card(DEL_SM1), "and lets it go the day after");
	/* A clock some days behind does not make the 30 days shorter */
	put(SM1, 0, 0, 0);
	alb_delete(lib, g_card, &sm1, D);
	ck(alb_purge(g_card, D - 20, true) == 0, "a look under a clock behind");
	nd = alb_deleted(g_card, D + 5, &del);
	ck(nd == 1 && del[0].days == 25, "leaves the day it was deleted on");
	free(del);
	alb_restore(g_card, &sm1);
	/* A list the card would not give is not an empty one */
	put(SM1, 0, 0, 0);
	alb_delete(lib, g_card, &sm1, D);
	snprintf(p, sizeof p, "%s/.album/deleted.txt", g_card);
	chmod(p, 0);
	{
		alb_item other = { .path = "Pictures/another.png", .kind = ALB_PIC, .owner = -1 };

		put(other.path, 2026, 12, 1);
		ck(alb_deleted(g_card, D, &del) == -1, "a list that cannot be read is said to be so");
		ck(!alb_delete(lib, g_card, &other, D) && on_card(other.path), "and nothing is deleted over it");
		chmod(p, 0644);
		ck(alb_deleted(g_card, D, &del) == 1 && !strcmp(del[0].path, SM1), "what it had is still there");
		free(del);
		snprintf(p, sizeof p, "%s/%s", g_card, other.path);
		remove(p);
	}
	/* Nor is a file in a folder it would not open gone */
	snprintf(p, sizeof p, "%s/.album/deleted/Screenshots", g_card);
	chmod(p, 0);
	ck(alb_purge(g_card, D + 1, true) == 0, "a look with the folder shut");
	chmod(p, 0755);
	ck(alb_deleted(g_card, D, &del) == 1, "keeps its line");
	free(del);
	alb_restore(g_card, &sm1);

	/* A second file of the same name deleted: both are kept, each with its
	 * own day, the first under a name of its own */
	{
		alb_item mp = { .path = "Pictures/twice.png", .kind = ALB_PIC, .owner = -1 };

		put(mp.path, 2026, 12, 1);
		alb_delete(lib, g_card, &mp, D - 20);
		put(mp.path, 2026, 12, 2);
		ck(alb_delete(lib, g_card, &mp, D) && on_card(".album/deleted/Pictures/twice.png") && on_card(".album/deleted/Pictures/twice (2).png"),
		   "a second Delete of one name loses neither file");
		nd = alb_deleted(g_card, D, &del);
		ck(nd == 2 && !strcmp(del[0].path, mp.path) && del[0].days == 30 && !strcmp(del[1].path, "Pictures/twice (2).png") && del[1].days == 10,
		   "each with the days of its own Delete");
		ck(nd == 2 && alb_restore(g_card, &del[1]) && on_card("Pictures/twice (2).png"), "and the first comes back beside it");
		free(del);
		ck(alb_purge(g_card, D + 29, true) == 0 && alb_purge(g_card, D + 30, true) == 1 && !on_card(".album/deleted/Pictures/twice.png"),
		   "the 30 days are the second one's");
		snprintf(p, sizeof p, "%s/Pictures/twice (2).png", g_card);
		remove(p);
	}
	/* The same of a screenshot, and of one of OpenBOR's: a name Album knows */
	{
		static const char *const TWICE[][2] = {
			{ "Screenshots/SNES/Twice (USA) 2026-12-01 10.00.00.png", "Screenshots/SNES/Twice (USA) (2) 2026-12-01 10.00.00.png" },
			{ "Saves/openbor/ScreenShots/Twice - 0003.png", "Saves/openbor/ScreenShots/Twice (2) - 0003.png" },
		};

		for (int i = 0; i < 2; i++) {
			alb_item mv = { .kind = ALB_SHOT, .owner = -1 };

			snprintf(mv.path, sizeof mv.path, "%s", TWICE[i][0]);
			put(mv.path, 2026, 12, 1);
			alb_delete(lib, g_card, &mv, D - 1);
			put(mv.path, 2026, 12, 1);
			alb_delete(lib, g_card, &mv, D);
			nd = alb_deleted(g_card, D, &del);
			ck(nd == 2 && !strcmp(del[1].path, TWICE[i][1]) && del[1].kind == del[0].kind && del[1].days == 29,
			   "the first of two is still in the list, as what it is");
			for (int k = 0; k < nd; k++) alb_forever(g_card, &del[k]);
			free(del);
		}
	}
	/* A list saved by a Windows editor: its lines end in CR and LF */
	put(SM1, 0, 0, 0);
	alb_delete(lib, g_card, &sm1, D);
	snprintf(p, sizeof p, "%s/.album/deleted.txt", g_card);
	f = fopen(p, "w");
	fprintf(f, "%ld\t%s\r\n", D, SM1);
	fclose(f);
	nd = alb_deleted(g_card, D, &del);
	ck(nd == 1 && !strcmp(del[0].path, SM1), "a list with Windows line ends is read");
	free(del);
	alb_restore(g_card, &sm1);

	/* Delete Forever */
	put(SM1, 0, 0, 0);
	alb_delete(lib, g_card, &sm1, D);
	sm1.days = 30;
	ck(alb_forever(g_card, &sm1) && !on_card(DEL_SM1) && alb_deleted(g_card, D, &del) == 0, "Delete Forever takes it off at once");

	/* Deleted while the clock was not set (1970), and the clock set after:
	 * its 30 days start the day the clock is right */
	put(SM1, 0, 0, 0);
	alb_delete(lib, g_card, &sm1, 5);
	ck(alb_purge(g_card, D, true) == 0 && on_card(DEL_SM1), "one deleted under a clock not set stays the day the clock is right");
	nd = alb_deleted(g_card, D, &del);
	ck(nd == 1 && del[0].days == 30, "its 30 days start that day");
	free(del);
	ck(alb_purge(g_card, D + 29, true) == 0 && alb_purge(g_card, D + 30, true) == 1 && !on_card(DEL_SM1),
	   "and are over 30 days after it");
	/* ...and under a clock that ran ahead */
	put(SM1, 0, 0, 0);
	alb_delete(lib, g_card, &sm1, D + 4000);
	ck(alb_purge(g_card, D, true) == 0 && alb_purge(g_card, D + 1, true) == 0 && alb_purge(g_card, D + 30, true) == 0 &&
	   alb_purge(g_card, D + 31, true) == 1 && !on_card(DEL_SM1), "one deleted under a clock that ran ahead does not wait for that day");

	/* A list someone changed on a computer */
	put(SM1, 0, 0, 0);
	alb_delete(lib, g_card, &sm1, D);
	snprintf(p, sizeof p, "%s/.album/deleted.txt", g_card);
	f = fopen(p, "a");
	fprintf(f, "%ld\tScreenshots/SNES/never there 2026-01-01 00.00.00.png\n", D);
	fprintf(f, "not a line\n%ld\t../outside.png\n%ld\t/etc/passwd.png\n%ld\tPictures/a/../../x.png\n", D, D, D);
	fclose(f);
	nd = alb_deleted(g_card, D, &del);
	ck(nd == 1 && !strcmp(del[0].path, SM1), "a line with no file, a line that is no line, and a path that leaves the card are left out");
	free(del);
	alb_restore(g_card, &sm1);
	f = fopen(p, "r");
	ck(f && fgetc(f) == EOF, "and the next write of the list drops them");
	if (f) fclose(f);

	/* A card that cannot be written */
	if (geteuid() != 0) {
		snprintf(p, sizeof p, "%s/.album", g_card);
		nftw(p, rm_one, 16, FTW_DEPTH | FTW_PHYS);
		chmod(g_card, 0555);
		ck(!alb_delete(lib, g_card, &sm1, D) && on_card(SM1) && !on_card(".album"),
		   "a card that cannot be written: Delete says no, the picture stays, no list is made");
		chmod(g_card, 0755);
	}
	db_close(lib);
}

static bool cell_is(const alb_layout *l, int i, int x, int y, int w, int h, int row, int col)
{
	const alb_cell *c = &l->cell[i];

	return c->x == x && c->y == y && c->w == w && c->h == h && c->row == row && c->col == col;
}

static void grid(void)
{
	static const long KEYS[] = { 1, 1, 1, 1, 1, 1, 2 };
	alb_layout l = { 0 }, big = { 0 };
	long *k;
	int first, last, w, h;

	/* The Library on a 1024 x 768 canvas: five in a row, 174 wide, 6 apart */
	ck(alb_lay_photos(KEYS, 7, false, 174, 1024, 768, &l) && l.n == 7 && l.cols == 5 && l.nhead == 2 && l.view_h == 500,
	   "seven pictures under two headings, five in a row");
	ck(cell_is(&l, 0, 65, 50, 174, 174, 0, 0) && l.cell[1].x == 245 && l.cell[4].x == 785 && l.head[0].y == 0 && l.head[0].item == 0,
	   "the first row under its heading");
	ck(cell_is(&l, 5, 65, 230, 174, 174, 1, 0), "the sixth starts a second row");
	ck(l.head[1].y == 416 && l.head[1].item == 6 && cell_is(&l, 6, 65, 466, 174, 174, 2, 0) && l.height == 654,
	   "the next heading after a part's last row, its picture under it");
	ck(alb_move(&l, 4, 1, 0) == 5 && alb_move(&l, 0, -1, 0) == -1 && alb_move(&l, 6, 1, 0) == -1,
	   "Right goes on to the next row, and the ends are ends");
	ck(alb_move(&l, 4, 0, 1) == 5 && alb_move(&l, 5, 0, 1) == 6 && alb_move(&l, 6, 0, 1) == -1 && alb_move(&l, 6, 0, -1) == 5 &&
	   alb_move(&l, 5, 0, -1) == 0 && alb_move(&l, 2, 0, -1) == -1,
	   "Down and Up keep the column, or take the last of a shorter row");
	ck(alb_aim(&l, 6, 0) == 152 && alb_aim(&l, 0, 152) == 0 && alb_aim(&l, 5, 0) == 0 && alb_aim(&l, 5, 152) == 152,
	   "the scroll moves only as far as it must");
	ck(alb_head_at(&l, 0) == -1 && alb_head_at(&l, 60) == 0 && alb_head_at(&l, 430) == 1,
	   "the heading that has scrolled away");
	alb_window(&l, 0, &first, &last);
	ck(first == 0 && last == 6, "every cell near the window is in it");
	alb_lay_free(&l);

	/* An album: no headings */
	ck(alb_lay_photos(KEYS, 7, true, 174, 1024, 768, &l) && l.nhead == 0 && cell_is(&l, 0, 65, 14, 174, 174, 0, 0) &&
	   cell_is(&l, 5, 65, 194, 174, 174, 1, 0) && alb_head_at(&l, 300) == -1, "a grid with no headings");
	alb_lay_free(&l);
	ck(alb_lay_photos(KEYS, 2, false, 174, 1024, 768, &l) && alb_aim(&l, 1, 77) == 0, "a grid shorter than the window never scrolls");
	alb_lay_free(&l);
	ck(alb_lay_photos(NULL, 0, false, 174, 1024, 768, &l) && l.n == 0 && alb_move(&l, 0, 1, 0) == -1, "nothing to lay out is no error");
	alb_lay_free(&l);

	/* A wider canvas (1368 x 768) fills its width with more of them */
	ck(alb_lay_photos(KEYS, 7, true, 174, 1368, 768, &l) && l.cols == 7 && cell_is(&l, 0, 64, 14, 172, 172, 0, 0) && l.cell[6].x == 64 + 6 * 178,
	   "a wide screen has seven in a row");
	alb_lay_free(&l);
	/* A taller one (1024 x 1024) has a taller window */
	ck(alb_lay_photos(KEYS, 7, false, 174, 1024, 1024, &l) && l.view_h == 756 && alb_aim(&l, 6, 0) == 0, "a square screen has a taller window");
	alb_lay_free(&l);

	/* Its zooms on a 1024 canvas: 3, 5, 7 and 10 in a row, filling it */
	{
		static const int COLS[ALB_ZOOMS] = { 3, 5, 7, 10 }, WIDE[ALB_ZOOMS] = { 294, 174, 122, 84 };

		for (int z = 0; z < ALB_ZOOMS; z++) {
			ck(alb_lay_photos(KEYS, 7, false, alb_zoom_tile(z), 1024, 768, &l) && l.cols == COLS[z] && l.cell[0].w == WIDE[z] &&
			   l.cell[0].h == WIDE[z] && l.cell[COLS[z] > 6 ? 5 : COLS[z] - 1].x + WIDE[z] <= 1024 - 64, "a zoom's pictures in a row");
			alb_lay_free(&l);
		}
	}

	/* A picture zoomed in the viewer: a whole number of times the size it
	 * fits at, and how far it moves from its middle */
	alb_zoom_fit(256, 224, 640, 480, true, 2, &w, &h);
	ck(w == 1024 && h == 896 && alb_pan_most(w, 640) == 192 && alb_pan_most(h, 480) == 208, "a SNES shot at twice its 2x");
	alb_zoom_fit(4000, 3000, 640, 480, false, 3, &w, &h);
	ck(w == 1920 && h == 1440, "a photo at three times the screen");
	alb_zoom_fit(100, 1000, 640, 480, false, 2, &w, &h);
	ck(w == 96 && h == 960 && alb_pan_most(w, 640) == 0, "a tall one moves up and down alone");

	/* The albums: four in a row, 206 x 154, 24 apart, a name under each */
	ck(alb_lay_albums(6, 1024, 768, &l) && l.cols == 4 && l.albums && cell_is(&l, 0, 64, 14, 206, 154, 0, 0) &&
	   l.cell[3].x == 754 && cell_is(&l, 4, 64, 232, 206, 154, 1, 0), "six albums, four in a row");
	ck(alb_move(&l, 3, 1, 0) == 4 && alb_move(&l, 1, 0, 1) == 5 && alb_move(&l, 3, 0, 1) == 5, "and their moves");
	alb_lay_free(&l);
	ck(alb_lay_albums(13, 1024, 768, &l) && alb_aim(&l, 12, 0) == l.cell[12].y + 154 + 60 - 500, "an album keeps the room of its name under it");
	alb_lay_free(&l);

	/* Many: only the cells near the window */
	k = calloc(500, sizeof *k);
	ck(alb_lay_photos(k, 500, true, 174, 1024, 768, &big), "500 pictures");
	alb_window(&big, 5000, &first, &last);
	ck(first > 0 && last < 499 && last - first <= 45 && big.cell[first].y + 174 >= 5000 - 174 && big.cell[last].y <= 5500 + 174,
	   "only the cells within a picture of the window");
	alb_lay_free(&big);
	free(k);

	/* A picture in a room */
	alb_fit(256, 224, 640, 480, true, &w, &h);
	ck(w == 512 && h == 448, "a Super Nintendo shot on the Pixel 2: twice its size");
	alb_fit(160, 144, 1024, 768, true, &w, &h);
	ck(w == 800 && h == 720, "a Game Boy shot on the Brick: five times");
	alb_fit(4000, 3000, 640, 480, false, &w, &h);
	ck(w == 640 && h == 480, "a photo is fitted");
	alb_fit(3000, 4000, 640, 480, false, &w, &h);
	ck(w == 360 && h == 480, "a tall one by its height");
	alb_fit(800, 600, 640, 480, true, &w, &h);
	ck(w == 640 && h == 480, "a shot larger than the screen is fitted too");
	alb_fit(0, 0, 640, 480, true, &w, &h);
	ck(w == 0 && h == 0, "and a picture of no size is nothing");
}

static void many(void)
{
	char rel[256];
	struct timespec t0, t1;
	alb_item *it = NULL;
	int n, ok = 1;

	for (int i = 0; i < 10000; i++) {
		snprintf(rel, sizeof rel, "Screenshots/GBA/Game %03d 20%02d-%02d-%02d %02d.%02d.%02d.png",
		         i % 250, 20 + i / 2000, 1 + (i / 200) % 10, 1 + (i / 10) % 20, i % 10, i % 60, (i * 7) % 60);
		put(rel, 0, 0, 0);
	}
	clock_gettime(CLOCK_MONOTONIC, &t0);
	n = alb_scan(g_card, SYS, 3, 2, NULL, &it);
	clock_gettime(CLOCK_MONOTONIC, &t1);
	for (int i = 1; i < n; i++)
		if (it[i - 1].when < it[i].when) ok = 0;
	ck(n >= 10000 && ok, "10,000 pictures in one folder: all of them, in order");
	fprintf(stderr, "album: %d pictures read in %.0f ms\n", n,
	        (t1.tv_sec - t0.tv_sec) * 1e3 + (t1.tv_nsec - t0.tv_nsec) / 1e6);
	ck((t1.tv_sec - t0.tv_sec) * 1e3 + (t1.tv_nsec - t0.tv_nsec) / 1e6 < 2000, "in under two seconds here");
	free(it);
}

int main(void)
{
	snprintf(g_card, sizeof g_card, "%s/album-check-XXXXXX", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
	if (!mkdtemp(g_card)) { perror("mkdtemp"); return 2; }
	atexit(card_rm);
	listed();
	days();
	groups();
	shortcuts();
	slideshow();
	scan();
	counted();
	favorites_and_deleted();
	grid();
	many();
	printf("album: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
