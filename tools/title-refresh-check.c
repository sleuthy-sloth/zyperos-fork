/* SPDX-License-Identifier: GPL-3.0-only */
/* Actual main.c sort, refresh and scrape-exit hooks; only view resources and
 * scrape transport are stubbed. This needs no window, network or device. */
#include "../src/library.h"
#include "../src/pico8.h"
#include "../src/sort.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utime.h>

#define CFG_MAX_SYSTEMS 4
typedef struct { char folder[64], tag[16]; } system_cfg;
typedef struct { int cursor; } coverflow;
/* A shelf with folders (src/shelfdir.h) has every game in `all` and its
 * folders first in `list`; these have none */
typedef struct { game_list list; game_list *all; int *owner; game_entry **ref; int sort, cursor, dropped, nfold; coverflow cf;
                 bool fav_first; int fav_from, nfav; } sysview;
typedef struct { struct { int count; system_cfg systems[4]; } sys; sysview view[4]; int parked; int sys_cursor; bool running; } app;
/* src/app.h's: the home's shelves and the systems turned off it (app.parked) */
static inline int sys_kept(const app *a) { return a->sys.count + a->parked; }
/* src/app.h's: every game of a system, its folders' too */
static inline game_list *sys_games(sysview *v) { return v->all ? v->all : &v->list; }
/* src/app.h's: a shelf's game, on All Games where its place says */
static inline game_entry *sv_game(const sysview *v, int i) { return v->ref ? v->ref[i] : &v->list.items[i]; }
typedef enum { MENU_STAY, MENU_CHANGED, MENU_FAILED } menu_result;
static int failures;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %d: %s\n", __LINE__, #c); failures++; } } while (0)
/* The card's Roms, where sort_shelf reads an added time a scan left unknown */
static char roms[] = "/tmp/zyperos-added-XXXXXX";
static const char *P_ROMS = roms;
static void dated(const char *rel, bool dir, long when)
{
	char path[512]; struct utimbuf t = { (time_t)when, (time_t)when };
	snprintf(path, sizeof path, "%s/%s", roms, rel);
	if (dir) CHECK(mkdir(path, 0700) == 0);
	else { FILE *f = fopen(path, "wb"); CHECK(f != NULL); if (f) fclose(f); }
	CHECK(utime(path, &t) == 0);
}
static bool is_mp4(const system_cfg *s) { return !strcmp(s->tag, "MP4"); }
/* Where a game is (src/card2_shelf.h): every game here is the system card's */
static const char *game_roms_root(const system_cfg *s, const game_entry *g) { (void)s; (void)g; return P_ROMS; }
static const char *game_folder(const system_cfg *s, const game_entry *g) { (void)g; return s->folder; }
static void mp4_order_view(sysview *v) { (void)v; failures++; }
/* The Screenshots shelf's own order (src/shots_screen.h): no shelf here is it */
static bool shots_shelf(app *a, int s) { (void)a; (void)s; return false; }
static void shots_sort(app *a, int s) { (void)a; (void)s; failures++; }
static int shelf_owner(app *a, int s, int i) { return a->view[s].owner ? a->view[s].owner[i] : s; }
/* All Games' places (src/shelfbuild.h), stubbed: when they are read before a
 * system's games move, and how often they follow once they have */
static int marks, follows;
static bool held;
static void allgames_mark(const app *a) { (void)a; marks++; }
static void allgames_hold(bool hold) { held = hold; }
static void allgames_follow(app *a) { (void)a; if (!held) follows++; }
static void free_view_textures(sysview *v) { v->dropped++; }
static void cf_reset(coverflow *cf, int cursor) { cf->cursor = cursor; }
/* The shelf told the card's media changed (src/snapshelf.h), stubbed */
static int media_changes;
static void snapshelf_media_changed(void) { media_changes++; }
/* MENU > Scraper's page (scp_page), stubbed: it ran once, and named a game
 * the way a run does, in the library alone */
static int pages_run;
static void scp_page(app *a, const char *only)
{
	game_meta m = {0};
	(void)a;
	pages_run++;
	strcpy(m.title, "Alpha");
	CHECK(db_game_set(db_lib(), only, "same.zip", &m));
}
/* Splore's pin on the PICO-8 shelf (src/pico8.c), stubbed: which games it
 * was handed, after the sort */
static int pins;
static const game_entry *pinned;
void splore_pin(game_entry *items, int n) { pins++; pinned = n > 0 ? items : NULL; }
/* Splore's own file (src/pico8.c), stubbed: none here */
bool splore_file(const char *file) { (void)file; return false; }
/* Favorites First (src/main.c), stubbed: no shelf here has it on, and no
 * game is a favorite (check-sort and check-favfirst hold the split) */
