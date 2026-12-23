/* What order does a shelf end up in?
 *
 * Sorting is the kind of code where a wrong sign compiles, runs, and looks
 * plausible until you are staring at a shelf wondering why the game you played
 * yesterday is at the bottom. There is no error to catch and no crash to
 * bisect - the list is simply in the wrong order, and on a 261-game shelf
 * nobody can tell by eye whether the fourth entry belongs where it is.
 *
 * The property that matters most here is not "biggest first". It is that the
 * order is a FUNCTION OF THE DATA: sort the same list twice and get the same
 * list. Ties are where that fails, because qsort is free to leave equal
 * elements in any order, so every comparator falls back to name and this file
 * is what says so.
 *
 * Links src/stats.c and src/db.c, because two of the four orders read the
 * session rows. It does NOT link src/library.c: game_entry is a struct in the
 * header and nothing here scans a directory.
 */
#include "../src/sort.h"
#include "../src/db.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int fails;
static void ck(int cond, const char *what)
{
	if (!cond) { printf("  FAIL %s\n", what); fails++; }
}

/* This run's databases, named for the process: two runs at once never share
 * them. Set in main. */
static char DEV[64], LIB[64];

static void scrub(void)
{
	const char *base[] = { DEV, LIB };
	const char *suf[] = { "", "-wal", "-shm" };
	char p[160];
	unsigned i, j;

	db_shutdown();
	for (i = 0; i < 2; i++)
		for (j = 0; j < 3; j++) {
			snprintf(p, sizeof p, "%s%s", base[i], suf[j]);
			unlink(p);
		}
	db_init(DEV, LIB, NULL);
}

/* A session at a chosen moment, written directly - see stats-check for why
 * stats_begin cannot place one in the past. */
static void seed(long start, const char *tag, const char *file, long secs)
{
	static unsigned uniq;
	char k[700], v[64];

	snprintf(k, sizeof k, "sess.%ld.%u.%s\t%s", start, ++uniq, tag, file);
	snprintf(v, sizeof v, "%ld\tquit", secs);
	db_set_str(db_lib(), k, v);
}

static void put(game_entry *e, const char *name, long added)
{
	memset(e, 0, sizeof *e);
	snprintf(e->name, sizeof e->name, "%s", name);
	snprintf(e->file, sizeof e->file, "%s.zip", name);
	e->added = added;
}

static const char *first(const game_entry *v) { return v[0].name; }

static void the_table_is_consistent(void)
{
	int i;

	printf("the table of orders:\n");
	ck(SORT_COUNT == 6 && SORT_SHELF == 4, "six orders, four of them a games shelf's");
	ck(!strcmp(SORTS[0].name, "name"), "name is index 0, the untouched default");
	for (i = 0; i < SORT_COUNT; i++)
		ck(sort_index(SORTS[i].name) == i, SORTS[i].label);
	ck(sort_index("nonsense") == 0, "an unknown setting falls back to name");
	ck(sort_index(NULL) == 0, "and so does a missing one");
	ck(sort_step(0, -1) == SORT_SHELF - 1, "stepping back from the first wraps");
	ck(sort_step(SORT_SHELF - 1, 1) == 0, "and forward from the last wraps");
	ck(sort_step_in(true, SORT_LIST, 1) == 0 && sort_step_in(true, 0, 1) == 2 &&
	   sort_step_in(true, 2, 1) == SORT_SYSTEM && sort_step_in(true, SORT_SYSTEM, 1) == SORT_LIST,
	   "a collection steps round Added, Name, Last Played and System");
	ck(sort_step_in(true, SORT_LIST, -1) == SORT_SYSTEM, "and back from Added to System");
	ck(sort_step_in(true, 1, 1) == 0, "an order it does not offer steps from its first");
	ck(sort_choice_of(false, SORT_LIST) == 0, "and a games shelf's from Name");
	ck(sort_choices(SORT_SET_SHOTS) == 3 && sort_choice(SORT_SET_SHOTS, 0) == sort_index("added") &&
	   sort_step_in(SORT_SET_SHOTS, sort_index("added"), 1) == 0 &&
	   sort_step_in(SORT_SET_SHOTS, 0, 1) == SORT_SYSTEM &&
	   sort_step_in(SORT_SET_SHOTS, SORT_SYSTEM, 1) == sort_index("added"),
	   "Screenshots steps round Recently Added, Name and System");
	ck(sort_step_in(SORT_SET_SHOTS, 2, 1) == 0, "and from an order it does not offer, from its first");
}

