/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_ALBUM_H
#define ZYPEROS_ALBUM_H

/* Album's model (DESIGN.md 11.68): the pictures of the card as the page
 * shows them. The Screenshot hotkey's (src/shotname.h names the files),
 * OpenBOR's own, and the player's in Pictures/. Pure C, no SDL: the page is
 * src/album_screen.c, the viewer src/album_view.c, and tools/album-check.c
 * holds this (make check-album). */
#include "db.h"

#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>

/* The player's own pictures, under P_CARD, to any depth */
#define ALB_PICTURES_DIR "Pictures"

/* A screenshot, a recording of a game (the same folder and the same name,
 * .mp4), and a file of the player's own */
typedef enum { ALB_SHOT, ALB_PIC, ALB_VIDEO } alb_kind;

/* One picture */
typedef struct {
	char path[256];        /* from the card's root */
	long when;             /* shot_secs' seconds; a Pictures file's from its own time */
	short owner;           /* its system's place in the list given to alb_scan, -1 for none */
	unsigned short glen;   /* how much of the file's name is the game's part, 0 for none */
	unsigned char kind, fav;
	short days;            /* in Recently Deleted: the days it has left; else 0 */
	/* A recording's: how long it is, and the size it is shown at, its
	 * pixels' shape counted (src/vidstill.h); 0 for one that is no video */
	unsigned ms;
	unsigned short vw, vh;
} alb_item;

/* Whether it is of a game, by its name: a screenshot or a recording */
static inline bool alb_of_game(const alb_item *it)
{
	return it->kind != ALB_PIC;
}

/* A file Album lists, by its name alone: a PNG or a JPEG whose name does
 * not start with a dot (a Mac leaves ._name.png beside each picture it
 * copies, and .DS_Store in each folder). */
bool alb_listed(const char *name);

/* The heading a picture is under on the Library (DESIGN.md 11.68), by how
 * far the grid is zoomed: the farther, the more a heading holds.
 *   ALB_G_DAYS    a day each, whatever its age: Today, Yesterday, the
 *                 weekday for the five before, then "December 12", with the
 *                 year for one of another year
 *   ALB_G_RECENT  those for the last 30 days, then a month each of this
 *                 year, then a year each: as it ships
 *   ALB_G_MONTHS  a month each, with the year for one of another year
 *   ALB_G_YEARS   a year each
 * By the calendar's days alone, as src/shotname.h keeps a time: never
 * through a time zone. A picture later than now is under now's. */
typedef enum { ALB_G_DAYS, ALB_G_RECENT, ALB_G_MONTHS, ALB_G_YEARS } alb_group;
typedef enum { ALB_H_TODAY, ALB_H_YESTERDAY, ALB_H_WEEKDAY, ALB_H_DAY, ALB_H_MONTH, ALB_H_YEAR } alb_head_kind;
typedef struct {
	alb_head_kind kind;
	int year, mon, day;
	int wday;          /* 0 Sunday */
	bool dated;        /* a day or a month of another year than now's: said with its year */
	long key;          /* the same for two pictures under one heading; a later heading's is larger */
} alb_head;
/* `when` and `now` as shot_secs keeps them */
void alb_head_of(long when, long now, alb_group g, alb_head *out);
/* The days a heading of its own goes back */
#define ALB_HEAD_DAYS 30

/* A system as the scan needs it: its folder under Screenshots/, "" for a
 * system with none (a group, MP4) */
typedef struct { const char *folder; } alb_sys;

/* Every listed picture of the card `card`, the newest first (a tie by
 * path), into *out, which the caller frees: each system's
 * Screenshots/<folder>/ (a folder two systems share is read once, for the
 * first), the launcher's own (Screenshots/ZyperOS, no system's), OpenBOR's
 * own (Saves/openbor/ScreenShots, system `openbor`'s; -1 for none), and
 * Pictures/ to a depth of ALB_PICTURES_DEPTH, a folder whose name starts
 * with a dot not entered. Names only, and a stat for those whose name has
 * no time (OpenBOR's, Pictures'): their time is the file's own, as a wall
 * clock. And a recording's few reads for its length. How many; 0 and *out
 * NULL for none; -1 with no memory.
 *
 * A recording cut short by a power-off or a crash (src/recproto.h, RECP_PART),
 * with no zyrec holding it any more, is made whole by the card's zyrec as its
 * folder is read, and listed with the rest, or taken off the card where there
 * is too little of it. alb_kept says which. The home counts the pictures as the
 * launcher starts, so that is when.
 *
 * It takes as long as the card has pictures (10,000 in Pictures/ are half a
 * second on the Pixel 2), so the page runs it off the frame: `stop` (NULL
 * for never) set true from another thread ends it, -1 and nothing. */
