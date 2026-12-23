/* SPDX-License-Identifier: GPL-3.0-only */
#include "search_screen.h"

#include "app.h"
#include "panel.h"
#include "search.h"
#include "search_page.h"
#include "shelfbuild.h"
#include "uisound.h"

#include <stdio.h>
#include <string.h>

/* ---------- MENU > Search Games ---------------------------------------- */

/* The query on the on-screen keyboard, then every game it finds
 * (src/search.h) on a page of its own (src/search_page.h, DESIGN.md 11.89),
 * best first, however many. A on one picks it: the menu closes, and
 * pick_launch puts the shelf on it and starts it, as A there would; on All
 * Games' own search the shelf's cursor lands on it and nothing starts. B
 * goes back to the keyboard with the query still in it, to change it; B on
 * the keyboard back to the menu. The query is kept for the next search. */
typedef struct {
	app     *a;
	bool     places;      /* over All Games' games, by their places on it */
	sr_item *items, *hits;
	int      n, found;
} search_run_state;

static char g_query[64];

/* Every game there is to find, again each time the shelves' games moved.
 * Every system's shelf but MP4's, whose cards are albums, and Favorites',
 * whose games are on their own systems' shelves too; or All Games' own, a
 * game's system its owner. False with none, or no memory for them. */
static bool search_gather(search_run_state *s)
{
	app *a = s->a;
	const int all = s->places ? shelf_all_at(a) : -1;
	int i, k, total = 0;

	free(s->items);
	free(s->hits);
	s->items = s->hits = NULL;
	s->n = s->found = 0;
	if (s->places) total = all >= 0 && a->view[all].ref ? a->view[all].list.count : 0;
	else for (i = 0; i < a->sys.count; i++) total += sys_games(&a->view[i])->count;
	/* The hits have room for every game, so every one found is listed */
	if (total <= 0 || !(s->items = malloc((size_t)total * sizeof *s->items)) ||
	    !(s->hits = malloc((size_t)total * sizeof *s->hits)))
		return false;
	if (s->places) {
		const sysview *v = &a->view[all];

		for (k = 0; k < total; k++)
			s->items[s->n++] = (sr_item){ v->ref[k]->title, v->ref[k]->name, v->owner[k], k };
		return true;
	}
	for (i = 0; i < a->sys.count; i++) {
		const sysview *v = &a->view[i];
		const game_list *gl = sys_games_c(v);

		if (is_mp4(&a->sys.systems[i]) || v->owner) continue;
		/* Every game, in its folders too: the hit is an index of
		 * sys_games, which pick_launch opens the folder of */
		for (k = 0; k < gl->count; k++)
			s->items[s->n++] = (sr_item){ gl->items[k].title, gl->items[k].name, i, k };
	}
	return true;
}

static void search_find(search_run_state *s)
{
	const unsigned t0 = plat_now_ms();

	s->found = s->n ? sr_search(g_query, s->items, s->n, s->hits, s->n) : 0;
	fprintf(stderr, "search: %d of %d games, %u ms\n", s->found, s->n, plat_now_ms() - t0);
}

/* The keyboard and the page, to a game picked (true, with it in *got) or
 * back to the menu */
static bool search_run(app *a, bool places, sr_item *got, bool *fresh)
{
	search_run_state s = { .a = a, .places = places };
	search_page *page = NULL;
	spg_end end = SPG_KEYBOARD;

	if (!search_gather(&s)) uisound_play(DS_SOUND_DENY);
	while (s.items && s.hits && a->running && !want_quit && !g_menu_closing) {
		int at = 0;

		if (end == SPG_KEYBOARD) {
			const kb_result kr = keyboard_prompt(a, T(S_SEARCH_TITLE), g_query, (int)sizeof g_query);

			if (kr == KB_POWER) { power_off(a); break; }
			if (kr != KB_ACCEPT || !g_query[0]) break;
		} else if (!search_gather(&s) && (!s.items || !s.hits)) {
			/* the last game there was is gone */
			break;
		}
		search_find(&s);
		if (!s.found && end == SPG_KEYBOARD) uisound_play(DS_SOUND_DENY);
		if ((!page && !(page = search_page_open(a, places))) ||
		    !search_page_show(page, g_query, s.hits, s.found, end == SPG_CHANGED)) {
			uisound_play(DS_SOUND_DENY);
			break;
		}
		end = search_page_run(page, &at);
		if (end == SPG_PICK || end == SPG_FRESH) {
			*got = s.hits[at];
			*fresh = end == SPG_FRESH;
			break;
		}
		if (end == SPG_LEAVE) break;
	}
	if (page) search_page_close(page, end == SPG_PICK || end == SPG_FRESH || g_menu_closing);
	free(s.items);
	free(s.hits);
	return end == SPG_PICK || end == SPG_FRESH;
}

/* True with the game picked in *shelf and *game: the menu is to close */
bool search_screen(app *a, int *shelf, int *game, bool *fresh)
{
	sr_item got;

	if (!search_run(a, false, &got, fresh)) return false;
	*shelf = got.shelf;
	*game = got.game;
	return true;
}

/* All Games' own Search Games (DESIGN.md 11.88): true with the place picked
 * in *place, for the shelf's cursor to land on */
bool search_screen_places(app *a, int *place)
{
	sr_item got;
	bool fresh;

	if (!search_run(a, true, &got, &fresh)) return false;
	*place = got.game;
	return true;
}

/* --search QUERY [CURSOR]: the page at rest */
void search_shot(app *a)
{
	static search_run_state s;
	static search_page *page;

	if (!page) {
		s.a = a;
		snprintf(g_query, sizeof g_query, "%s", shot_search);
		search_gather(&s);
		search_find(&s);
		if (!(page = search_page_open(a, false)) ||
		    !search_page_show(page, g_query, s.hits, s.found, false))
			return;
	}
	search_page_shot(page);
}