static void by_name(void)
{
	game_entry v[3];

	printf("by name:\n");
	scrub();
	put(&v[0], "Zelda", 0);
	put(&v[1], "Contra", 0);
	put(&v[2], "metroid", 0);
	sort_apply(v, 3, 0, "NES");
	ck(!strcmp(v[0].name, "Contra"), "alphabetical");
	ck(!strcmp(v[1].name, "metroid"), "and case does not decide it");
	ck(!strcmp(v[2].name, "Zelda"), "Zelda last");
}

static void by_play_time(void)
{
	game_entry v[4];
	long now = 1000000;

	printf("by play time:\n");
	scrub();
	seed(now, "NES", "Contra.zip", 600);
	seed(now, "NES", "Contra.zip", 300);      /* folded: 900 */
	seed(now, "NES", "Metroid.zip", 1200);
	/* Zelda and Adventure have no sessions at all. */
	put(&v[0], "Contra", 0);
	put(&v[1], "Metroid", 0);
	put(&v[2], "Zelda", 0);
	put(&v[3], "Adventure", 0);
	sort_apply(v, 4, 1, "NES");

	ck(!strcmp(v[0].name, "Metroid"), "most played first");
	ck(!strcmp(v[1].name, "Contra"), "then the one whose sessions folded to 900");
	/* THE POINT OF THE NAME FALLBACK. Both have zero seconds, so the
	 * comparator has nothing numeric to say and qsort may do as it likes
	 * unless something else decides. */
	ck(!strcmp(v[2].name, "Adventure") && !strcmp(v[3].name, "Zelda"),
	   "unplayed games land last, in name order rather than any order");
}

static void by_last_played(void)
{
	game_entry v[3];

	printf("by last played:\n");
	scrub();
	seed(1000, "NES", "Contra.zip", 60);
	seed(9000, "NES", "Contra.zip", 60);      /* the later one wins */
	seed(5000, "NES", "Metroid.zip", 6000);   /* far longer, but older */
	put(&v[0], "Metroid", 0);
	put(&v[1], "Contra", 0);
	put(&v[2], "Zelda", 0);
	sort_apply(v, 3, 2, "NES");

	ck(!strcmp(v[0].name, "Contra"), "most recently started first");
	ck(!strcmp(v[1].name, "Metroid"),
	   "and a longer session does not make an older one recent");
	ck(!strcmp(v[2].name, "Zelda"), "never played, so last");
}

static void by_recently_added(void)
{
	game_entry v[4];

	printf("by recently added:\n");
	scrub();
	put(&v[0], "Old", 100);
	put(&v[1], "New", 900);
	put(&v[2], "Bravo", 500);
	put(&v[3], "Alpha", 500);       /* same second as Bravo */
	sort_apply(v, 4, 3, "NES");

	ck(!strcmp(v[0].name, "New"), "newest first");
	ck(!strcmp(v[1].name, "Alpha") && !strcmp(v[2].name, "Bravo"),
	   "two copied in the same second read in name order");
	ck(!strcmp(v[3].name, "Old"), "oldest last");
}

/* Sort the same shelf twice and get the same shelf. A list that reshuffles
 * when nothing changed reads as broken even when the top of it is right. */