static bool fav_first_offered(app *a, int s) { (void)a; (void)s; return false; }
bool fav_is(const char *tag, const char *file) { (void)tag; (void)file; return false; }
#include "title-refresh-hooks.h"

static void put(game_entry *e, const char *name, const char *file)
{
	memset(e, 0, sizeof *e); strcpy(e->name, name); strcpy(e->title, name); strcpy(e->file, file);
}
int main(void)
{
	app a = {0};
	game_entry nes[2], snes[1], fav[3], mp4[1];
	int owners[3] = {1, 2, 1};
	CHECK(db_init(":memory:", ":memory:", NULL));
	a.sys.count = 4; a.sys_cursor = 0;
	strcpy(a.sys.systems[0].tag, "FAV");
	strcpy(a.sys.systems[1].tag, "NES"); strcpy(a.sys.systems[1].folder, "NES");
	strcpy(a.sys.systems[2].tag, "SNES"); strcpy(a.sys.systems[2].folder, "SNES");
	strcpy(a.sys.systems[3].tag, "MP4");
	a.view[0].list = (game_list){.items = fav, .count = 3}; a.view[0].owner = owners;
	a.view[1].list = (game_list){.items = nes, .count = 2};
	a.view[2].list = (game_list){.items = snes, .count = 1};
	a.view[3].list = (game_list){.items = mp4, .count = 1};
	/* Same filename on two systems. Refresh and movement must retain owners. */
	for (int outcome = 0; outcome < 3; outcome++) {
		game_meta empty = {0}; strcpy(empty.title, "Zulu");
		CHECK(db_game_set(db_lib(), "NES", "same.zip", &empty));
		put(&nes[0], "Middle", "middle.zip"); put(&nes[1], "Zulu", "same.zip");
		put(&snes[0], "Zulu", "same.zip");
		put(&mp4[0], "Artist", "album"); strcpy(mp4[0].title, "Album");
		fav[0] = nes[0]; fav[1] = snes[0]; fav[2] = nes[1];
		owners[0] = 1; owners[1] = 2; owners[2] = 1;
		a.view[0].cursor = 2; a.view[1].cursor = 1;
		scraper_page(&a, "NES");
		CHECK(pages_run == outcome + 1);
		CHECK(media_changes == outcome + 1); /* the focused game's snap looked for again */
		CHECK(a.view[0].cursor == 0 && a.view[1].cursor == 0);
		CHECK(owners[0] == 1 && !strcmp(fav[0].file, "same.zip") && !strcmp(fav[0].title, "Alpha"));
		CHECK(!strcmp(snes[0].title, "Zulu") && !strcmp(mp4[0].title, "Album"));
		CHECK(!strcmp(nes[0].name, "Zulu") && !strcmp(nes[0].file, "same.zip"));
		CHECK(a.view[0].cf.cursor == 0 && a.view[1].cf.cursor == 0);
		CHECK(a.view[0].dropped == outcome + 1 && a.view[1].dropped == outcome + 1);
		CHECK(a.view[2].dropped == 0 && a.view[3].dropped == 0);
		refresh_game_titles(&a);
		CHECK(a.view[0].dropped == outcome + 1); /* unchanged labels do not churn textures */
	}
	/* Two dumps of one game named alike by a download (2026-11-23, drmoze's
	 * TurboGrafx-16: "Bonk's Adventure" twice): told apart by their regions
	 * on their shelf, and Favorites shows each as its shelf does */
	{
		game_entry pce[3], pfav[2];
		int pown[2] = {1, 1};
		app b = {0};
		game_meta bonk = {0};

		strcpy(bonk.title, "Bonk's Adventure");
		CHECK(db_game_set(db_lib(), "PCE", "Bonk's Adventure (USA).pce", &bonk));
		CHECK(db_game_set(db_lib(), "PCE", "PC Genjin (Japan).pce", &bonk));
		b.sys.count = 2;
		strcpy(b.sys.systems[0].tag, "FAV");
		strcpy(b.sys.systems[1].tag, "PCE"); strcpy(b.sys.systems[1].folder, "PCE");
		put(&pce[0], "Bonk's Adventure (USA)", "Bonk's Adventure (USA).pce");
		put(&pce[1], "Boxyboy (USA)", "Boxyboy (USA).pce");
		put(&pce[2], "PC Genjin (Japan)", "PC Genjin (Japan).pce");
		b.view[1].list = (game_list){.items = pce, .count = 3};
		pfav[0] = pce[2]; pfav[1] = pce[0];
		b.view[0].list = (game_list){.items = pfav, .count = 2}; b.view[0].owner = pown;
		refresh_game_titles(&b);
		CHECK(!strcmp(pce[0].title, "Bonk's Adventure (Japan)") && !strcmp(pce[0].file, "PC Genjin (Japan).pce"));
		CHECK(!strcmp(pce[1].title, "Bonk's Adventure (USA)") && !strcmp(pce[1].file, "Bonk's Adventure (USA).pce"));
		CHECK(!strcmp(pce[2].title, "Boxyboy"));
		CHECK(!strcmp(pfav[0].title, "Bonk's Adventure (Japan)") || !strcmp(pfav[0].title, "Bonk's Adventure (USA)"));
		CHECK(!strcmp(pfav[1].title, "Bonk's Adventure (Japan)") || !strcmp(pfav[1].title, "Bonk's Adventure (USA)"));
		CHECK(strcmp(pfav[0].title, pfav[1].title) != 0);
		/* Again, nothing new: nothing changes, no texture dropped */
		{
			int dropped = b.view[1].dropped;

			refresh_game_titles(&b);
			CHECK(b.view[1].dropped == dropped && !strcmp(pce[0].title, "Bonk's Adventure (Japan)"));
		}
		/* The Japanese one named its own: the US one is "Bonk's Adventure" again */
		strcpy(bonk.title, "PC Genjin");
		CHECK(db_game_set(db_lib(), "PCE", "PC Genjin (Japan).pce", &bonk));
		refresh_game_titles(&b);
		CHECK(!strcmp(pce[0].title, "Bonk's Adventure") && !strcmp(pce[1].title, "Boxyboy") &&
		      !strcmp(pce[2].title, "PC Genjin"));
	}
	/* All Games (DESIGN.md 11.88): its games are its systems' own, in
	 * places. A new name on a system shows in it with nothing copied, its
	 * places follow once however many systems changed, and the refresh
	 * leaves the shelf itself alone */
	{
		game_entry gb[2], gg[2], ggdir[2], gone;
		game_entry *ref[5] = {&gb[0], &gb[1], &gg[0], &gg[1], &gone};
		int own[5] = {1, 1, 2, 2, 1};
		game_list ggall = {.items = gg, .count = 2};
		app c = {0};
		game_meta g = {0};

		c.sys.count = 3;
		strcpy(c.sys.systems[0].tag, "ALL");
		strcpy(c.sys.systems[1].tag, "GB"); strcpy(c.sys.systems[1].folder, "GB");
		strcpy(c.sys.systems[2].tag, "GG"); strcpy(c.sys.systems[2].folder, "GG");
		put(&gb[0], "One", "one.gb"); put(&gb[1], "Two", "two.gb");
		put(&gg[0], "Four", "four.gg"); put(&gg[1], "Three", "three.gg");
		/* A place its system's list does not have: named again only if
		 * the refresh read All Games itself */
		put(&gone, "Gone", "gone.gb");
		strcpy(g.title, "Named");
		CHECK(db_game_set(db_lib(), "GB", "gone.gb", &g));
		c.view[0].ref = ref; c.view[0].owner = own; c.view[0].list.count = 5; c.view[0].cursor = 3;
		c.view[1].list = (game_list){.items = gb, .count = 2};
		/* The Game Gear's shelf has folders: its list is copies of `all` */
		ggdir[0] = gg[0]; ggdir[1] = gg[1];
		c.view[2].list = (game_list){.items = ggdir, .count = 2}; c.view[2].all = &ggall;
		marks = follows = 0;
		refresh_game_titles(&c);
		CHECK(follows == 0 && c.view[0].dropped == 0); /* nothing named: nothing moves */
		strcpy(g.title, "Zed");
		CHECK(db_game_set(db_lib(), "GB", "one.gb", &g));
		CHECK(db_game_set(db_lib(), "GG", "four.gg", &g));
		refresh_game_titles(&c);
		CHECK(!strcmp(gb[1].file, "one.gb") && !strcmp(gb[1].title, "Zed"));
		CHECK(!strcmp(gg[0].title, "Zed") && !strcmp(ggdir[1].title, "Zed"));
		CHECK(marks == 1 && follows == 1 && !held);
		CHECK(!strcmp(gone.title, "Gone") && c.view[0].dropped == 0 && c.view[0].cursor == 3);
		/* Only a system with folders named: its games did not move, and
		 * All Games' order goes by their names all the same */
		strcpy(g.title, "Alpha");
		CHECK(db_game_set(db_lib(), "GG", "three.gg", &g));
		refresh_game_titles(&c);
		CHECK(!strcmp(gg[1].title, "Alpha") && follows == 2);
		/* Its own sort moves the places, each with its owner, never a game */
		sort_shelf(&c, 0);
		CHECK(ref[0] == &gg[1] && own[0] == 2 && !strcmp(gb[0].file, "two.gb") && !strcmp(gg[1].file, "three.gg"));
	}
	/* The selected SNES copy must stay selected when NES gets a new title. */
	a.view[0].cursor = lib_find_entry(&a.view[0].list, owners, 2, "same.zip");
	game_meta m = {0}; strcpy(m.title, "ZZZ");
	CHECK(db_game_set(db_lib(), "NES", "same.zip", &m));
	refresh_game_titles(&a);
	CHECK(owners[a.view[0].cursor] == 2 && !strcmp(fav[a.view[0].cursor].file, "same.zip"));
	/* Recently-added order keeps its primary key through a title change. */
	a.view[1].sort = 3;
	nes[0].added = !strcmp(nes[0].file, "middle.zip") ? 20 : 10;
	nes[1].added = !strcmp(nes[1].file, "middle.zip") ? 20 : 10;
	strcpy(m.title, "A new title"); CHECK(db_game_set(db_lib(), "NES", "same.zip", &m));
	refresh_game_titles(&a);
	CHECK(!strcmp(nes[0].file, "middle.zip") && !strcmp(nes[a.view[1].cursor].file, "same.zip"));
	/* A scan leaves the added time unknown; Recently Added reads it from each
	 * game's own system's folder (Favorites' by owner): a game's file, a disc
	 * set's folder, 0 for one that is gone */
	CHECK(mkdtemp(roms) != NULL);
	dated("NES", true, 100); dated("SNES", true, 100);
	dated("NES/old.zip", false, 1000); dated("SNES/new.zip", false, 3000);
	dated("NES/Set", true, 2000); dated("NES/Set/Set.m3u", false, 500);
	{	/* The folder's time last: making the file in it moved it to now */
		char path[512]; struct utimbuf t = { 2000, 2000 };
		snprintf(path, sizeof path, "%s/NES/Set", roms); CHECK(utime(path, &t) == 0);
	}
	put(&fav[0], "Old", "old.zip"); put(&fav[1], "Set", "Set/Set.m3u"); put(&fav[2], "New", "new.zip");
	owners[0] = 1; owners[1] = 1; owners[2] = 2;
	for (int i = 0; i < 3; i++) fav[i].added = LIB_ADDED_UNKNOWN;
	put(&snes[0], "Gone", "gone.zip"); snes[0].added = LIB_ADDED_UNKNOWN;
	a.view[0].sort = 3; a.view[2].sort = 3;
	sort_shelf(&a, 0); sort_shelf(&a, 2);
	CHECK(!strcmp(fav[0].file, "new.zip") && fav[0].added == 3000 && owners[0] == 2);
	CHECK(!strcmp(fav[1].file, "Set/Set.m3u") && fav[1].added == 2000 && owners[1] == 1);
	CHECK(!strcmp(fav[2].file, "old.zip") && fav[2].added == 1000 && owners[2] == 1);
	CHECK(snes[0].added == 0);
	/* An order that does not read it leaves it unknown, and reads nothing */
	put(&nes[0], "B", "old.zip"); put(&nes[1], "A", "same.zip");
	nes[0].added = nes[1].added = LIB_ADDED_UNKNOWN; a.view[1].sort = 0;
	sort_shelf(&a, 1);
	CHECK(!strcmp(nes[0].name, "A") && nes[0].added == LIB_ADDED_UNKNOWN && nes[1].added == LIB_ADDED_UNKNOWN);
	/* Splore is pinned on the PICO-8 shelf alone, after its games' sort */
	CHECK(pins == 0);
	strcpy(a.sys.systems[1].tag, P8_TAG);
	sort_shelf(&a, 1);
	CHECK(pins == 1 && pinned == nes);
	strcpy(a.sys.systems[1].tag, "NES");
	{
		const char *gone[] = { "NES/old.zip", "SNES/new.zip", "NES/Set/Set.m3u" };
		char path[512];
		for (int i = 0; i < 3; i++) { snprintf(path, sizeof path, "%s/%s", roms, gone[i]); unlink(path); }
		snprintf(path, sizeof path, "%s/NES/Set", roms); rmdir(path);
		snprintf(path, sizeof path, "%s/NES", roms); rmdir(path);
		snprintf(path, sizeof path, "%s/SNES", roms); rmdir(path);
		rmdir(roms);
	}
	db_shutdown();
	if (failures) return 1;
	puts("ok: scrape exits refresh titles, textures, sorting, selection and the focused snap without reboot");
	return 0;
}