#define ALB_PICTURES_DEPTH 8
int alb_scan(const char *card, const alb_sys *sys, int nsys, int openbor, const atomic_bool *stop, alb_item **out);
/* How many alb_scan would list: the folders' names alone, no file looked at
 * and nothing sorted */
int alb_count(const char *card, const alb_sys *sys, int nsys, int openbor);
/* The path of a recording that one of these looks gave its name, from the
 * card's root: true once for each look's, the first of more */
bool alb_kept(char *rel, size_t n);
/* A picture into a list alb_scan made, at its place in the order (Restore):
 * that place, or -1 with no memory and the list as it was */
int alb_put_in(alb_item **it, int *n, const alb_item *x);

/* The Albums tab: Favorites, Pictures, Videos once there is one, a game each
 * (the game with the newest picture first; one game on two systems is two),
 * and Recently Deleted last, always. */
typedef enum { ALB_A_FAV, ALB_A_PICS, ALB_A_VIDEOS, ALB_A_GAME, ALB_A_DELETED } alb_album_kind;
typedef struct {
	alb_album_kind kind;
	short owner;           /* a game's system, as alb_item's */
	char game[128];        /* a game's part of its files' names */
	int count;
	int first;             /* its newest picture's place in the list (Recently Deleted: in `del`), -1 when empty */
} alb_album;
/* `it` as alb_scan gave it, favorites marked; `del` as alb_deleted gave it.
 * How many albums, `cap` at most. */
int alb_albums(const alb_item *it, int n, const alb_item *del, int ndel, alb_album *out, int cap);
bool alb_in_album(const alb_album *a, const alb_item *it);
/* The name of `it`'s file, after its folders */
const char *alb_base(const alb_item *it);

/* Favorites travel with the card, as a game's does: the card's database,
 * a key a picture, "album.fav:<its path>". alb_fav_load marks the list's
 * (`fav`), and drops the key of a file that is no longer on the card. */
#define ALB_FAV_KEY "album.fav:"
void alb_fav_load(db *lib, const char *card, alb_item *it, int n);
bool alb_fav_set(db *lib, alb_item *it, bool on);

/* Delete (DESIGN.md 11.68) asks nothing and loses nothing: the file moves,
 * by a rename on the same card, to .album/deleted/<its path>, and
 * .album/deleted.txt gets its line, "<day>\t<path>". It stays
 * ALB_KEEP_DAYS days. A day is shot_secs' seconds / 86400.
 *
 * The line is written before the file moves away, and taken out after the
 * file moves back, so a power-off between the two leaves a line with no
 * file, which every read drops, and never a file with no line. */
#define ALB_KEEP_DAYS    30
#define ALB_DELETED_DIR  ".album/deleted"
#define ALB_DELETED_LIST ".album/deleted.txt"
/* False, with the file where it was and the list as it was, when the card
 * will not have it. Where a file of that very path is in .album/deleted
 * already (a picture copied in again and deleted again), the one there is
 * named "<name> (2)" first, with its own day, so neither is lost. `lib` (NULL for none): its favorite goes with it. */
bool alb_delete(db *lib, const char *card, const alb_item *it, long today);
/* Back where it was; false, and nothing changed, when a file of that name
 * is there now or the card will not have it */
bool alb_restore(const char *card, const alb_item *it);
/* Off the card now */
bool alb_forever(const char *card, const alb_item *it);
/* The deleted pictures, the one deleted last first, into *out (the
 * caller's to free): each under the path it had, with the days it has left
 * (1 to ALB_KEEP_DAYS), its system not known (-1). A line with no file, one
 * that is no line, and a path that would leave the card are left out, and
 * the next write of the list drops them. How many; -1 with no memory, or
 * when the card would not give the list. */
int alb_deleted(const char *card, long today, alb_item **out);
/* Takes those whose days are over off the card; how many. Nothing while
 * the clock is not known to be right (`clock_ok` false): a handheld that
 * woke in 1970, or in 2000, must not empty it. A picture deleted on such a
 * day (its line's day before 2026, the first year src/clock.h takes as a
 * set clock) has its 30 days from this day on: its line is dated again, so
 * the day the clock comes right takes nothing.
 *
 * And no one look is enough, since a clock can be years ahead for one start:
 * a picture on its last day is marked with the day that says so, and goes on
 * a later day that still says it. One the clock takes back loses its mark.
 * Opened every day, each goes on its 30th; after months in a drawer, the day
 * after Album said "1 day left". One of a day still to come is dated again
 * the same way, by the second day that finds it so. */
int alb_purge(const char *card, long today, bool clock_ok);

#endif