static void sorting_twice_changes_nothing(void)
{
	game_entry v[5], again[5];
	int order, i;

	printf("the order is a function of the data:\n");
	scrub();
	seed(2000, "NES", "B.zip", 100);
	for (order = 0; order < SORT_COUNT; order++) {
		put(&v[0], "E", 7); put(&v[1], "B", 7); put(&v[2], "A", 7);
		put(&v[3], "D", 7); put(&v[4], "C", 7);
		sort_apply(v, 5, order, "NES");
		memcpy(again, v, sizeof v);
		sort_apply(again, 5, order, "NES");
		for (i = 0; i < 5; i++)
			ck(!strcmp(v[i].name, again[i].name), SORTS[order].label);
	}
}

static void nothing_to_sort(void)
{
	game_entry one;

	printf("edges:\n");
	scrub();
	sort_apply(NULL, 0, 0, "NES");
	sort_apply(NULL, 5, 1, "NES");
	put(&one, "Solo", 0);
	sort_apply(&one, 1, 2, "NES");
	ck(!strcmp(first(&one), "Solo"), "one game survives being sorted");
	sort_apply(&one, 1, 99, "NES");
	ck(!strcmp(first(&one), "Solo"), "and an order that does not exist is name");
}

/* Favorites: games from several systems on one shelf. Each one's play time is
 * under its own system's tag, and its owner has to travel with it - see
 * sort_apply_owned. `added` is set from the owner, so a game that arrives at
 * the end paired with the wrong owner shows it. */
static void favorites_carry_their_owners(void)
{
	const char *tags[] = { "FAV", "NES", "SNES", "GB" };
	game_entry v[3];
	int owner[3] = { 1, 2, 3 }, order, i, paired;

	printf("favorites:\n");
	scrub();
	seed(1000000, "NES", "Contra.zip", 100);
	seed(1000000, "SNES", "Contra.zip", 900);   /* the same file, another system */
	seed(1000000, "GB", "Tetris.zip", 500);
	put(&v[0], "Contra", 1000);
	put(&v[1], "Contra", 2000);
	put(&v[2], "Tetris", 3000);

	sort_apply_owned(v, owner, 3, 1, tags);
	ck(owner[0] == 2 && owner[1] == 3 && owner[2] == 1,
	   "by play time, each game's own system's time, not the shelf's");
	for (order = 0; order < SORT_COUNT; order++) {
		sort_apply_owned(v, owner, 3, order, tags);
		for (i = 0, paired = 1; i < 3; i++)
			if (v[i].added != owner[i] * 1000) paired = 0;
		ck(paired, SORTS[order].label);
	}
}

/* A collection's own two: its list's order, and the systems' */
static void collections_orders(void)
{
	const char *tags[] = { "COLL", "NES", "SNES", "GB" };
	game_entry v[4];
	int owner[4] = { 3, 1, 2, 1 };

	printf("a collection:\n");
	scrub();
	put(&v[0], "Tetris", 0);
	put(&v[1], "Zelda", 1);
	put(&v[2], "Contra", 2);
	put(&v[3], "Alpha", 3);
	sort_apply_owned(v, owner, 4, SORT_SYSTEM, tags);
	ck(!strcmp(v[0].name, "Alpha") && !strcmp(v[1].name, "Zelda") && !strcmp(v[2].name, "Contra") &&
	   !strcmp(v[3].name, "Tetris") && owner[0] == 1 && owner[1] == 1 && owner[2] == 2 && owner[3] == 3,
	   "System: by the home's order of the systems, A to Z in each, the owners with them");
	sort_apply_owned(v, owner, 4, SORT_LIST, tags);
	ck(!strcmp(v[0].name, "Tetris") && !strcmp(v[3].name, "Alpha") && owner[0] == 3 && owner[3] == 1,
	   "Added: the list's own order, first line first");
	sort_apply(v, 4, SORT_LIST, "NES");
	ck(!strcmp(v[0].name, "Tetris") && !strcmp(v[2].name, "Contra"), "and so on a shelf of one system");
}

/* Favorites First (DESIGN.md 11.70): the shelf's favorites ahead of its
 * other games, each part in the order chosen, never a folder, never another
 * system's favorite of the same file */
static int names_are(const game_entry *v, int n, const char *want)
{
	char got[256] = "";
	int i;

	for (i = 0; i < n; i++)
		snprintf(got + strlen(got), sizeof got - strlen(got), "%s%s", i ? "," : "", v[i].name);
	if (strcmp(got, want)) printf("    got %s\n    not %s\n", got, want);
	return !strcmp(got, want);
}

static void favorites_first(void)
{
	game_entry v[6], w[6];
	int k;

	printf("favorites first:\n");
	scrub();
	fav_load();
	put(&v[0], "Zelda", 10);
	put(&v[1], "Contra", 60);
	put(&v[2], "metroid", 30);
	put(&v[3], "Bomberman", 40);
	put(&v[4], "Adventure Island", 50);
	put(&v[5], "Rygar", 20);
	fav_toggle("NES", "Zelda.zip");
	fav_toggle("NES", "Bomberman.zip");
	fav_toggle("NES", "Rygar.zip");
	fav_toggle("SNES", "Contra.zip");          /* the same file, another system */

	sort_apply(v, 6, 0, "NES");
	memcpy(w, v, sizeof w);
	k = sort_favorites_first(v, 6, "NES");
	ck(k == 3, "three favorites lead");
	ck(names_are(v, 6, "Bomberman,Rygar,Zelda,Adventure Island,Contra,metroid"),
	   "by name: the favorites A to Z, then the others A to Z");
	ck(!sort_favorites_first(w, 6, "GB") && names_are(w, 6, "Adventure Island,Bomberman,Contra,metroid,Rygar,Zelda"),
	   "a shelf with none of its own: nothing moves (SNES's Contra is not NES's)");

	sort_apply(v, 6, 3, "NES");                /* Recently Added */
	k = sort_favorites_first(v, 6, "NES");
	ck(k == 3 && names_are(v, 6, "Bomberman,Rygar,Zelda,Contra,Adventure Island,metroid"),
	   "by recently added: newest first in each part");
	memcpy(w, v, sizeof w);
	sort_apply(w, 6, 3, "NES");
	sort_favorites_first(w, 6, "NES");
	ck(!memcmp(v, w, sizeof v), "the same shelf twice, the same order");

	/* A folder is no game to favorite, even one named as a favorite is */
	put(&v[0], "Zelda", 10);
	v[0].folder = 4;
	sort_apply(v, 6, 0, "NES");
	sort_favorites_first(v, 6, "NES");
	ck(strcmp(v[0].name, "Zelda") || !v[0].folder, "a folder is never lifted");

	/* Every game a favorite, or one game: nothing to move */
	for (k = 0; k < 6; k++) put(&w[k], v[k].name, 0);
	memcpy(v, w, sizeof v);
	for (k = 0; k < 6; k++) if (!fav_is("NES", w[k].file)) fav_toggle("NES", w[k].file);
	ck(sort_favorites_first(w, 6, "NES") == 6 && !memcmp(v, w, sizeof v), "all favorites: the order as it was");
	ck(sort_favorites_first(w, 0, "NES") == 0 && sort_favorites_first(NULL, 6, "NES") == 0,
	   "an empty shelf, or none");
	for (k = 0; k < 6; k++) if (fav_is("NES", w[k].file)) fav_toggle("NES", w[k].file);
	fav_toggle("SNES", "Contra.zip");
}

static void by_display_title(void)
{
	game_entry v[3];
	int owner[3] = { 1, 2, 3 };
	const char *tags[] = { "FAV", "NES", "SNES", "GB" };

	put(&v[0], "a-file", 0); strcpy(v[0].title, "Zelda");
	put(&v[1], "c-file", 0); strcpy(v[1].title, "Alpha");
	put(&v[2], "b-file", 0); strcpy(v[2].title, "Alpha");
	sort_apply_owned(v, owner, 3, 0, tags);
	ck(!strcmp(v[0].name, "b-file") && !strcmp(v[1].name, "c-file"),
	   "display title sorts first, filename breaks an equal-title tie");
	ck(!strcmp(v[2].name, "a-file") && owner[2] == 1 && owner[0] == 3,
	   "a changed label keeps its launch identity and owner");
}

/* All Games (DESIGN.md 11.88): places, never copies. Its games stay where
 * their systems keep them; only the places and their owners move, each
 * game's time read under its own system's tag, System by the home's order,
 * and Favorites First by each game's own system */
static void all_games_places(void)
{
	const char *tags[] = { "ALL", "NES", "SNES", "GB" };
	game_entry v[4], *g[4], before[4];
	int owner[4] = { 1, 2, 3, 2 }, i, kept, order;

	printf("all games:\n");
	scrub();
	seed(1000000, "NES", "Contra.zip", 100);
	seed(1000000, "SNES", "Contra.zip", 900);   /* the same file, another system */
	seed(1000000, "GB", "Tetris.zip", 500);
	put(&v[0], "Contra", 1);
	put(&v[1], "Contra", 2);
	put(&v[2], "Tetris", 3);
	put(&v[3], "Alpha", 4);
	for (i = 0; i < 4; i++) g[i] = &v[i];
	memcpy(before, v, sizeof v);
	sort_apply_places(g, owner, 4, 0, tags);
	ck(g[0] == &v[3] && g[3] == &v[2] && owner[0] == 2 && owner[3] == 3,
	   "by name: Alpha first, Tetris last, each owner with its game");
	ck(!strcmp(v[0].name, before[0].name) && !strcmp(v[3].name, before[3].name),
	   "and no game moved where its system keeps it");
	sort_apply_places(g, owner, 4, 1, tags);
	ck(g[0] == &v[1] && owner[0] == 2 && g[1] == &v[2] && owner[1] == 3,
	   "by play time, each game's own system's time (the SNES Contra 900, Tetris 500)");
	sort_apply_places(g, owner, 4, SORT_SYSTEM, tags);
	ck(owner[0] == 1 && owner[1] == 2 && owner[2] == 2 && owner[3] == 3 && g[1] == &v[3] && g[2] == &v[1],
	   "System: the home's order of the systems, A to Z in each");
	for (order = 0, kept = 1; order < SORT_COUNT; order++) {
		sort_apply_places(g, owner, 4, order, tags);
		for (i = 0; i < 4; i++)
			if (owner[i] != (g[i] == &v[0] ? 1 : g[i] == &v[1] ? 2 : g[i] == &v[2] ? 3 : 2)) kept = 0;
	}
	ck(kept, "every order keeps each place with its own system");
	fav_load();
	fav_toggle("SNES", "Contra.zip");
	sort_apply_places(g, owner, 4, 0, tags);
	ck(sort_favorites_first_places(g, owner, 4, tags) == 1 && g[0] == &v[1] && owner[0] == 2 &&
	   g[1] == &v[3] && g[2] == &v[0] && g[3] == &v[2],
	   "Favorites First: the SNES Contra, a favorite by its own system, ahead; the NES one stays among the rest");
	fav_toggle("SNES", "Contra.zip");
}

int main(void)
{
	snprintf(DEV, sizeof DEV, "/tmp/zyperos-sort-%ld-dev.db", (long)getpid());
	snprintf(LIB, sizeof LIB, "/tmp/zyperos-sort-%ld-lib.db", (long)getpid());
	the_table_is_consistent();
	by_name();
	by_display_title();
	by_play_time();
	by_last_played();
	by_recently_added();
	sorting_twice_changes_nothing();
	nothing_to_sort();
	favorites_carry_their_owners();
	collections_orders();
	favorites_first();
	all_games_places();
	db_shutdown();

	if (fails) { printf("\n%d sort check(s) failed\n", fails); return 1; }
	printf("\nok: a shelf sorts the way it says it does\n");
	return 0;
}
