/* SPDX-License-Identifier: GPL-3.0-only */
/* MP4's music pages (DESIGN.md 11.92, my picks in the Music Player lab,
 * 2026-12-22): the Library, the artists, an artist, the songs, and an
 * album's page.
 *
 * MP4 opened on its shelf of albums, and an album was the only way to a
 * song. With a card of many albums that is a long row of covers, and a
 * song whose album is not remembered is not found at all. So music has a
 * first page, as a music player has: a short list of what there is to browse
 * by, with a picture of each beside it. The shelf is still there, as Albums.
 *
 * Every page is a list on the ground (src/ds/rows.h), run from here the way
 * MP4's other screens are: a function with its own loop, pushed by a call
 * and popped by a return, how it was left told to the page under it
 * (mp4_exit). What a page shows is src/mp4songs.h's, built from the card's
 * folders and the music index, and built again when either is read again.
 * No page waits for the index: a song it does not have yet is its file's
 * name.
 *
 * The keys, on every page: A opens or plays, B goes back, L1 and R1 jump a
 * letter in a list by name and a page elsewhere, SELECT opens Now Playing
 * while something plays or is paused, MENU is MP4's menu, SELECT with START
 * locks. */
#include "music_screen.h"
#ifdef ZYPEROS_DESK
#include "device/desk.h"   /* desk_note_focus: tools/desk's `state` */
#endif

#include "app.h"
#include "bgm.h"
#include "aout_route.h"   /* mp4_screen_poll */
#include "confirmq.h"
#include "design.h"
#include "ds/glyph.h"
#include "ds/layout.h"
#include "ds/pop.h"
#include "ds/rows.h"
#include "games.h"          /* games_frame: the shelf's line and keys */
#include "home.h"
#include "i18n.h"
#include "keyhints_draw.h"
#include "fileio.h"
#include "keyboard.h"
#include "listbox.h"        /* gl_boxes_for: the List view's column and its media's box */
#include "levels.h"
#include "lyrfetch.h"
#include "lyrics.h"
#include "lyrrun.h"
#include "menu_pick.h"
#include "mp4_screen.h"
#include "mp4c.h"
#include "mp4idx.h"
#include "mp4plays.h"
#include "mp4sleep.h"
#include "mp4songs.h"
#include "mp4thumb.h"
#include "musicdl.h"
#include "net.h"
#include "nowplaying_screen.h"
#include "panel.h"
#include "playlist.h"
#include "platform.h"
#include "search.h"
#include "shots.h"
#include "taskhold.h"
#include "theme.h"
#include "ui.h"
#include "uisound.h"
#include "usbdrive_screen.h"
#include "zyperdraw.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

/* A cover's pixels: a row's (DS_ROWS_THUMB units, on any panel), a quarter
 * of the Library's picture, and a page's whole cover */
#define THUMB_PX  96
#define QUAD_PX   256
#define COVER_PX  512

/* ---- the model ------------------------------------------------------------ */

static ms_lib   g_ms;
static bool     g_ms_ok;
static unsigned g_ms_lib, g_ms_idx;

/* MP4's music as the pages browse it, built again when the library or the
 * index was read again; NULL with no memory */
static const ms_lib *music(void)
{
	if (g_ms_ok && g_ms_lib == g_mp4_gen && g_ms_idx == mp4idx_gen()) return &g_ms;
	if (g_ms_ok) ms_free(&g_ms);
	g_ms_ok = ms_build(&g_mp4, mp4idx_get(), &g_ms);
	g_ms_lib = g_mp4_gen;
	g_ms_idx = mp4idx_gen();
	return g_ms_ok ? &g_ms : NULL;
}

static bool loaded(void)
{
	const mu_now *mn = mp4c_now();

	return mn->state == MU_PLAYING || mn->state == MU_PAUSED;
}

/* How long something plays, as words: "36 min", "6 h 12 min"; "" for 0 */
static void length_words(long long ms, char *out, size_t n)
{
	const int min = (int)((ms + 30000) / 60000);

	out[0] = '\0';
	if (ms <= 0) return;
	if (min >= 60) snprintf(out, n, T(S_MP4_LEN_H_MIN), min / 60, min % 60);
	else           snprintf(out, n, T(S_MP4_LEN_MIN), min < 1 ? 1 : min);
}

/* ---- a page ------------------------------------------------------------------ */

static app *g_lead_app;     /* the page that is drawing, for a row's cover */
static int  g_shot_row = -1; /* a shot's page: one frame, the cursor here */

typedef struct mpage mpage;
struct mpage {
	unsigned gen;            /* the library it lists (g_mp4_gen), for a draw under a panel */
	void *ctx;
	char  heading[300];
	/* The list: how many rows there are, built again each pass (a library
	 * read again, Now Playing's row coming and going) */
	int  (*count)(mpage *p);
	const char *(*name_of)(void *ctx, int i);
	const char *(*end_of)(void *ctx, int i);
	void (*lead)(void *ctx, SDL_Renderer *r, int i, SDL_Rect box, bool focus, SDL_Color ink);
	int  (*mark_of)(void *ctx, int i);
	/* Where the list stands on this canvas, and what stands beside it */
	void (*layout)(mpage *p, const shelf_frame *sf, const gl_boxes *b);
	void (*side)(app *a, mpage *p, const shelf_frame *sf, const gl_boxes *b, uint32_t *wait);
	/* The foot's keys, without SELECT's, which the runner adds */
	int  (*hints)(mpage *p, key_hint *h);
	/* A pressed on the focused row. True to leave the page, `how` said. */
	bool (*accept)(app *a, mpage *p, mp4_exit *how);
	/* The name row i is filed under, for L1 and R1; NULL: they page */
	const char *(*letter_of)(void *ctx, int i);
	/* X on the focused row (a song's details, Up Next's Remove). True to
	 * leave the page, `how` said. NULL: X does nothing here. */
	bool (*x_key)(app *a, mpage *p, mp4_exit *how);
	/* Y on the focused row (a song's favorite), heard by itself. NULL: Y
	 * does nothing here. */
	void (*y_key)(app *a, mpage *p);
	/* What a list with no rows says in their place; NULL nothing */
	const char *empty;
	/* A page of Now Playing's (Up Next): Up on its first row goes back to
	 * the tape it came down from, and SELECT goes back with it */
	bool in_now;
	SDL_Rect col;
	int rows, row_h, lead_w;
	int n, cursor;
	app *a;
	ds_rows_motion m;
};

/* After a screen over the page: whether the page is done too. SELECT on Now
 * Playing closes Now Playing alone while a page is under it (g_mp4_paged),
 * so what comes back as MP4_CLOSE is MENU's Quit, the power button, or what
 * MP4 was opened over ending: all of MP4 closes. */
static bool after(app *a, mp4_exit got, mp4_exit *how)
{
	(void)a;
	if (got == MP4_BACK) return false;
	*how = got;
	return true;
}

static void page_draw(app *a, mpage *p, uint32_t now, uint32_t *wait)
{
	SDL_Renderer *r = a->r;
	const shelf_frame sf = games_frame();
	const gl_boxes b = gl_boxes_for(sf.sys, ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H);
	TTF_Font *meta = page_font(PAGE_META), *chrome = page_font(PAGE_CHROME);
	const int sys_cy = sf.sys.y + sf.sys.h / 2;
	char count[40], fit[LB_LINE];
	key_hint h[KEYHINTS_MAX];
	uint32_t w;
	unsigned corner;
	int nh, cw;

	SDL_SetRenderDrawColor(r, UI_BG_R, UI_BG_G, UI_BG_B, 255);
	SDL_RenderClear(r);
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	/* The shelf's wash along the foot, as Now Playing has it */
	ui_lift(r, &(SDL_Rect){ 0, ZYPEROS_SCREEN_H - sf.keys.h * 6, ZYPEROS_SCREEN_W, sf.keys.h * 12 },
	        ZYPEROS_ACCENT, UI_LIFT_WASH);

	p->layout(p, &sf, &b);
#ifdef ZYPEROS_DESK
	/* What is in front, for tools/desk's `state`: the page by its heading,
	 * and the row the cursor is on */
	desk_note_focus(p->heading, p->cursor,
	                p->n > 0 && p->cursor < p->n && p->name_of ? p->name_of(p->ctx, p->cursor) : "");
#endif
	/* The heading and the place, as the List view has them */
	snprintf(count, sizeof count, "%d / %d", p->n ? p->cursor + 1 : 0, p->n);
	cw = ui_text_tabular_width(chrome, count);
	ui_fit_text(meta, p->heading, fit, sizeof fit, sf.sys.w - cw - DS_HINTS_GAP);
	ui_text(r, meta, fit, sf.sys.x, ui_cap_y(meta, sys_cy), -1, UI_TEXT_SOFT);
	ui_text_tabular(r, chrome, count, sf.sys.x + sf.sys.w, ui_cap_y(chrome, sys_cy), 1, UI_TEXT_DIM);

	w = ds_rows_draw(&p->m, r, &(ds_rows){
		.col = p->col, .rows = p->rows, .row_h = p->row_h, .count = p->n, .cursor = p->cursor,
		.every = in_held_every(&a->in), .name_of = p->name_of, .end_of = p->end_of,
		.lead = p->lead, .lead_w = p->lead_w, .mark_of = p->mark_of,
	}, p->ctx, now, mq_phase(MQ_ROWS, p->cursor, p->n));
	if (w < *wait) *wait = w;
	if (p->n == 0 && p->empty)
		ui_text(r, meta, p->empty, p->col.x + p->col.w / 2, ui_cap_y(meta, p->col.y + p->rows * p->row_h / 2), 0,
		        UI_TEXT_SOFT);
	if (p->side) p->side(a, p, &sf, &b, wait);

	nh = p->hints ? p->hints(p, h) : 0;
	if (loaded() && !p->in_now && nh < KEYHINTS_MAX) h[nh++] = (key_hint){ "SELECT", T(S_MP4_LIB_NOW) };
	nh = keyhints_one_row(h, nh, sf.keys.w, KEYHINTS_GAP_SPREAD, keyhints_width, NULL);
	keyhints_draw(r, h, nh, sf.keys.x, sf.keys.x + sf.keys.w, sf.keys.y + sf.keys.h / 2, KEYHINTS_SPREAD,
	              true, 255);
	corner = draw_topbar(r, theme_index(), UI_TEXT_SOFT, *wait <= 50);
	if (corner < *wait) *wait = corner;
	/* What a press said ("Plays next"), over everything, while it is up */
	ds_pop_draw(r, now);
	if (ds_pop_up(now)) *wait = 0;
}

/* A page as what is under a panel (a song's details) */
/* A page drawn under a panel of its own (MENU, Details, the keyboard, a run's
 * count): the panel's loop reads the card's index and may read the library
 * again (mp4_poll), so the page counts its rows afresh before it draws
 * them, and a page of a library that is gone draws the ground alone - its
 * rows are of albums and songs that are no longer there */
static void page_behind(app *a, mpage *p)
{
	uint32_t wait = UINT32_MAX;

	if (p->gen != g_mp4_gen) {
		SDL_SetRenderDrawColor(a->r, UI_BG_R, UI_BG_G, UI_BG_B, 255);
		SDL_RenderClear(a->r);
		return;
	}
	p->n = p->count(p);
	if (p->cursor >= p->n) p->cursor = p->n > 0 ? p->n - 1 : 0;
	page_draw(a, p, plat_now_ms(), &wait);
}

static void page_under(app *a, void *ctx)
{
	page_behind(a, ctx);
}

static void say(int mark, const char *text)
{
	ds_pop_say(mark, text, plat_now_ms());
}

/* L1 or R1 in a list by name: to the first row of the letter before, or of
 * the next one. The row it lands on, or -1 at an end. */
static int letter_jump(mpage *p, int dir)
{
	char at[5], c[5];
	int i = p->cursor;

	ms_initial(p->letter_of(p->ctx, i), at);
	if (dir > 0) {
		for (i++; i < p->n; i++) {
			ms_initial(p->letter_of(p->ctx, i), c);
			if (strcmp(c, at)) return i;
		}
		return -1;
	}
	/* Back: this letter's first row, or from there the letter before's */
	for (; i > 0; i--) {
		ms_initial(p->letter_of(p->ctx, i - 1), c);
		if (strcmp(c, at)) break;
	}
	if (i < p->cursor) return i;
	if (i == 0) return -1;
	ms_initial(p->letter_of(p->ctx, i - 1), at);
	for (i--; i > 0; i--) {
		ms_initial(p->letter_of(p->ctx, i - 1), c);
		if (strcmp(c, at)) break;
	}
	return i;
}

/* The page under a panel opened from it (g_base_page): MENU, a song's details,
 * the keyboard and a run's count are over the page they came from, not over
 * MP4's shelf */
static void page_base(app *a, void *ctx)
{
	page_behind(a, ctx);
}

static mp4_exit page_run(app *a, mpage *p)
{
	void (*const base_page)(app *, void *) = g_base_page;
	void *const base_ctx = g_base_ctx;
	mp4_exit how = MP4_BACK;
	unsigned gen = g_mp4_gen, due = 0, drawn_state = 0;
	bool dirty = true;

	p->a = a;
	p->gen = gen;
	g_lead_app = a;
	if (g_shot_row >= 0) {
		/* A shot: the page as it stands, once, with nothing read */
		uint32_t wait = UINT32_MAX;

		p->n = p->count(p);
		p->cursor = g_shot_row < p->n ? g_shot_row : p->n ? p->n - 1 : 0;
		page_draw(a, p, plat_now_ms(), &wait);
		return MP4_BACK;
	}
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	mp4_input_reset();
	mq_reset(MQ_ROWS);
	g_base_page = page_base;
	g_base_ctx = p;

	while (!want_quit && a->running) {
		const mu_now *mn;
		unsigned state, now;
		int was = p->cursor, k;
		mp4_exit got;

		mp4_screen_poll();
		if (cover_answers()) dirty = true;
		if (mp4thumb_landed()) dirty = true;
		/* The library read again under the page: what it lists is gone */
		if (gen != g_mp4_gen) { how = MP4_REBUILT; break; }
		p->n = p->count(p);
		if (p->cursor >= p->n) p->cursor = p->n ? p->n - 1 : 0;
		mn = mp4c_now();
		state = (unsigned)mn->state * 4096u + (unsigned)mn->index + mp4idx_gen() * 65536u;
		if (state != drawn_state) { drawn_state = state; dirty = true; }

		mp4_input(a);
		if (a->in.quit_requested) { a->running = false; break; }
		if (usb_questions(a)) {
			plat_input_flush();
			memset(&a->in, 0, sizeof a->in);
			mp4_input_reset();
			dirty = true;
			continue;
		}
		if (a->in.pressed[IN_POWER] || idle_due(a)) { mp4_power(a); how = MP4_CLOSE; break; }

		if (p->in_now && p->cursor == 0 && a->in.pressed[IN_UP]) { uisound_play(DS_SOUND_BACK); break; }
		if (p->n > 0) {
			if (in_repeat(&a->in, IN_UP))   p->cursor = list_step_heard(a, IN_UP, p->n, p->cursor);
			if (in_repeat(&a->in, IN_DOWN)) p->cursor = list_step_heard(a, IN_DOWN, p->n, p->cursor);
			for (k = 0; k < 2; k++) {
				const in_button b = k ? IN_R1 : IN_L1;
				int to;

				if (!in_repeat(&a->in, b)) continue;
				if (p->letter_of) to = letter_jump(p, k ? 1 : -1);
				else {
					to = p->cursor + (k ? p->rows : -p->rows);
					if (to < 0) to = 0;
					if (to >= p->n) to = p->n - 1;
					if (to == p->cursor) to = -1;
				}
				if (to < 0) { uisound_play(DS_SOUND_EDGE); continue; }
				p->cursor = to;
				moved_sound(a, b);
			}
		}
		if (mp4_keys_chord(a)) {
			mp4_locked(a);
			if (!a->running || g_mp4_gone) { how = MP4_CLOSE; break; }
			dirty = true;
			continue;
		}
		if (a->in.pressed[IN_BACK]) { uisound_play(DS_SOUND_BACK); break; }
		if (mp4_select() && p->in_now) { uisound_play(DS_SOUND_BACK); break; }
		if (a->in.pressed[IN_X]) {
			if (p->n == 0 || !p->x_key) { uisound_play(DS_SOUND_DENY); continue; }
			uisound_play(DS_SOUND_ACCEPT);
			if (p->x_key(a, p, &how)) break;
			plat_input_flush();
			memset(&a->in, 0, sizeof a->in);
			mp4_input_reset();
			dirty = true;
			continue;
		}
		if (a->in.pressed[IN_Y]) {
			if (p->n == 0 || !p->y_key) uisound_play(DS_SOUND_DENY);
			else p->y_key(a, p);
			dirty = true;
			continue;
		}
		if (mp4_select()) {
			/* SELECT: Now Playing, while there is one */
			if (!loaded()) { uisound_play(DS_SOUND_DENY); continue; }
			uisound_play(DS_SOUND_ACCEPT);
			got = mp4_now_screen(a);
			if (after(a, got, &how)) break;
			mp4_input_reset();
			dirty = true;
			continue;
		}
		if (a->in.pressed[IN_MENU]) {
			got = mp4_menu(a);
			if (got == MP4_CLOSE) { how = MP4_CLOSE; break; }
			if (after(a, got, &how)) break;
			mp4_input_reset();
			dirty = true;
			continue;
		}
		if (a->in.pressed[IN_ACCEPT]) {
			if (p->n == 0 || !p->accept) { uisound_play(DS_SOUND_DENY); continue; }
			uisound_play(DS_SOUND_ACCEPT);
			if (p->accept(a, p, &how)) break;
			plat_input_flush();
			memset(&a->in, 0, sizeof a->in);
			mp4_input_reset();
			dirty = true;
			continue;
		}
		if (p->cursor != was || a->in.presses > 0) dirty = true;

		now = plat_now_ms();
		if (tick_theme(a)) dirty = true;
		if (dirty || now >= due) {
			uint32_t wait = UINT32_MAX;

			page_draw(a, p, now, &wait);
			plat_draw_osd(a->r);
			plat_present();
			due = now + (wait < 1000 ? wait : 1000);
			dirty = false;
		}
		ui_frame_rest(8);
	}
	g_base_page = base_page;
	g_base_ctx = base_ctx;
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	return how;
}

/* ---- what the pages share ----------------------------------------------------- */

/* A cover in `box`, or the box's own ground while the cover is not in */
static void cover_in(app *a, int al, int px, SDL_Rect box)
{
	SDL_Texture *t = mp4thumb(a, al, px);

	if (t) SDL_RenderCopy(a->r, t, NULL, &box);
	else   ui_round_rect(a->r, &box, DS_RELATED, ui_col(theme()->track, 255));
}

/* A row's picture: a cover DS_ROWS_THUMB square, in the row's middle */
static SDL_Rect thumb_box(SDL_Rect box)
{
	return (SDL_Rect){ box.x, box.y + (box.h - DS_ROWS_THUMB) / 2, DS_ROWS_THUMB, DS_ROWS_THUMB };
}

/* A row's mark in the same place: a tile of **raised** with the mark on it */
static void thumb_mark(SDL_Renderer *r, SDL_Rect box, ui_glyph g, bool focus)
{
	SDL_Rect t = thumb_box(box);

	ui_round_rect(r, &t, DS_RELATED, ui_col(theme()->raised, 255));
	ui_glyph_draw(r, g, t.x + t.w / 2, t.y + t.h / 2, DS_HINT_GLYPH,
	              focus ? UI_TEXT : UI_TEXT_SOFT);
}

/* A full-width list: from the page's margins, as many rows as the List
 * view's rows take */
static void layout_wide(mpage *p, const shelf_frame *sf, const gl_boxes *b)
{
	p->col = (SDL_Rect){ sf->sys.x, b->list.y, sf->sys.w, 0 };
	p->rows = b->media.h / p->row_h;
}

/* Play the songs of `m` listed in `songs` from `start`, unless that song
 * plays already; then Now Playing, and how the page goes on */
static bool play_songs(app *a, const ms_lib *m, const int *songs, int n, int start, const char *artist,
                       const char *album, mp4_exit *how)
{
	const char **paths;
	const char *want;
	mp4_exit got;
	int i;

	if (n <= 0 || start < 0 || start >= n) return false;
	want = g_mp4.tracks[m->songs[songs[start]].track].path;
	if (!loaded() || strcmp(mp4c_path(), want)) {
		if (!(paths = calloc((size_t)n, sizeof *paths))) return false;
		for (i = 0; i < n; i++) paths[i] = g_mp4.tracks[m->songs[songs[i]].track].path;
		mp4_play(paths, n, start, 0, false, 1.0, artist, album);
		free(paths);
	}
	got = mp4_now_screen(a);
	return after(a, got, how);
}

static bool song_fav(const char *path);

/* A song row's mark: the song that plays, else a favorite's heart */
static int song_mark(const ms_lib *m, int song)
{
	const char *path = g_mp4.tracks[m->songs[song].track].path;

	if (loaded() && !strcmp(mp4c_path(), path)) return UI_GLYPH_PLAY;
	return song_fav(path) ? UI_GLYPH_HEART : -1;
}

/* ---- the favorites, and what was played ------------------------------------------- */

static pl_list  g_fav;
static bool     g_fav_ok;
static unsigned g_fav_lib;

/* The favorites, a playlist of the card's (src/playlist.h), read again when
 * the library is */
static pl_list *favs(void)
{
	if (!g_fav_ok || g_fav_lib != g_mp4_gen) {
		pl_free(&g_fav);
		pl_read(g_mp4_root, PL_FAVORITES, &g_fav);
		g_fav_ok = true;
		g_fav_lib = g_mp4_gen;
	}
	return &g_fav;
}

/* A playlist's file was written from a copy of its own (a song moved, taken
 * out or added on a list's page): where it is the favorites, the copy kept
 * here is old, and the next favorite would write it over the file */
static void list_written(const char *name)
{
	if (name && !strcmp(name, PL_FAVORITES)) g_fav_ok = false;
}

static bool song_fav(const char *path)
{
	return path && pl_find(favs(), path) >= 0;
}

/* Y on a song: a favorite made is a reward, one taken away goes back, as a
 * game's is (fav_toggle_heard) */
static void song_fav_flip(const char *path)
{
	pl_list *f = favs();
	int at;

	if (!path || !path[0]) { uisound_play(DS_SOUND_DENY); return; }
	at = pl_find(f, path);
	if (at >= 0) pl_remove(f, at);
	else if (!pl_add(f, path)) { uisound_play(DS_SOUND_DENY); return; }
	/* The card did not take the file (full, or read only): the favorites are
	 * what the file says, read again, and nothing says otherwise */
	if (!pl_write(g_mp4_root, PL_FAVORITES, f)) { g_fav_ok = false; uisound_play(DS_SOUND_DENY); return; }
	uisound_play(at >= 0 ? DS_SOUND_BACK : DS_SOUND_REWARD);
	say(UI_GLYPH_HEART, T(at >= 0 ? S_MP4_SAID_UNFAV : S_MP4_SAID_FAV));
}

static int song_at(const ms_lib *m, const char *path);

static mp_plays g_plays;
static bool     g_plays_ok;

static mp_plays *plays(void)
{
	char file[LIB_PATH * 2];

	if (!g_plays_ok) {
		snprintf(file, sizeof file, "%s/Music/" MP_FILE, g_mp4_root);
		mp_load(file, &g_plays);
		g_plays_ok = true;
	}
	return &g_plays;
}

void music_heard(void)
{
	static char last[LIB_PATH];
	const mu_now *mn = mp4c_now();
	const char *path = mp4c_path();
	char file[LIB_PATH * 2];
	int al;

	if (shot_path || mn->state != MU_PLAYING || !path[0] || !strcmp(path, last)) return;
	snprintf(last, sizeof last, "%s", path);
	al = ml_album_of(&g_mp4, path);
	if (al < 0 || g_mp4.albums[al].kind != ML_MUSIC) return;
	/* Read again first: beside PICO-8 another launcher counts too, and each
	 * writes the whole file */
	mp_free(&g_plays);
	g_plays_ok = false;
	if (!mp_bump(plays(), path, (long long)time(NULL))) return;
	snprintf(file, sizeof file, "%s/Music/.media", g_mp4_root);
	mkdir(file, 0755);
	snprintf(file, sizeof file, "%s/Music/" MP_FILE, g_mp4_root);
	mp_save(file, plays());
}

/* ---- the Sleep Timer (src/mp4sleep.h) ----------------------------------------------- */

static slp_timer g_sleep;

void music_sleep_step(void)
{
	const mu_now *mn = mp4c_now();

	if (g_sleep.kind == SLP_OFF) return;
	if (!slp_due(&g_sleep, plat_now_ms(), mn->state == MU_PLAYING, mp4c_at_live(), mn->len)) return;
	fprintf(stderr, "mp4: sleep timer, paused\n");
	mp4c_toggle();
}

void music_sleep_turn(int d)
{
	slp_set(&g_sleep, (slp_kind)(((int)g_sleep.kind + d + SLP_KINDS) % SLP_KINDS), plat_now_ms());
}

const char *music_sleep_text(void)
{
	static char text[48];

	if (g_sleep.kind == SLP_OFF) return T(S_MENU_OFF_TITLE);
	if (g_sleep.kind == SLP_SONG) return T(S_MP4_SLEEP_SONG);
	/* The minutes it has left, which are its whole time as it is set */
	snprintf(text, sizeof text, T(S_MP4_LEN_MIN), slp_left_min(&g_sleep, plat_now_ms()));
	return text;
}

/* The song of `m` that the file at `path` is, or -1: its album by its
 * folder, then its place in it (the songs stand album by album, in the
 * library's own order) */
static int song_at(const ms_lib *m, const char *path)
{
	int al = path ? ml_album_of(&g_mp4, path) : -1, j;

	if (!m || al < 0 || g_mp4.albums[al].kind != ML_MUSIC) return -1;
	for (j = 0; j < g_mp4.albums[al].n; j++)
		if (!strcmp(g_mp4.tracks[g_mp4.albums[al].first + j].path, path)) return m->albums[al].first + j;
	return -1;
}

/* ---- a song's details (DESIGN.md 11.92): what can be done with it, on X ------------ */

static mp4_exit artist_page(app *a, int artist);

typedef enum { MORE_UNQUEUE, MORE_NEXT, MORE_ADD, MORE_ADDTO, MORE_FAV, MORE_UNLIST, MORE_UP, MORE_DOWN, MORE_ARTIST, MORE_ALBUM,
               MORE_MODE, MORE_SLEEP, MORE_IDS } more_id;

/* A song moved in its playlist by its details (Move Up, Move Down): how many
 * places, for the page's cursor to go with it */
static int g_more_moved;

/* The play modes' names, in muq_mode's order (Details' Mode row) */
static const str_id MODE_NAME[MUQ_MODES] = { S_MP4_MODE_ORDER, S_MP4_MODE_ALL, S_MP4_MODE_ONE, S_MP4_MODE_SHUFFLE };

/* The song by its path and its title, the list's own copies: the library
 * and the index can be read again while the list is up (the index's run
 * ending), and what the model pointed at is then gone */
typedef struct {
	void     (*under)(app *a, void *ctx);
	void      *under_ctx;
	char       path[LIB_PATH], title[160];
	const char *in_list;      /* the playlist whose page this is, or NULL */
	int        queue_at;      /* on Up Next: the song's place in what plays; else under 0 */
	more_id    id[MORE_IDS];
	int        n, picked;
	menu_style st;
} more_ctx;

static int more_build(void *ctx, menu_row *rows, int max, const char **heading)
{
	static const str_id NAME[MORE_IDS] = {
		S_MP4_MORE_UNQUEUE,
		S_MP4_MORE_NEXT, S_MP4_MORE_ADD, S_MP4_MORE_ADDTO, S_MP4_MORE_FAV, S_MP4_MORE_UNLIST, S_MP4_MORE_UP,
		S_MP4_MORE_DOWN, S_MP4_MORE_ARTIST, S_MP4_MORE_ALBUM, S_MP4_HINT_MODE, S_MP4_SLEEP,
	};
	more_ctx *c = ctx;
	int i;

	*heading = c->title;
	for (i = 0; i < c->n && i < max; i++) {
		rows[i] = (menu_row){ T(NAME[c->id[i]]), NULL, true };
		if (c->id[i] == MORE_FAV && song_fav(c->path)) rows[i].label = T(S_MP4_MORE_UNFAV);
		if (c->id[i] == MORE_MODE) rows[i].value = T(MODE_NAME[mp4c_mode()]);
		if (c->id[i] == MORE_SLEEP) rows[i].value = music_sleep_text();
	}
	return i;
}

static menu_result more_key(app *a, void *ctx, in_button key, int sel)
{
	more_ctx *c = ctx;

	(void)a;
	/* X closes what X opened */
	if (key == IN_X) return MENU_DONE;
	if (key != IN_ACCEPT || sel < 0 || sel >= c->n) return MENU_STAY;
	/* The mode turns where it is read, and the list stays */
	if (c->id[sel] == MORE_MODE) { mp4_cycle_mode(); return MENU_CHANGED; }
	if (c->id[sel] == MORE_SLEEP) { music_sleep_turn(1); return MENU_CHANGED; }
	c->picked = sel;
	return MENU_DONE;
}

/* The list's rows for the song at `path`: false when it has none */
static int song_at(const ms_lib *m, const char *path);
static int artist_of_song(const ms_lib *m, int song);

static bool more_fill(more_ctx *c, const ms_lib *m, const char *path, bool now)
{
	const int song = song_at(m, path);

	if (!path || !path[0] || (song < 0 && !now && c->queue_at < 0) || strlen(path) >= sizeof c->path) return false;
	snprintf(c->path, sizeof c->path, "%s", path);
	/* On Up Next, a song that waits: out of the list first, the row the
	 * page is for. It is in the list already, so no Add to Up Next */
	if (c->queue_at >= 0) c->id[c->n++] = MORE_UNQUEUE;
	if (song >= 0) {
		snprintf(c->title, sizeof c->title, "%s", m->songs[song].title);
		if (!now) { c->id[c->n++] = MORE_NEXT; if (c->queue_at < 0) c->id[c->n++] = MORE_ADD; }
		c->id[c->n++] = MORE_ADDTO;
		c->id[c->n++] = MORE_FAV;
		/* On a playlist's own page; the favorites' is Remove Favorite, above */
		if (c->in_list && strcmp(c->in_list, PL_FAVORITES)) c->id[c->n++] = MORE_UNLIST;
		/* ...and its place in the list, the favorites' too: up where a
		 * song is over it, down where one is under it */
		if (c->in_list) {
			pl_list l;
			int at = pl_read(g_mp4_root, c->in_list, &l) ? pl_find(&l, path) : -1;

			if (at > 0) c->id[c->n++] = MORE_UP;
			if (at >= 0 && at < l.n - 1) c->id[c->n++] = MORE_DOWN;
			pl_free(&l);
		}
		if (artist_of_song(m, song) >= 0) c->id[c->n++] = MORE_ARTIST;
		c->id[c->n++] = MORE_ALBUM;
	} else {
		/* The song is from outside the library (Menu Music's): how it
		 * plays, and nothing of a library's song. One that waits has
		 * its file's name, as Up Next's row has */
		if (now) snprintf(c->title, sizeof c->title, "%s", mp4c_now()->title);
		else ml_track_name(path, c->title, sizeof c->title);
	}
	if (now) c->id[c->n++] = MORE_MODE;
	if (now) c->id[c->n++] = MORE_SLEEP;
	return true;
}

static void more_backdrop(app *a, void *ctx, float scrim)
{
	more_ctx *c = ctx;

	c->under(a, c->under_ctx);
	ui_scrim_k(a->r, 0, scrim);
}

/* Who the song `song` of `m` is by, as an artist of `m`: its album's, or for
 * a single the artist of its own name; -1 none */
static int artist_of_song(const ms_lib *m, int song)
{
	int artist = m->albums[m->songs[song].album].artist, i;

	for (i = 0; artist < 0 && i < m->nartists; i++)
		if (!strcmp(m->artists[i].name, m->songs[song].artist)) artist = i;
	return artist;
}

/* The details of the song at `path`, over what `under` draws. `now`: the
 * song is the one playing, on Now Playing, so the rows that put it in the
 * queue are left out. How the page under it goes on. */
/* A new playlist, its name asked: true with the name in `out` (PL_NAME),
 * its file made with no songs */
static bool new_playlist(app *a, char *out)
{
	pl_list none = { 0 };
	char *end;

	for (;;) {
		kb_result kr;

		out[0] = '\0';
		kb_capital_next();
		kr = keyboard_prompt(a, T(S_MP4_PL_NAME), out, PL_NAME - (int)sizeof PL_EXT);
		if (kr == KB_POWER) power_off(a);
		if (kr != KB_ACCEPT) return false;
		for (end = out + strlen(out); end > out && end[-1] == ' '; ) *--end = '\0';
		/* A name a file cannot have, or one a playlist has: said, and asked
		 * again. The list is read only for a name a file can have, so it is
		 * empty until then, and freed whether it was read or not */
		if (pl_name_ok(out)) {
			pl_list was = { 0 };
			const bool taken = pl_read(g_mp4_root, out, &was);

			pl_free(&was);
			if (!taken) break;
		}
		if (!result_message(a, T(S_MP4_PL_NEW), T(S_MP4_PL_NAME_BAD)) && !a->running) return false;
	}
	return pl_write(g_mp4_root, out, &none);
}

#define PL_SHOWN 64      /* the playlists a page lists */

/* Add to Playlist: the card's playlists to choose from, New Playlist first */
static mp4_exit add_to_playlist(app *a, more_ctx *c)
{
	static char names[PL_SHOWN][PL_NAME];
	const char *labels[PL_SHOWN + 1];
	char made[PL_NAME], said[PL_NAME + 64];
	const char *to;
	pl_list l;
	int n = pl_names(g_mp4_root, names, PL_SHOWN), i, pick;

	labels[0] = T(S_MP4_PL_NEW);
	for (i = 0; i < n; i++) labels[i + 1] = names[i];
	pick = menu_pick(a, &c->st, c, T(S_MP4_MORE_ADDTO), labels, NULL, n + 1, -1, n > 0 ? 1 : 0);
	if (pick == MENU_PICK_POWER || !a->running || g_mp4_gone) return MP4_CLOSE;
	if (pick < 0) return MP4_BACK;
	if (pick == 0) {
		if (!new_playlist(a, made)) return a->running && !g_mp4_gone ? MP4_BACK : MP4_CLOSE;
		to = made;
	} else {
		to = names[pick - 1];
	}
	pl_read(g_mp4_root, to, &l);
	if (!pl_add(&l, c->path)) {
		snprintf(said, sizeof said, T(S_MP4_SAID_ALREADY), to);
	} else if (pl_write(g_mp4_root, to, &l)) {
		snprintf(said, sizeof said, T(S_MP4_SAID_LISTED), to);
		list_written(to);
	} else {
		/* The card did not take the file (full, or read only): the list is
		 * as it was, and nothing says the song is in it */
		said[0] = '\0';
		uisound_play(DS_SOUND_DENY);
	}
	pl_free(&l);
	if (said[0]) say(UI_GLYPH_LIST, said);
	return MP4_BACK;
}

static mp4_exit more_run(app *a, const char *path, bool now, const char *in_list, int queue_at,
                         void (*under)(app *, void *), void *under_ctx)
{
	more_ctx c = { .under = under, .under_ctx = under_ctx, .picked = -1, .in_list = in_list, .queue_at = queue_at };
	const ms_lib *m = music();
	const unsigned gen = g_mp4_gen;
	int song;
	const char *one;

	if (!more_fill(&c, m, path, now)) { uisound_play(DS_SOUND_DENY); return MP4_BACK; }
	c.st.accent = ZYPEROS_ACCENT;
	c.st.fixed_w = menu_std_width(a);
	c.st.backdrop = more_backdrop;
	menu_run(a, &c.st, more_build, more_key, &c);
	if (!a->running || g_mp4_gone) return MP4_CLOSE;
	/* The library read again under the list: the song may be another, or
	 * gone; the pages under it are told */
	if (gen != g_mp4_gen) return MP4_REBUILT;
	if (c.picked < 0) return MP4_BACK;
	if (c.id[c.picked] == MORE_UNQUEUE) {
		/* Still the same song at that place: the list moved on by itself
		 * while the panel was up, and its places with it */
		const char *at = mp4c_track(c.queue_at);

		if (at && !strcmp(at, c.path) && c.queue_at > mp4c_now()->index && mp4c_queue_remove(c.queue_at)) {
			mp4_queue_edited();
			say(UI_GLYPH_LIST, T(S_MP4_SAID_REMOVED));
		}
		return MP4_BACK;
	}
	/* The song found again by its path: the index may have been read again */
	m = music();
	if ((song = song_at(m, c.path)) < 0) return MP4_BACK;
	switch (c.id[c.picked]) {
	case MORE_NEXT:
	case MORE_ADD: {
		const bool next = c.id[c.picked] == MORE_NEXT;

		/* With nothing playing to put it after, it plays */
		one = c.path;
		if (!mp4c_queue_put(c.path, next)) mp4_play(&one, 1, 0, 0, false, 1.0, NULL, NULL);
		else mp4_queue_edited();
		say(UI_GLYPH_LIST, T(next ? S_MP4_SAID_NEXT : S_MP4_SAID_ADDED));
		return MP4_BACK;
	}
	case MORE_ADDTO: return add_to_playlist(a, &c);
	case MORE_FAV:
		song_fav_flip(c.path);
		return MP4_BACK;
	case MORE_UNLIST: {
		char said[PL_NAME + 64];
		pl_list l;

		if (pl_read(g_mp4_root, in_list, &l) && pl_remove(&l, pl_find(&l, c.path)) && pl_write(g_mp4_root, in_list, &l)) {
			list_written(in_list);
			snprintf(said, sizeof said, T(S_MP4_SAID_UNLISTED), in_list);
			say(UI_GLYPH_LIST, said);
		}
		pl_free(&l);
		return MP4_BACK;
	}
	case MORE_UP:
	case MORE_DOWN: {
		const int d = c.id[c.picked] == MORE_UP ? -1 : 1;
		pl_list l;

		if (pl_read(g_mp4_root, in_list, &l)) {
			const int at = pl_find(&l, c.path);

			if (pl_move(&l, at, at + d) && pl_write(g_mp4_root, in_list, &l)) {
				list_written(in_list);
				g_more_moved = d;
				uisound_play(DS_SOUND_MOVE);
			}
		}
		pl_free(&l);
		return MP4_BACK;
	}
	case MORE_ARTIST: return artist_page(a, artist_of_song(m, song));
	case MORE_ALBUM:  return music_album_page(a, m->songs[song].album);
	default: break;
	}
	return MP4_BACK;
}

/* X on a page's song: its details, and how the page goes on */
static bool more_on_page(app *a, mpage *p, const char *path, const char *in_list, mp4_exit *how)
{
	mp4_exit got;

	g_more_moved = 0;
	got = more_run(a, path, false, in_list, -1, page_under, p);
	/* The cursor with the song that moved */
	if (g_more_moved && p->cursor + g_more_moved >= 0) p->cursor += g_more_moved;
	g_more_moved = 0;
	return after(a, got, how);
}

mp4_exit music_more_now(app *a, void (*under)(app *a, void *ctx), void *ctx)
{
	return more_run(a, mp4c_track(mp4c_now()->index), true, NULL, -1, under, ctx);
}

/* ---- an album, or any list of songs --------------------------------------------- */

typedef struct {
	int   album;            /* the album, or -1 for a list of songs (an artist's) */
	int   artist;           /* that list's artist */
	int  *songs;            /* the list's songs, the page's own */
	int   n;
	char  name[160], by[160], facts[160];
	char  length[48];       /* how long it plays, the facts' last words: "" not known */
	char  end[24], no[16];
	/* A playlist's page: its name (the favorites' PL_FAVORITES), read again
	 * after a song may have left it; "" for any other list */
	char  list[PL_NAME];
} album_ctx;

static void album_facts(album_ctx *c, int year, int n, int ms);

/* The songs of the playlist `name` that are on the card, into `out` */
static int list_songs(const char *name, int *out, int max)
{
	const ms_lib *m = music();
	pl_list l;
	int n = 0, i, s;

	if (!m || !pl_read(g_mp4_root, name, &l)) return 0;
	for (i = 0; i < l.n && n < max; i++)
		if ((s = song_at(m, l.songs[i])) >= 0) out[n++] = s;
	pl_free(&l);
	return n;
}

/* A page's own songs and the words under its cover, from its songs' lengths */
static void album_set(album_ctx *c, int n)
{
	const ms_lib *m = music();
	int ms = 0, i;

	c->n = n;
	for (i = 0; m && i < n; i++) {
		if (m->songs[c->songs[i]].ms <= 0) { ms = 0; break; }
		ms += m->songs[c->songs[i]].ms;
	}
	album_facts(c, 0, n, ms);
}

/* A playlist's page after a song may have left the playlist */
static void album_relist(album_ctx *c)
{
	const ms_lib *m = music();

	if (c->list[0] && m && c->songs) album_set(c, list_songs(c->list, c->songs, m->nsongs));
}

static const int *album_songs(album_ctx *c, int *n)
{
	const ms_lib *m = music();

	if (!m) { *n = 0; return NULL; }
	if (c->album < 0) { *n = c->n; return c->songs; }
	*n = m->albums[c->album].n;
	return &m->order[m->albums[c->album].first];
}

static int album_count(mpage *p)
{
	int n;

	album_songs(p->ctx, &n);
	return n;
}

static const char *album_name_of(void *ctx, int i)
{
	int n;
	const int *s = album_songs(ctx, &n);

	return s && i < n ? music()->songs[s[i]].title : "";
}

static const char *album_end_of(void *ctx, int i)
{
	album_ctx *c = ctx;
	int n;
	const int *s = album_songs(c, &n);

	c->end[0] = '\0';
	if (s && i < n && music()->songs[s[i]].ms > 0) mmss(c->end, sizeof c->end, music()->songs[s[i]].ms / 1000.0);
	return c->end;
}

static int album_mark_of(void *ctx, int i)
{
	int n;
	const int *s = album_songs(ctx, &n);

	return s && i < n ? song_mark(music(), s[i]) : -1;
}

/* A song's place in the list, at the end of its box */
static void album_lead(void *ctx, SDL_Renderer *r, int i, SDL_Rect box, bool focus, SDL_Color ink)
{
	album_ctx *c = ctx;
	TTF_Font *f = page_font(PAGE_CHROME);
	int n;
	const int *s = album_songs(c, &n);
	int no = s && i < n && c->album >= 0 && music()->songs[s[i]].no > 0 ? music()->songs[s[i]].no : i + 1;

	(void)focus;
	snprintf(c->no, sizeof c->no, "%d", no);
	ink.a = (Uint8)(ink.a * 2 / 3);
	ui_text_tabular(r, f, c->no, box.x + DS_LOOK_LIST_NUM, ui_cap_y(f, box.y + box.h / 2), 1, ink);
}

static void album_layout(mpage *p, const shelf_frame *sf, const gl_boxes *b)
{
	const int x = sf->sys.x + DS_MUSIC_COVER + DS_SECTION + DS_ROWS_PLATE_OUT;

	p->col = (SDL_Rect){ x, b->list.y, sf->sys.x + sf->sys.w - x, 0 };
	p->rows = b->media.h / p->row_h;
}

/* The cover and, under it, the album, who it is by, and its facts */
static void album_side(app *a, mpage *p, const shelf_frame *sf, const gl_boxes *b, uint32_t *wait)
{
	album_ctx *c = p->ctx;
	SDL_Renderer *r = a->r;
	TTF_Font *meta = page_font(PAGE_META), *chrome = page_font(PAGE_CHROME);
	SDL_Rect cov = { sf->sys.x, b->list.y, DS_MUSIC_COVER, DS_MUSIC_COVER };
	const ms_lib *m = music();
	char fit[LB_LINE];
	int y = cov.y + cov.h + DS_RELATED, al = c->album;

	if (al < 0 && m && c->n > 0) al = m->songs[c->songs[0]].album;
	ui_lift(r, &cov, ZYPEROS_ACCENT, UI_LIFT_FOCUS_SMALL);
	if (al >= 0) {
		cover_in(a, al, COVER_PX, cov);
	} else {
		/* A list with no song yet has no cover to take: its mark on the
		 * tile the playlists' rows have */
		ui_round_rect(r, &cov, DS_RELATED, ui_col(theme()->raised, 255));
		ui_glyph_draw(r, !strcmp(c->list, PL_FAVORITES) ? UI_GLYPH_HEART : UI_GLYPH_LIST, cov.x + cov.w / 2,
		              cov.y + cov.h / 2, DS_ROWS_THUMB, UI_TEXT_DIM);
	}
	if (ui_text_width(meta, c->name) > cov.w) {
		unsigned phase = mq_phase(MQ_HEAD, c->album, c->artist), next;

		ui_text_marquee(r, meta, c->name, cov.x, ui_cap_y(meta, y + DS_LINE_META / 2), cov.w, phase, UI_TEXT);
		next = ui_pingpong_wait(ui_text_width(meta, c->name) - cov.w, phase);
		if (next < *wait) *wait = next;
	} else {
		ui_text(r, meta, c->name, cov.x, ui_cap_y(meta, y + DS_LINE_META / 2), -1, UI_TEXT);
	}
	y += DS_LINE_META;
	if (c->by[0]) {
		ui_fit_text(chrome, c->by, fit, sizeof fit, cov.w);
		ui_text(r, chrome, fit, cov.x, ui_cap_y(chrome, y + DS_LINE_CHROME / 2), -1, UI_TEXT_SOFT);
		y += DS_LINE_CHROME;
	}
	/* The year and the songs, then how long they play: on one line where
	 * it holds them, and the length on a line of its own where it does not
	 * ("2010 · 16 músicas · 2 h 1 min" under a cover), never cut */
	if (c->length[0]) {
		char both[sizeof c->facts + sizeof c->length + 8];

		snprintf(both, sizeof both, "%s \xc2\xb7 %s", c->facts, c->length);
		if (ui_text_width(chrome, both) <= cov.w) {
			ui_text(r, chrome, both, cov.x, ui_cap_y(chrome, y + DS_LINE_CHROME / 2), -1, UI_TEXT_DIM);
			return;
		}
	}
	ui_fit_text(chrome, c->facts, fit, sizeof fit, cov.w);
	ui_text(r, chrome, fit, cov.x, ui_cap_y(chrome, y + DS_LINE_CHROME / 2), -1, UI_TEXT_DIM);
	if (c->length[0]) {
		y += DS_LINE_CHROME;
		ui_text(r, chrome, c->length, cov.x, ui_cap_y(chrome, y + DS_LINE_CHROME / 2), -1, UI_TEXT_DIM);
	}
}

static int album_hints(mpage *p, key_hint *h)
{
	(void)p;
	h[0] = (key_hint){ "A", T(S_MP4_HINT_PLAY) };
	h[1] = (key_hint){ "B", T(S_CONTROLS_BACK) };
	h[2] = (key_hint){ "X", T(S_GAMES_DETAILS) };
	return 3;
}

static bool album_x(app *a, mpage *p, mp4_exit *how)
{
	album_ctx *c = p->ctx;
	const ms_lib *m = music();
	int n;
	const int *s = album_songs(c, &n);
	bool leave;

	if (!m || !s || p->cursor >= n) return false;
	leave = more_on_page(a, p, g_mp4.tracks[m->songs[s[p->cursor]].track].path, c->list[0] ? c->list : NULL, how);
	if (!leave) album_relist(c);
	return leave;
}


static bool album_accept(app *a, mpage *p, mp4_exit *how)
{
	album_ctx *c = p->ctx;
	const ms_lib *m = music();
	int n;
	const int *s = album_songs(c, &n);

	if (!m || !s) return false;
	/* An album names itself once; a list of many albums' songs lets each
	 * song say its own (mp4c_names_by) */
	if (c->album >= 0)
		return play_songs(a, m, s, n, p->cursor, c->by, g_mp4.albums[c->album].name, how);
	return play_songs(a, m, s, n, p->cursor, NULL, NULL, how);
}

/* The words under the cover: "2021 · 9 songs · 36 min" */
static void album_facts(album_ctx *c, int year, int n, int ms)
{
	char songs[64];
	size_t k = 0;

	length_words(ms, c->length, sizeof c->length);
	snprintf(songs, sizeof songs, TN(S_MP4_N_SONGS, n), n);
	c->facts[0] = '\0';
	if (year > 0) k += (size_t)snprintf(c->facts + k, sizeof c->facts - k, "%d \xc2\xb7 ", year);
	snprintf(c->facts + k, sizeof c->facts - k, "%s", songs);
}

static mp4_exit songs_page(app *a, album_ctx *c, const char *heading, int at)
{
	mpage p = {
		.ctx = c, .count = album_count, .name_of = album_name_of, .end_of = album_end_of,
		.lead = album_lead, .mark_of = album_mark_of, .layout = album_layout, .side = album_side,
		.hints = album_hints, .accept = album_accept, .x_key = album_x,
		.empty = T(S_MP4_PL_EMPTY),
		.row_h = DS_LOOK_LIST_ROW, .lead_w = DS_LOOK_LIST_NUM + DS_ROWS_LEAD_GAP, .cursor = at,
	};

	snprintf(p.heading, sizeof p.heading, "%s", heading);
	return page_run(a, &p);
}

mp4_exit music_album_page(app *a, int album)
{
	const ms_lib *m = music();
	album_ctx c = { .album = album, .artist = -1 };
	char heading[300];
	int i, at = 0, n;
	const int *s;

	if (!m || album < 0 || album >= m->nalbums || m->albums[album].n <= 0) return MP4_BACK;
	snprintf(c.name, sizeof c.name, "%s", g_mp4.albums[album].name);
	if (m->albums[album].artist >= 0) snprintf(c.by, sizeof c.by, "%s", m->artists[m->albums[album].artist].name);
	album_facts(&c, m->albums[album].year, m->albums[album].n, m->albums[album].ms);
	if (c.by[0] && strcmp(c.by, c.name)) snprintf(heading, sizeof heading, "%s / %s", c.by, c.name);
	else snprintf(heading, sizeof heading, "%s / %s", T(S_SYSMENU_MP4_ALBUMS), c.name);
	/* On the song that plays, when it is one of these */
	s = album_songs(&c, &n);
	for (i = 0; s && i < n; i++)
		if (song_mark(m, s[i]) >= 0) at = i;
	return songs_page(a, &c, heading, at);
}

/* ---- an artist ------------------------------------------------------------------ */

/* The artist by name: the artists are listed again when the index is read
 * again, and a place in the old list is then another artist's, or none's */
typedef struct { int artist; char name[160], end[80]; } artist_ctx;

static int artist_count(mpage *p)
{
	const ms_lib *m = music();
	artist_ctx *c = p->ctx;
	int i;

	if (!m) return 0;
	if (c->artist < 0 || c->artist >= m->nartists || strcmp(m->artists[c->artist].name, c->name)) {
		c->artist = -1;
		for (i = 0; i < m->nartists; i++)
			if (!strcmp(m->artists[i].name, c->name)) c->artist = i;
	}
	return c->artist >= 0 ? m->artists[c->artist].n + 1 : 0;
}

static const char *artist_name_of(void *ctx, int i)
{
	const ms_lib *m = music();
	artist_ctx *c = ctx;

	if (i == 0 || !m || c->artist < 0 || i > m->artists[c->artist].n) return T(S_MP4_ALL_SONGS);
	return g_mp4.albums[m->albums_of[m->artists[c->artist].first + i - 1]].name;
}

static const char *artist_end_of(void *ctx, int i)
{
	const ms_lib *m = music();
	artist_ctx *c = ctx;
	const ms_artist *ar;
	char songs[64];

	c->end[0] = '\0';
	if (!m || c->artist < 0 || i > m->artists[c->artist].n) return c->end;
	ar = &m->artists[c->artist];
	if (i == 0) {
		snprintf(c->end, sizeof c->end, TN(S_MP4_N_SONGS, ar->nsongs), ar->nsongs);
	} else {
		const ms_album *al = &m->albums[m->albums_of[ar->first + i - 1]];

		snprintf(songs, sizeof songs, TN(S_MP4_N_SONGS, al->n), al->n);
		if (al->year > 0) snprintf(c->end, sizeof c->end, "%d \xc2\xb7 %s", al->year, songs);
		else snprintf(c->end, sizeof c->end, "%s", songs);
	}
	return c->end;
}

static void artist_lead(void *ctx, SDL_Renderer *r, int i, SDL_Rect box, bool focus, SDL_Color ink)
{
	const ms_lib *m = music();
	artist_ctx *c = ctx;

	(void)ink;
	if (i == 0 || !m || c->artist < 0 || i > m->artists[c->artist].n) thumb_mark(r, box, UI_GLYPH_NOTE, focus);
	else cover_in(g_lead_app, m->albums_of[m->artists[c->artist].first + i - 1], THUMB_PX, thumb_box(box));
}

static int open_hints(mpage *p, key_hint *h)
{
	int n = 0;

	h[n++] = (key_hint){ "A", T(S_GAMES_OPEN) };
	h[n++] = (key_hint){ "B", T(S_CONTROLS_BACK) };
	if (p->letter_of) h[n++] = (key_hint){ "L1/R1", T(S_MP4_HINT_LETTER) };
	return n;
}

static bool artist_accept(app *a, mpage *p, mp4_exit *how)
{
	const ms_lib *m = music();
	artist_ctx *c = p->ctx;
	mp4_exit got;

	if (!m || c->artist < 0 || p->cursor > m->artists[c->artist].n) return false;
	if (p->cursor == 0) {
		album_ctx s = { .album = -1, .artist = c->artist };
		char heading[300];
		s.songs = calloc((size_t)m->nsongs + 1, sizeof *s.songs);
		if (!s.songs) return false;
		snprintf(s.name, sizeof s.name, "%s", T(S_MP4_ALL_SONGS));
		snprintf(s.by, sizeof s.by, "%s", m->artists[c->artist].name);
		album_set(&s, ms_songs_by(&g_mp4, m, c->artist, s.songs, m->nsongs));
		snprintf(heading, sizeof heading, "%s / %s", s.by, s.name);
		got = songs_page(a, &s, heading, 0);
		free(s.songs);
	} else {
		got = music_album_page(a, m->albums_of[m->artists[c->artist].first + p->cursor - 1]);
	}
	if (got == MP4_BACK) return false;
	*how = got;
	return true;
}

static mp4_exit artist_page(app *a, int artist)
{
	const ms_lib *lib = music();
	artist_ctx c = { .artist = artist };
	mpage p = {
		.ctx = &c, .count = artist_count, .name_of = artist_name_of, .end_of = artist_end_of,
		.lead = artist_lead, .layout = layout_wide, .hints = open_hints, .accept = artist_accept,
		.row_h = DS_LIST_ROW, .lead_w = DS_ROWS_THUMB + DS_ROWS_LEAD_GAP,
	};

	if (!lib || artist < 0 || artist >= lib->nartists) return MP4_BACK;
	snprintf(c.name, sizeof c.name, "%s", lib->artists[artist].name);
	snprintf(p.heading, sizeof p.heading, "%s / %s", T(S_MP4_LIB_ARTISTS), c.name);
	return page_run(a, &p);
}

/* ---- the artists ------------------------------------------------------------------ */

static char g_end[80];

static int artists_count(mpage *p) { (void)p; return music() ? music()->nartists : 0; }
/* The artist at row `i`, or NULL: the list may have been made again since
 * the rows were counted */
static const ms_artist *artist_row(int i)
{
	const ms_lib *m = music();

	return m && i >= 0 && i < m->nartists ? &m->artists[i] : NULL;
}

static const char *artists_name_of(void *ctx, int i)
{
	const ms_artist *ar = artist_row(i);

	(void)ctx;
	return ar ? ar->name : "";
}

static const char *artists_end_of(void *ctx, int i)
{
	const ms_artist *ar = artist_row(i);

	(void)ctx;
	if (!ar) return "";
	if (ar->n > 0) snprintf(g_end, sizeof g_end, TN(S_MP4_N_ALBUMS, ar->n), ar->n);
	else           snprintf(g_end, sizeof g_end, TN(S_MP4_N_SONGS, ar->nsongs), ar->nsongs);
	return g_end;
}

static void artists_lead(void *ctx, SDL_Renderer *r, int i, SDL_Rect box, bool focus, SDL_Color ink)
{
	const ms_lib *m = music();
	const ms_artist *ar = artist_row(i);

	(void)ctx; (void)ink;
	if (!ar) return;
	/* The artist's latest album's cover; one with singles alone has no
	 * record, and gets the mark */
	if (ar->n > 0) cover_in(g_lead_app, m->albums_of[ar->first + ar->n - 1], THUMB_PX, thumb_box(box));
	else thumb_mark(r, box, UI_GLYPH_PERSON, focus);
}

static bool artists_accept(app *a, mpage *p, mp4_exit *how)
{
	mp4_exit got = artist_page(a, p->cursor);

	if (got == MP4_BACK) return false;
	*how = got;
	return true;
}

static mp4_exit artists_page(app *a)
{
	mpage p = {
		.count = artists_count, .name_of = artists_name_of, .end_of = artists_end_of, .lead = artists_lead,
		.layout = layout_wide, .hints = open_hints, .accept = artists_accept, .letter_of = artists_name_of,
		.row_h = DS_LIST_ROW, .lead_w = DS_ROWS_THUMB + DS_ROWS_LEAD_GAP,
	};

	snprintf(p.heading, sizeof p.heading, "%s / %s", T(S_SYSMENU_MP4_MUSIC), T(S_MP4_LIB_ARTISTS));
	return page_run(a, &p);
}

/* ---- the songs ---------------------------------------------------------------------- */

static int all_count(mpage *p) { (void)p; return music() ? music()->nsongs : 0; }
/* The song at row `i` of every song by title, or NULL */
static const ms_song *all_row(int i)
{
	const ms_lib *m = music();

	return m && i >= 0 && i < m->nsongs ? &m->songs[m->az[i]] : NULL;
}

static const char *all_name_of(void *ctx, int i) { (void)ctx; return all_row(i) ? all_row(i)->title : ""; }
static const char *all_end_of(void *ctx, int i) { (void)ctx; return all_row(i) ? all_row(i)->artist : ""; }
static int all_mark_of(void *ctx, int i) { (void)ctx; return all_row(i) ? song_mark(music(), music()->az[i]) : -1; }

static int play_hints(mpage *p, key_hint *h)
{
	int n = 0;

	h[n++] = (key_hint){ "A", T(S_MP4_HINT_PLAY) };
	h[n++] = (key_hint){ "B", T(S_CONTROLS_BACK) };
	h[n++] = (key_hint){ "X", T(S_GAMES_DETAILS) };
	if (p->letter_of) h[n++] = (key_hint){ "L1/R1", T(S_MP4_HINT_LETTER) };
	return n;
}


static bool all_x(app *a, mpage *p, mp4_exit *how)
{
	const ms_lib *m = music();

	if (!m || p->cursor >= m->nsongs) return false;
	return more_on_page(a, p, g_mp4.tracks[m->songs[m->az[p->cursor]].track].path, NULL, how);
}

static bool all_accept(app *a, mpage *p, mp4_exit *how)
{
	const ms_lib *m = music();

	return m ? play_songs(a, m, m->az, m->nsongs, p->cursor, NULL, NULL, how) : false;
}

static mp4_exit all_songs_page(app *a)
{
	mpage p = {
		.count = all_count, .name_of = all_name_of, .end_of = all_end_of, .mark_of = all_mark_of,
		.layout = layout_wide, .hints = play_hints, .accept = all_accept, .letter_of = all_name_of,
		.x_key = all_x,
		.row_h = DS_LOOK_LIST_ROW,
	};

	snprintf(p.heading, sizeof p.heading, "%s / %s", T(S_SYSMENU_MP4_MUSIC), T(S_MP4_LIB_SONGS));
	return page_run(a, &p);
}

/* ---- the playlists (DESIGN.md 11.92) ---------------------------------------------------- */

/* The lists ZyperOS keeps by itself, before the card's own */
typedef enum { KL_FAV, KL_ADDED, KL_PLAYED, KL_MOST, KL_KEPT } kept_id;
#define KEPT_SONGS 50     /* the most a kept list holds, the favorites apart */

static const str_id KEPT_NAME[KL_KEPT] = { S_MP4_PL_FAVORITES, S_MP4_PL_ADDED, S_MP4_PL_PLAYED, S_MP4_PL_MOST };

/* qsort has no context: the songs' times stand here */
static const long long *g_added_at;

static int by_added(const void *a, const void *b)
{
	const long long x = g_added_at[*(const int *)a], y = g_added_at[*(const int *)b];

	if (x != y) return x > y ? -1 : 1;
	return *(const int *)a - *(const int *)b;
}

/* A kept list's songs into `out` (room for every song): how many */
static int kept_songs(kept_id k, int *out)
{
	const ms_lib *m = music();
	int n = 0, i, s;

	if (!m) return 0;
	if (k == KL_FAV) return list_songs(PL_FAVORITES, out, m->nsongs);
	if (k == KL_ADDED) {
		/* By the time each file has in the index, the newest first; a
		 * song the index has not read yet has no time, and is last */
		long long *at = calloc((size_t)m->nsongs + 1, sizeof *at);

		if (!at) return 0;
		for (i = 0; i < m->nsongs; i++) {
			const mi_song *g = mp4idx_song(g_mp4.tracks[m->songs[i].track].path);

			at[i] = g ? g->mtime : 0;
			out[i] = i;
		}
		g_added_at = at;
		qsort(out, (size_t)m->nsongs, sizeof *out, by_added);
		for (n = 0; n < m->nsongs && n < KEPT_SONGS && at[out[n]] > 0; n++) { }
		free(at);
		return n;
	}
	{
		const mp_plays *p = plays();
		int top[KEPT_SONGS], got = k == KL_PLAYED ? mp_recent(p, top, KEPT_SONGS) : mp_most(p, top, KEPT_SONGS);

		/* No more than the card's songs, whatever the record says */
		for (i = 0; i < got && n < m->nsongs; i++)
			if ((s = song_at(m, p->plays[top[i]].song)) >= 0) out[n++] = s;
	}
	return n;
}

/* Menu Music's row, under the card's playlists (Board 18): the songs of the
 * card's Menu Music folder (src/bgm.h), which play behind the menus, played
 * in the player as they are, so they need not be in Music too. They are no
 * songs of the library: no page lists them, A plays them from the first. */
typedef struct {
	char names[PL_SHOWN][PL_NAME];
	int  n;
	int  tunes;                         /* Menu Music's songs: 0, no row */
	int  songs[KL_KEPT + PL_SHOWN];     /* how many songs each has */
	bool fresh;                         /* read since the card's playlists last changed */
	char end[64];
} lists_ctx;

/* Menu Music's songs as the player takes them, by their paths from the
 * card, into `out` (the caller's to free with tunes_free; NULL to count) */
static int tunes_list(char ***out)
{
	char dir[LIB_PATH * 2], **paths;
	bgm_list l = { 0 };
	int n, i;

	snprintf(dir, sizeof dir, "%s/" BGM_CARD_DIR, g_mp4_root);
	bgm_scan(dir, &l);
	n = l.n;
	if (out) {
		*out = paths = n > 0 ? calloc((size_t)n, sizeof *paths) : NULL;
		for (i = 0; paths && i < n; i++) {
			size_t len = strlen(BGM_CARD_DIR) + strlen(l.names[i]) + 2;

			if ((paths[i] = malloc(len))) snprintf(paths[i], len, BGM_CARD_DIR "/%s", l.names[i]);
		}
		if (!paths) n = 0;
	}
	bgm_free(&l);
	return n;
}

static void tunes_free(char **paths, int n)
{
	int i;

	for (i = 0; paths && i < n; i++) free(paths[i]);
	free(paths);
}

static int lists_count(mpage *p)
{
	lists_ctx *c = p->ctx;
	const ms_lib *m = music();
	int *tmp, i;

	if (!c->fresh && m && (tmp = calloc((size_t)m->nsongs + 1, sizeof *tmp))) {
		c->n = pl_names(g_mp4_root, c->names, PL_SHOWN);
		for (i = 0; i < KL_KEPT; i++) c->songs[i] = kept_songs((kept_id)i, tmp);
		for (i = 0; i < c->n; i++) c->songs[KL_KEPT + i] = list_songs(c->names[i], tmp, m->nsongs);
		free(tmp);
		c->tunes = tunes_list(NULL);
		c->fresh = true;
	}
	return KL_KEPT + c->n + (c->tunes > 0) + 1;
}

static const char *lists_name_of(void *ctx, int i)
{
	lists_ctx *c = ctx;

	if (i < KL_KEPT) return T(KEPT_NAME[i]);
	if (i < KL_KEPT + c->n) return c->names[i - KL_KEPT];
	return c->tunes > 0 && i == KL_KEPT + c->n ? T(S_SYSMENU_MENU_MUSIC) : T(S_MP4_PL_NEW);
}

static const char *lists_end_of(void *ctx, int i)
{
	lists_ctx *c = ctx;

	c->end[0] = '\0';
	if (i < KL_KEPT + c->n) snprintf(c->end, sizeof c->end, TN(S_MP4_N_SONGS, c->songs[i]), c->songs[i]);
	else if (c->tunes > 0 && i == KL_KEPT + c->n) snprintf(c->end, sizeof c->end, TN(S_MP4_N_SONGS, c->tunes), c->tunes);
	return c->end;
}

static void lists_lead(void *ctx, SDL_Renderer *r, int i, SDL_Rect box, bool focus, SDL_Color ink)
{
	static const ui_glyph MARK[KL_KEPT] = { UI_GLYPH_HEART, UI_GLYPH_DISC, UI_GLYPH_CLOCK, UI_GLYPH_TROPHY };
	lists_ctx *c = ctx;

	(void)ink;
	thumb_mark(r, box, i < KL_KEPT ? MARK[i] : i < KL_KEPT + c->n ? UI_GLYPH_LIST
	           : c->tunes > 0 && i == KL_KEPT + c->n ? UI_GLYPH_NOTE : UI_GLYPH_PLUS, focus);
}

static bool lists_accept(app *a, mpage *p, mp4_exit *how)
{
	lists_ctx *c = p->ctx;
	const ms_lib *m = music();
	album_ctx s = { .album = -1, .artist = -1 };
	char heading[300], made[PL_NAME];
	mp4_exit got;

	/* Whatever is opened or made, the counts are read again after */
	c->fresh = false;
	if (c->tunes > 0 && p->cursor == KL_KEPT + c->n) {
		/* Menu Music: its songs from the first, unless one of them plays
		 * already, and Now Playing over this page */
		char **paths = NULL;
		int n = tunes_list(&paths);

		if (n <= 0) { tunes_free(paths, n); uisound_play(DS_SOUND_DENY); return false; }
		if (!loaded() || strncmp(mp4c_path(), BGM_CARD_DIR "/", strlen(BGM_CARD_DIR) + 1))
			mp4_play((const char **)paths, n, 0, 0, false, 1.0, NULL, NULL);
		tunes_free(paths, n);
		/* Nothing of it took: no song to show */
		if (!mp4c_track(mp4c_now()->index)) { uisound_play(DS_SOUND_DENY); return false; }
		got = mp4_now_screen(a);
		return after(a, got, how);
	}
	if (p->cursor >= KL_KEPT + c->n) {
		if (!new_playlist(a, made)) {
			if (!a->running || g_mp4_gone) { *how = MP4_CLOSE; return true; }
			return false;
		}
		say(UI_GLYPH_PLUS, made);
		return false;
	}
	if (!m || !(s.songs = calloc((size_t)m->nsongs + 1, sizeof *s.songs))) return false;
	if (p->cursor < KL_KEPT) {
		snprintf(s.name, sizeof s.name, "%s", T(KEPT_NAME[p->cursor]));
		if (p->cursor == KL_FAV) snprintf(s.list, sizeof s.list, "%s", PL_FAVORITES);
		album_set(&s, kept_songs((kept_id)p->cursor, s.songs));
	} else {
		snprintf(s.name, sizeof s.name, "%s", c->names[p->cursor - KL_KEPT]);
		snprintf(s.list, sizeof s.list, "%s", s.name);
		album_set(&s, list_songs(s.list, s.songs, m->nsongs));
	}
	snprintf(s.by, sizeof s.by, "%s", T(S_MP4_PL_KIND));
	snprintf(heading, sizeof heading, "%s / %s", T(S_MP4_LIB_PLAYLISTS), s.name);
	got = songs_page(a, &s, heading, 0);
	free(s.songs);
	return after(a, got, how);
}

/* X on one of the card's own playlists: Rename Playlist and Delete
 * Playlist, in a list under its name. The ones ZyperOS keeps by itself,
 * the favorites and Menu Music have neither. */
static bool lists_own(const mpage *p)
{
	const lists_ctx *c = p->ctx;

	return p->cursor >= KL_KEPT && p->cursor < KL_KEPT + c->n;
}

static int lists_hints(mpage *p, key_hint *h)
{
	int n = open_hints(p, h);

	if (lists_own(p)) h[n++] = (key_hint){ "X", T(S_GAMES_DETAILS) };
	return n;
}

typedef struct { const char *name; int picked; } pl_more;

static int pl_more_build(void *ctx, menu_row *rows, int max, const char **heading)
{
	pl_more *x = ctx;

	(void)max;
	*heading = x->name;
	rows[0] = (menu_row){ T(S_MP4_PL_RENAME), NULL, true };
	rows[1] = (menu_row){ T(S_MP4_PL_DELETE), NULL, true };
	return 2;
}

static menu_result pl_more_key(app *a, void *ctx, in_button key, int sel)
{
	pl_more *x = ctx;

	(void)a;
	if (key == IN_X) return MENU_DONE;
	if (key != IN_ACCEPT || sel < 0 || sel > 1) return MENU_STAY;
	x->picked = sel;
	return MENU_DONE;
}

static bool lists_x(app *a, mpage *p, mp4_exit *how)
{
	lists_ctx *c = p->ctx;
	char name[PL_NAME], to[PL_NAME], q[PL_NAME + 200], *end;
	pl_more x = { .picked = -1 };

	if (!lists_own(p)) return false;
	/* Its own copy: the page's names are read again under the panels */
	snprintf(name, sizeof name, "%s", c->names[p->cursor - KL_KEPT]);
	x.name = name;
	menu_run(a, &(menu_style){ .accent = ZYPEROS_ACCENT, .fixed_w = menu_std_width(a) }, pl_more_build, pl_more_key, &x);
	if (!a->running || g_mp4_gone) { *how = MP4_CLOSE; return true; }
	c->fresh = false;
	if (x.picked == 0) {
		for (;;) {
			snprintf(to, sizeof to, "%s", name);
			const kb_result kr = keyboard_prompt(a, T(S_MP4_PL_RENAME), to, PL_NAME - (int)sizeof PL_EXT);

			if (kr == KB_POWER) power_off(a);
			if (kr != KB_ACCEPT) break;
			for (end = to + strlen(to); end > to && end[-1] == ' '; ) *--end = '\0';
			/* The same name: nothing to do. A name a file cannot have, or
			 * one a playlist has: said, and asked again */
			if (!strcmp(to, name) || pl_rename(g_mp4_root, name, to)) break;
			if (!result_message(a, T(S_MP4_PL_RENAME), T(S_MP4_PL_NAME_BAD)) && !a->running) break;
		}
	} else if (x.picked == 1) {
		cq_text(CQ_PLAYLIST_DELETE, q, sizeof q, name);
		if (confirm_ask(a, CQ_PLAYLIST_DELETE, q) && a->running) pl_delete(g_mp4_root, name);
	}
	if (!a->running || g_mp4_gone) { *how = MP4_CLOSE; return true; }
	c->fresh = false;
	return false;
}

static mp4_exit playlists_page(app *a)
{
	static lists_ctx c;
	mpage p = {
		.ctx = &c, .count = lists_count, .name_of = lists_name_of, .end_of = lists_end_of, .lead = lists_lead,
		.layout = layout_wide, .hints = lists_hints, .accept = lists_accept, .x_key = lists_x,
		.row_h = DS_LIST_ROW, .lead_w = DS_ROWS_THUMB + DS_ROWS_LEAD_GAP,
	};

	c.fresh = false;
	snprintf(p.heading, sizeof p.heading, "%s / %s", T(S_SYSMENU_MP4_MUSIC), T(S_MP4_LIB_PLAYLISTS));
	return page_run(a, &p);
}

/* ---- Up Next: the songs that will play (DESIGN.md 11.92) ------------------------------ */

static char g_q_name[160], g_q_end[200];

static int queue_count(mpage *p)
{
	const mu_now *mn = mp4c_now();

	(void)p;
	return loaded() && mn->count > mn->index ? mn->count - mn->index : 0;
}

static const char *queue_path(int i) { return mp4c_track(mp4c_now()->index + i); }

static const char *queue_name_of(void *ctx, int i)
{
	const ms_lib *m = music();
	const char *path = queue_path(i), *file;
	int s = song_at(m, path);

	(void)ctx;
	if (s >= 0) return m->songs[s].title;
	if (!path) return "";
	file = strrchr(path, '/');
	ml_track_name(file ? file + 1 : path, g_q_name, sizeof g_q_name);
	return g_q_name;
}

static const char *queue_end_of(void *ctx, int i)
{
	const ms_lib *m = music();
	int s = song_at(m, queue_path(i));

	(void)ctx;
	if (i == 0) return T(mp4c_now()->state == MU_PAUSED ? S_MP4_ROW_PAUSED : S_MP4_ROW_PLAYING);
	snprintf(g_q_end, sizeof g_q_end, "%s", s >= 0 ? m->songs[s].artist : "");
	return g_q_end;
}

static void queue_lead(void *ctx, SDL_Renderer *r, int i, SDL_Rect box, bool focus, SDL_Color ink)
{
	const char *path = queue_path(i);
	int al = path ? ml_album_of(&g_mp4, path) : -1;

	(void)ctx; (void)ink;
	if (al >= 0) cover_in(g_lead_app, al, THUMB_PX, thumb_box(box));
	else thumb_mark(r, box, UI_GLYPH_NOTE, focus);
}

static int queue_mark_of(void *ctx, int i) { (void)ctx; return i == 0 ? UI_GLYPH_PLAY : -1; }

static int queue_hints(mpage *p, key_hint *h)
{
	int n = 0;

	h[n++] = (key_hint){ "A", T(p->cursor == 0 && mp4c_now()->state == MU_PLAYING ? S_MP4_HINT_PAUSE : S_MP4_HINT_PLAY) };
	h[n++] = (key_hint){ "B", T(S_CONTROLS_BACK) };
	h[n++] = (key_hint){ "X", T(S_GAMES_DETAILS) };
	return n;
}

static bool queue_accept(app *a, mpage *p, mp4_exit *how)
{
	(void)a; (void)how;
	/* The song playing pauses and plays; another is played now, and the
	 * list goes on from it */
	if (p->cursor == 0) mp4c_toggle();
	else if (mp4c_queue_jump(mp4c_now()->index + p->cursor)) p->cursor = 0;
	return false;
}

/* X on Up Next: the song's details, as on every list of songs. The song that
 * plays has Now Playing's; one that waits has Remove from Up Next first. */
static bool queue_x(app *a, mpage *p, mp4_exit *how)
{
	const int at = mp4c_now()->index + p->cursor;

	return after(a, more_run(a, mp4c_track(at), p->cursor == 0, NULL, p->cursor > 0 ? at : -1, page_under, p), how);
}

mp4_exit music_up_next(app *a)
{
	mpage p = {
		.count = queue_count, .name_of = queue_name_of, .end_of = queue_end_of, .lead = queue_lead,
		.mark_of = queue_mark_of, .layout = layout_wide, .hints = queue_hints, .accept = queue_accept,
		.x_key = queue_x, .in_now = true,
		.row_h = DS_LIST_ROW, .lead_w = DS_ROWS_THUMB + DS_ROWS_LEAD_GAP,
	};

	snprintf(p.heading, sizeof p.heading, "%s / %s", T(S_MP4_LIB_NOW), T(S_MP4_UP_NEXT));
	return page_run(a, &p);
}

/* ---- Lyrics: the song's words (DESIGN.md 11.92) ---------------------------------------- */

/* Where MP4 writes the words a song's tags carry, for this to read: off the
 * card, since they are read once and never kept */
#define LYR_TMP    "/tmp/zyperos-lyrics.txt"
#define LYR_MAX    (512L * 1024)
/* How long MP4 has to answer about a song's tags before it has no words */
#define LYR_WAIT   3000

static struct {
	char     song[LIB_PATH];
	lyr_text text;
	bool     have, asked, done;
	unsigned asked_ms;
} g_lyr;

static void lyrics_read(const char *file)
{
	size_t len = 0;
	char *text = file_read(file, LYR_MAX, &len);

	if (!text) return;
	g_lyr.have = lyr_parse(text, &g_lyr.text);
	free(text);
}

/* The words of the song that plays, brought up to date: its own .lrc file
 * first (a line a time), then what its tags carry, which MP4 reads. True
 * when what the page shows changed. */
static bool lyrics_step(void)
{
	const char *path = mp4c_track(mp4c_now()->index);
	char file[LIB_PATH * 2], lrc[LIB_PATH + 8], got[LIB_PATH];
	const mi_song *g;
	bool ok;

	if (!path) path = "";
	if (strcmp(path, g_lyr.song)) {
		lyr_free(&g_lyr.text);
		g_lyr.have = g_lyr.asked = g_lyr.done = false;
		snprintf(g_lyr.song, sizeof g_lyr.song, "%s", path);
		if (path[0] && lyr_file_for(path, lrc, (int)sizeof lrc)) {
			snprintf(file, sizeof file, "%s/%s", g_mp4_root, lrc);
			lyrics_read(file);
		}
		g = path[0] ? mp4idx_song(path) : NULL;
		/* Its file had them, or the index says its tags have none, or there
		 * is no MP4 to ask (a shot): settled */
		if (g_lyr.have || !path[0] || shot_path || (g && g->lyrics == MI_LYRICS_NONE)) { g_lyr.done = true; return true; }
		g_lyr.asked = mp4c_lyrics_ask(path, LYR_TMP);
		g_lyr.asked_ms = plat_now_ms();
		return true;
	}
	if (g_lyr.done) return false;
	if (mp4c_lyrics_take(got, sizeof got, &ok) && !strcmp(got, g_lyr.song)) {
		if (ok) lyrics_read(LYR_TMP);
		g_lyr.done = true;
		return true;
	}
	/* MP4 was starting: asked again; no answer at all: no words */
	if (!g_lyr.asked && plat_now_ms() - g_lyr.asked_ms > 500) {
		g_lyr.asked = mp4c_lyrics_ask(g_lyr.song, LYR_TMP);
		g_lyr.asked_ms = plat_now_ms();
	} else if (plat_now_ms() - g_lyr.asked_ms > LYR_WAIT) {
		g_lyr.done = true;
		return true;
	}
	return false;
}

/* The page. `pos` is the line in the middle, a fraction while it glides. */
static void lyrics_draw(app *a, float pos, int sung, uint32_t *wait)
{
	SDL_Renderer *r = a->r;
	const shelf_frame sf = games_frame();
	const gl_boxes b = gl_boxes_for(sf.sys, ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H);
	TTF_Font *meta = page_font(PAGE_META), *chrome = page_font(PAGE_CHROME), *big = ui_font(UI_F_MENU);
	const mu_now *mn = mp4c_now();
	const SDL_Rect area = { sf.sys.x, b.list.y, sf.sys.w, b.media.h };
	const int sys_cy = sf.sys.y + sf.sys.h / 2, mid = area.y + area.h / 2;
	const int step = g_lyr.have && g_lyr.text.timed ? DS_LIST_ROW : DS_LOOK_LIST_ROW;
	SDL_Rect bar = { area.x, area.y + area.h + DS_SECTION, area.w, UI_BAR_H };
	char head[300], fit[LB_LINE], t0[16], t1[16], times[40];
	key_hint h[KEYHINTS_MAX];
	unsigned corner;
	int nh = 0, tw, i;

	SDL_SetRenderDrawColor(r, UI_BG_R, UI_BG_G, UI_BG_B, 255);
	SDL_RenderClear(r);
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	ui_lift(r, &(SDL_Rect){ 0, ZYPEROS_SCREEN_H - sf.keys.h * 6, ZYPEROS_SCREEN_W, sf.keys.h * 12 },
	        ZYPEROS_ACCENT, UI_LIFT_WASH);

	/* The song and who it is by on the shelf's line, its time at the end */
	if (mn->artist[0]) snprintf(head, sizeof head, "%s \xc2\xb7 %s", mn->title, mn->artist);
	else snprintf(head, sizeof head, "%s", mn->title);
	mmss(t0, sizeof t0, mn->at);
	mmss(t1, sizeof t1, mn->len);
	snprintf(times, sizeof times, "%s / %s", t0, t1);
	tw = ui_text_tabular_width(chrome, times);
	ui_fit_text(meta, head, fit, sizeof fit, sf.sys.w - tw - DS_HINTS_GAP);
	ui_text(r, meta, fit, sf.sys.x, ui_cap_y(meta, sys_cy), -1, UI_TEXT_SOFT);
	ui_text_tabular(r, chrome, times, sf.sys.x + sf.sys.w, ui_cap_y(chrome, sys_cy), 1, UI_TEXT_DIM);

	if (!g_lyr.have) {
		/* Still asked about: nothing said yet, so no "none" flashes by */
		if (g_lyr.done) {
			ui_text(r, meta, T(S_MP4_LYRICS_NONE), area.x + area.w / 2, ui_cap_y(meta, mid), 0, UI_TEXT_SOFT);
			/* ...and where to get them, on a handheld that can */
			if (plat_has_wifi()) {
				ui_fit_text(meta, T(S_MP4_LYRICS_NONE_HOW), fit, sizeof fit, area.w);
				ui_text(r, meta, fit, area.x + area.w / 2, ui_cap_y(meta, mid + step), 0, UI_TEXT_DIM);
			}
		}
	} else {
		SDL_RenderSetClipRect(r, &area);
		for (i = 0; i < g_lyr.text.n; i++) {
			const int y = mid + (int)lroundf(((float)i - pos) * (float)step);
			const char *line = g_lyr.text.lines[i].text;

			if (y < area.y - step || y > area.y + area.h + step || !line[0]) continue;
			if (i == sung) {
				/* The line that is sung: larger, in **text**, on two lines
				 * where one does not hold it, never cut */
				char two[2][LB_LINE];
				int n = ui_balance_lines(big, line, area.w, 2, two), k;

				for (k = 0; k < n; k++)
					ui_text(r, big, two[k], area.x, ui_cap_y(big, y + (2 * k - (n - 1)) * DS_LINE_MENU / 2), -1, UI_TEXT);
			} else {
				ui_fit_text(meta, line, fit, sizeof fit, area.w);
				ui_text(r, meta, fit, area.x, ui_cap_y(meta, y), -1, g_lyr.text.timed ? UI_TEXT_DIM : UI_TEXT_SOFT);
			}
		}
		SDL_RenderSetClipRect(r, NULL);
	}
	/* Where the song is, under the words */
	ui_round_rect(r, &bar, UI_BAR_H / 2, ui_col(theme()->track, 255));
	if (mn->len > 0) {
		bar.w = (int)(area.w * (mn->at < 0 ? 0 : mn->at > mn->len ? 1 : mn->at / mn->len) + 0.5);
		if (bar.w >= UI_BAR_H) ui_round_rect(r, &bar, UI_BAR_H / 2, ui_col(theme()->accent_ink, 255));
	}
	h[nh++] = (key_hint){ "A", T(mn->state == MU_PLAYING ? S_MP4_HINT_PAUSE : S_MP4_HINT_PLAY) };
	h[nh++] = (key_hint){ "B", T(S_CONTROLS_BACK) };
	h[nh++] = (key_hint){ "L1/R1", T(S_MP4_HINT_TRACK) };
	h[nh++] = (key_hint){ KEYHINT_LEFT_RIGHT, T(S_MP4_HINT_SEEK) };
	nh = keyhints_one_row(h, nh, sf.keys.w, KEYHINTS_GAP_SPREAD, keyhints_width, "B");
	keyhints_draw(r, h, nh, sf.keys.x, sf.keys.x + sf.keys.w, sf.keys.y + sf.keys.h / 2, KEYHINTS_SPREAD, true, 255);
	corner = draw_topbar(r, theme_index(), UI_TEXT_SOFT, *wait <= 50);
	if (corner < *wait) *wait = corner;
}

mp4_exit music_lyrics(app *a)
{
	mp4_exit how = MP4_BACK, got;
	float from = 0, to = 0;
	unsigned moved = 0, due = 0;
	int sung = -2, shown_s = -1, shown_state = -1;
	bool dirty = true;

	if (shot_path) {
		/* A shot: the page as it stands, once */
		uint32_t wait = UINT32_MAX;

		lyrics_step();
		sung = g_lyr.have ? lyr_at(&g_lyr.text, (int)(mp4c_now()->at * 1000)) : -1;
		lyrics_draw(a, (float)(sung < 0 ? 0 : sung), sung, &wait);
		return MP4_BACK;
	}
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	mp4_input_reset();

	while (!want_quit && a->running) {
		const mu_now *mn;
		unsigned now;
		float pos;
		int at_ms, i;

		mp4_screen_poll();
		if (lyrics_step()) { dirty = true; sung = -2; }
		mn = mp4c_now();
		mp4_input(a);
		if (a->in.quit_requested) { a->running = false; break; }
		if (usb_questions(a)) {
			plat_input_flush();
			memset(&a->in, 0, sizeof a->in);
			mp4_input_reset();
			dirty = true;
			continue;
		}
		if (a->in.pressed[IN_POWER] || idle_due(a)) { mp4_power(a); how = MP4_CLOSE; break; }
		/* Back to the tape it came up from: B, Down, or SELECT */
		if (a->in.pressed[IN_BACK] || a->in.pressed[IN_DOWN] || mp4_select()) { uisound_play(DS_SOUND_BACK); break; }
		if (a->in.pressed[IN_ACCEPT]) { uisound_play(DS_SOUND_ACCEPT); mp4c_toggle(); }
		if (in_repeat(&a->in, IN_L1))    { moved_sound(a, IN_L1); mp4c_prev(); }
		if (in_repeat(&a->in, IN_R1))    { moved_sound(a, IN_R1); mp4c_next(); }
		if (in_repeat(&a->in, IN_LEFT))  { moved_sound(a, IN_LEFT); mp4c_seek_by(-seek_step(&a->in, IN_LEFT)); }
		if (in_repeat(&a->in, IN_RIGHT)) { moved_sound(a, IN_RIGHT); mp4c_seek_by(+seek_step(&a->in, IN_RIGHT)); }
		if (mp4_keys_chord(a)) {
			mp4_locked(a);
			if (!a->running || g_mp4_gone) { how = MP4_CLOSE; break; }
			dirty = true;
			continue;
		}
		if (a->in.pressed[IN_MENU]) {
			got = mp4_menu(a);
			if (got != MP4_BACK) { how = got; break; }
			mp4_input_reset();
			dirty = true;
			continue;
		}
		if (a->in.presses > 0) dirty = true;

		now = plat_now_ms();
		at_ms = (int)(mp4c_at_live() * 1000);
		if (g_lyr.have && g_lyr.text.timed) {
			/* The sung line glides to the middle (**move**, out) */
			i = lyr_at(&g_lyr.text, at_ms);
			if (i != sung) {
				const float k = moved && now - moved < DS_MS_MOVE ? ds_out((float)(now - moved) / DS_MS_MOVE) : 1;

				from = sung == -2 ? (float)(i < 0 ? 0 : i) : from + (to - from) * k;
				to = (float)(i < 0 ? 0 : i);
				moved = now;
				sung = i;
				dirty = true;
			}
			pos = now - moved < DS_MS_MOVE ? from + (to - from) * ds_out((float)(now - moved) / DS_MS_MOVE) : to;
			if (now - moved < DS_MS_MOVE) dirty = true;
		} else {
			/* Words with no times go by with the song's share played */
			sung = -1;
			pos = g_lyr.have && mn->len > 0 ? (float)(mp4c_at_live() / mn->len) * (float)(g_lyr.text.n - 1) : 0;
		}
		if ((int)mn->at != shown_s || (int)mn->state != shown_state) dirty = true;
		if (tick_theme(a)) dirty = true;
		if (dirty || now >= due) {
			uint32_t wait = UINT32_MAX;

			lyrics_draw(a, pos, sung, &wait);
			plat_draw_osd(a->r);
			plat_present();
			shown_s = (int)mn->at;
			shown_state = (int)mn->state;
			/* Again when the next line is due, a second at most */
			if (g_lyr.have && g_lyr.text.timed && mn->state == MU_PLAYING && sung + 1 < g_lyr.text.n) {
				const int next = g_lyr.text.lines[sung + 1].ms - at_ms;

				if (next >= 0 && (uint32_t)next < wait) wait = (uint32_t)next;
			}
			if (g_lyr.have && !g_lyr.text.timed && mn->state == MU_PLAYING && wait > 100) wait = 100;
			due = now + (wait < 1000 ? wait : 1000);
			dirty = false;
		}
		ui_frame_rest(8);
	}
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	return how;
}

/* ---- Get Lyrics: the words of the songs that have none (DESIGN.md 11.92) ---------------- */

/* A song LRCLIB had no words for is not asked about again for this long:
 * a card of thousands of songs with no lyrics anywhere would otherwise be
 * asked about whole at every run */
#define LYR_ASK_AGAIN_S (30LL * 24 * 3600)
#define LYR_ASKED_FILE  ".media/lyrics-asked.tsv"    /* under Music/, as the plays' record (src/mp4plays.h) */

/* The songs to ask about, the caller's to free: every song whose tags carry
 * no words and that was not asked about lately. One that has its .lrc file
 * is passed over by the run when its turn comes (src/lyrrun.h). */
static lyrrun_job *lyrics_jobs(const mp_plays *asked, int *count)
{
	const ms_lib *m = music();
	lyrrun_job *jobs;
	const long long now = (long long)time(NULL);
	char lrc[LIB_PATH + 8];
	int n = 0, i, k;

	*count = 0;
	if (!m || !(jobs = calloc((size_t)m->nsongs + 1, sizeof *jobs))) return NULL;
	for (i = 0; i < m->nsongs; i++) {
		const ms_song *s = &m->songs[m->order[i]];
		const char *path = g_mp4.tracks[s->track].path;
		const mi_song *g = mp4idx_song(path);
		lyrrun_job *j = &jobs[n];
		bool lately = false;

		if ((g && g->lyrics == MI_LYRICS_TAG) || !s->artist[0] || !lyr_file_for(path, lrc, (int)sizeof lrc)) continue;
		for (k = 0; k < asked->n && !lately; k++)
			lately = now - asked->plays[k].last < LYR_ASK_AGAIN_S && !strcmp(asked->plays[k].song, path);
		if (lately) continue;
		snprintf(j->song, sizeof j->song, "%s", path);
		snprintf(j->title, sizeof j->title, "%s", s->title);
		snprintf(j->artist, sizeof j->artist, "%s", s->artist);
		snprintf(j->album, sizeof j->album, "%s", g && g->album[0] ? g->album : g_mp4.albums[s->album].name);
		j->seconds = (s->ms + 500) / 1000;
		snprintf(j->lrc, sizeof j->lrc, "%s/%s", g_mp4_root, lrc);
		n++;
	}
	*count = n;
	return jobs;
}

/* The songs LRCLIB had no words for, kept between runs (LYR_ASKED_FILE):
 * open while a run goes, its screen's or Downloads' lane's */
static mp_plays g_asked;
static bool     g_asked_open;
static int      g_asked_unsaved;

static void asked_file(char *out, size_t n)
{
	snprintf(out, n, "%s/Music/" LYR_ASKED_FILE, g_mp4_root);
}

lyrrun_job *music_lyrics_jobs(int *count)
{
	char file[LIB_PATH * 2];

	if (!g_asked_open) {
		asked_file(file, sizeof file);
		mp_load(file, &g_asked);
		g_asked_open = true;
		g_asked_unsaved = 0;
	}
	return lyrics_jobs(&g_asked, count);
}

void music_lyrics_took(const lyrrun_status *st)
{
	char file[LIB_PATH * 2];

	/* A song with no words there is remembered, so the next run does not
	 * ask about it again; kept every so often and at the end */
	if (g_asked_open && st->none[0] && mp_bump(&g_asked, st->none, (long long)time(NULL)) && ++g_asked_unsaved >= 25) {
		asked_file(file, sizeof file);
		mp_save(file, &g_asked);
		g_asked_unsaved = 0;
	}
	/* The song on the Lyrics page got its words: read again there */
	if (st->landed) g_lyr.song[0] = '\0';
}

void music_lyrics_end(bool asked_any)
{
	char file[LIB_PATH * 2];

	if (!g_asked_open) return;
	if (g_asked_unsaved || asked_any) {
		snprintf(file, sizeof file, "%s/Music/.media", g_mp4_root);
		mkdir(file, 0755);
		asked_file(file, sizeof file);
		mp_save(file, &g_asked);
	}
	mp_free(&g_asked);
	g_asked_open = false;
	g_asked_unsaved = 0;
}

static bool g_lyr_panel;

bool music_lyrics_panel(void)
{
	return g_lyr_panel;
}

static void lyrics_get(app *a);

void music_lyrics_get(app *a)
{
	g_lyr_panel = true;
	lyrics_get(a);
	g_lyr_panel = false;
}

static void lyrics_get(app *a)
{
	const char *base = getenv("ZYPEROS_LRCLIB_URL");
	char head[400], fit[200], where[64], counts[160];
	lyrrun_job *jobs;
	lyrrun_status st;
	menu_row rows[3];
	bool working, done = false;
	int n, lv;
	float k;

	if (!net_online()) {
		menu_row row = { MSG_NEEDS_WIFI, NULL, false };

		timed_message(a, T(S_SYSMENU_MP4_LYRICS), &row, 1, 0, ZYPEROS_ACCENT);
		return;
	}
	/* Downloads' music lane is on behind the screens (src/musicdl.h): its
	 * run is the one. On its lyrics this panel would ask the same songs
	 * beside it; on its covers the lane would start its lyrics under this
	 * panel, and the two would step one run */
	if (g_asked_open || musicdl_running()) { uisound_play(DS_SOUND_DENY); return; }
	if (!(jobs = music_lyrics_jobs(&n))) { music_lyrics_end(false); return; }
	/* The one async slot, which another screen's request may still hold
	 * (album_art_screen gives it up first too) */
	sync_abandon();
	working = lyrrun_begin(jobs, n, "/tmp/zyperos-lrclib.json", base && base[0] ? base : LF_BASE,
	                       T(S_MUSICLIB_ART_NO_NETWORK), T(S_MP4_LYR_BUSY));
	free(jobs);
	memset(&st, 0, sizeof st);
	fprintf(stderr, "lyrics: %d song%s to ask about\n", n, n == 1 ? "" : "s");
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	lv = panel_open();

	while (!done && !want_quit && a->running) {
		if (working && lyrrun_step(plat_now_ms()) == 0) {
			working = false;
			lyrrun_status_get(&st);
			fprintf(stderr, "lyrics: %d found, %d not found, %d failed\n", st.found, st.missing, st.failed);
		}
		lyrrun_status_get(&st);
		music_lyrics_took(&st);

		ui_fit_text(ui_font(UI_F_LABEL),
		            working ? (st.now[0] ? st.now : T(S_MP4_ART_STARTING))
		            : st.problem[0] ? st.problem
		            : n == 0 ? T(S_MP4_LYR_NONE_LEFT) : T(S_MP4_ART_DONE),
		            fit, sizeof fit, ZYPEROS_SCREEN_W * 3 / 4);
		snprintf(head, sizeof head, "%s\n%s", T(S_SYSMENU_MP4_LYRICS), fit);
		snprintf(where, sizeof where, "%d / %d", st.done, st.n);
		if (st.failed) snprintf(counts, sizeof counts, T(S_MP4_ART_COUNTS_FAILED), st.found, st.missing, st.failed);
		else           snprintf(counts, sizeof counts, T(S_MP4_ART_COUNTS), st.found, st.missing);
		rows[0] = (menu_row){ T(S_MP4_LIB_SONGS), where, false };
		rows[1] = (menu_row){ T(S_MP4_LYRICS), counts, false };
		rows[2] = (menu_row){ working ? b_legend(S_KEYHINT_STOP) : b_legend(S_KEYHINT_CLOSE), NULL, false };

		plat_input_poll(&a->in);
		ui_sounds_follow();
		if (a->in.quit_requested) { a->running = false; break; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) {
			lyrrun_cancel();
			music_lyrics_end(true);
			power_off(a);
			return;
		}
		if (menu_leaving(a)) done = true;
		levels_keys(&a->in, BOOST_OPEN);
		/* Idle does not count while the words are coming (src/taskhold.h) */
		if (working) task_note(TASK_LYRICS, plat_now_ms());

		if (!panel_frame(a, lv, &k)) continue;
		tick_tint(a);
		tick_theme(a);
		draw_shelf(a);
		ui_scrim_k(a->r, 0, k);
		menu_draw(a, head, rows, 3, -1, menu_std_width(a), ZYPEROS_ACCENT);
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(8);
	}
	panel_close(a, lv, false);
	lyrrun_cancel();
	music_lyrics_end(st.done > 0);
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
}

/* MENU > Downloads' Music row: the two runs that get what MP4's songs lack */
static int music_dl_build(void *ctx, menu_row *rows, int max, const char **heading)
{
	const bool net = net_online();

	(void)ctx;
	(void)max;
	*heading = T(S_DOWNLOADS_MUSIC);
	rows[0] = (menu_row){ T(S_SYSMENU_MP4_ART), net ? NULL : MSG_NEEDS_WIFI, net };
	rows[1] = (menu_row){ T(S_SYSMENU_MP4_LYRICS), net ? NULL : MSG_NEEDS_WIFI, net };
	return 2;
}

static menu_result music_dl_key(app *a, void *ctx, in_button key, int sel)
{
	(void)ctx;
	if (key != IN_ACCEPT) return MENU_STAY;
	if (sel == 0) album_art_screen(a);
	else if (sel == 1) music_lyrics_get(a);
	return MENU_STAY;
}

void music_downloads(app *a)
{
	menu_run(a, &(menu_style){ .accent = MENU_ZYPEROS, .fixed_w = menu_std_width(a) }, music_dl_build, music_dl_key, NULL);
}

/* ---- the Library --------------------------------------------------------------------- */

typedef enum { LIB_NOW, LIB_LISTS, LIB_ARTISTS, LIB_ALBUMS, LIB_SONGS, LIB_BOOKS, LIB_VIDEOS, LIB_SEARCH, LIB_SHUFFLE,
               LIB_ROWS } lib_row;

/* Search: a song by its title, its artist or its album, typed on the
 * keyboard (src/search.h: every word typed, accents and case aside), then
 * what it found as a list of songs, best first, that plays, has details and
 * takes a favorite as every list of songs does. B on the list is the
 * keyboard again with the words still in it; B there is the Library. */
static mp4_exit lib_search(app *a)
{
	static char query[64];
	const unsigned gen = g_mp4_gen;
	album_ctx s = { .album = -1, .artist = -1 };
	char heading[200];
	mp4_exit got = MP4_BACK;

	snprintf(heading, sizeof heading, "%s / %s", T(S_SYSMENU_MP4_MUSIC), T(S_MP4_SEARCH));
	while (got == MP4_BACK && a->running && !want_quit && !g_mp4_gone) {
		kb_result kr = keyboard_prompt(a, T(S_MP4_SEARCH), query, (int)sizeof query);
		const ms_lib *m;
		sr_item *items, *hits;
		char (*words)[400], (*titles)[160];
		int *songs, found = 0, i, n;

		if (kr == KB_POWER) { power_off(a); got = MP4_CLOSE; break; }
		if (kr != KB_ACCEPT || !query[0]) break;
		/* The library read again under the keyboard: the Library builds
		 * itself again */
		if (g_mp4_gen != gen) { got = MP4_REBUILT; break; }
		/* The songs as they are now, read after the keyboard and searched
		 * before anything polls again: the keyboard's loop reads the card's
		 * index (mp4_poll), which makes the songs anew, so nothing of them
		 * is held across it. A song is found by its title, or by its
		 * artist, album and title together: "low tide first" finds First
		 * Light by Low Tide. */
		if (!(m = music()) || (n = m->nsongs) <= 0) break;
		items = malloc((size_t)n * sizeof *items);
		hits = malloc((size_t)n * sizeof *hits);
		words = malloc((size_t)n * sizeof *words);
		titles = malloc((size_t)n * sizeof *titles);
		songs = calloc((size_t)n + 1, sizeof *songs);
		if (items && hits && words && titles && songs) {
			for (i = 0; i < n; i++) {
				const ms_song *g = &m->songs[m->az[i]];

				snprintf(titles[i], sizeof titles[i], "%s", g->title);
				snprintf(words[i], sizeof words[i], "%s %s %s", g->artist, g_mp4.albums[g->album].name, g->title);
				items[i] = (sr_item){ titles[i], words[i], 0, m->az[i] };
			}
			found = sr_search(query, items, n, hits, n);
			for (i = 0; i < found && i < n; i++) songs[i] = hits[i].game;
		}
		free(titles);
		free(words);
		free(hits);
		free(items);
		if (!songs) break;
		if (!found) {
			char msg[192];

			free(songs);
			uisound_play(DS_SOUND_DENY);
			snprintf(msg, sizeof msg, T(S_MP4_SEARCH_NONE), query);
			result_message(a, T(S_MP4_SEARCH), msg);
			continue;
		}
		s.songs = songs;
		snprintf(s.name, sizeof s.name, "%s", query);
		snprintf(s.by, sizeof s.by, "%s", T(S_MP4_SEARCH_KIND));
		album_set(&s, found < n ? found : n);
		got = songs_page(a, &s, heading, 0);
		s.songs = NULL;
		free(songs);
	}
	return got;
}

typedef struct {
	lib_row row[LIB_ROWS];
	int     n;
	char    end[24], fact[200];
} lib_ctx;

static int lib_count(mpage *p)
{
	lib_ctx *c = p->ctx;
	const ms_lib *m = music();
	lib_row at = c->n > 0 && p->cursor < c->n ? c->row[p->cursor] : LIB_LISTS;
	int i;

	c->n = 0;
	if (loaded()) c->row[c->n++] = LIB_NOW;
	if (m && m->nsongs > 0) {
		c->row[c->n++] = LIB_LISTS;
		c->row[c->n++] = LIB_ARTISTS;
		c->row[c->n++] = LIB_ALBUMS;
		c->row[c->n++] = LIB_SONGS;
	}
	if (ml_count_kind(&g_mp4, ML_BOOKS) > 0) c->row[c->n++] = LIB_BOOKS;
	if (ml_count_kind(&g_mp4, ML_VIDEOS) > 0) c->row[c->n++] = LIB_VIDEOS;
	if (m && m->nsongs > 0) c->row[c->n++] = LIB_SEARCH;
	if (m && m->nsongs > 0) c->row[c->n++] = LIB_SHUFFLE;
	/* The row the cursor was on stays under it when Now Playing's comes
	 * or goes above it */
	for (i = 0; i < c->n; i++)
		if (c->row[i] == at) p->cursor = i;
	return c->n;
}

static const char *lib_name_of(void *ctx, int i)
{
	static const str_id NAME[LIB_ROWS] = {
		S_MP4_LIB_NOW, S_MP4_LIB_PLAYLISTS, S_MP4_LIB_ARTISTS, S_SYSMENU_MP4_ALBUMS, S_MP4_LIB_SONGS, S_SYSMENU_MP4_AUDIOBOOKS,
		S_SYSMENU_MP4_VIDEOS, S_MP4_SEARCH, S_SYSMENU_MP4_SHUFFLE,
	};

	return T(NAME[((lib_ctx *)ctx)->row[i]]);
}

static const char *lib_end_of(void *ctx, int i)
{
	lib_ctx *c = ctx;
	const ms_lib *m = music();
	int n = -1;

	switch (c->row[i]) {
	case LIB_ARTISTS: n = m ? m->nartists : 0; break;
	case LIB_ALBUMS:  n = ml_count_kind(&g_mp4, ML_MUSIC); break;
	case LIB_SONGS:   n = m ? m->nsongs : 0; break;
	case LIB_BOOKS:   n = ml_count_kind(&g_mp4, ML_BOOKS); break;
	case LIB_VIDEOS:  n = ml_count_kind(&g_mp4, ML_VIDEOS); break;
	default: break;
	}
	c->end[0] = '\0';
	if (n >= 0) snprintf(c->end, sizeof c->end, "%d", n);
	return c->end;
}

static void lib_lead(void *ctx, SDL_Renderer *r, int i, SDL_Rect box, bool focus, SDL_Color ink)
{
	static const ui_glyph MARK[LIB_ROWS] = {
		UI_GLYPH_PLAY, UI_GLYPH_LIST, UI_GLYPH_PERSON, UI_GLYPH_DISC, UI_GLYPH_NOTE, UI_GLYPH_BOOK, UI_GLYPH_FILM,
		UI_GLYPH_SEARCH, UI_GLYPH_SHUFFLE,
	};

	(void)focus;
	ui_glyph_draw(r, MARK[((lib_ctx *)ctx)->row[i]], box.x + DS_HINT_GLYPH / 2, box.y + box.h / 2,
	              DS_HINT_GLYPH, ink);
}

static void lib_layout(mpage *p, const shelf_frame *sf, const gl_boxes *b)
{
	(void)sf;
	/* The List view's column: its plate ends where the List's does */
	p->col = (SDL_Rect){ b->list.x, b->list.y, b->list.w - DS_ROWS_PLATE_OUT, 0 };
	p->rows = b->rows;
}

/* Up to four albums of `kind` for a row's picture, spread over the shelf so
 * they are not one artist's; how many */
static int lib_pick(ml_kind kind, int out[4])
{
	int have = ml_count_kind(&g_mp4, kind), n = 0, i, seen = 0;

	for (i = 0; i < g_mp4.nalbums && n < 4 && have > 0; i++) {
		if (g_mp4.albums[i].kind != kind) continue;
		if (have <= 4 || seen % ((have + 3) / 4) == 0) out[n++] = i;
		seen++;
	}
	return n;
}

/* What the focused row holds, in the List view's media box: the cover that
 * plays, or four of the row's covers; over its foot the row's fact and A's
 * word, on the ground so they read over any cover */
static void lib_side(app *a, mpage *p, const shelf_frame *sf, const gl_boxes *b, uint32_t *wait)
{
	lib_ctx *c = p->ctx;
	SDL_Renderer *r = a->r;
	const ms_lib *m = music();
	TTF_Font *chrome = page_font(PAGE_CHROME);
	SDL_Rect box = b->media, band;
	lib_row row = p->n > 0 ? c->row[p->cursor] : LIB_ROWS;
	const char *word = T(S_GAMES_OPEN);
	char fit[LB_LINE], len[48];
	int al[4], n = 0, i, aw;

	(void)sf; (void)wait;
	if (row == LIB_ROWS) return;
	c->fact[0] = '\0';
	ui_lift(r, &box, ZYPEROS_ACCENT, UI_LIFT_FOCUS_SMALL);
	if (row == LIB_NOW) {
		const mu_now *mn = mp4c_now();
		int now_al = ml_album_of(&g_mp4, mp4c_track(mn->index));

		if (now_al >= 0) cover_in(a, now_al, COVER_PX, box);
		if (mn->artist[0]) snprintf(c->fact, sizeof c->fact, "%s \xc2\xb7 %s", mn->title, mn->artist);
		else snprintf(c->fact, sizeof c->fact, "%s", mn->title);
	} else {
		n = lib_pick(row == LIB_BOOKS ? ML_BOOKS : row == LIB_VIDEOS ? ML_VIDEOS : ML_MUSIC, al);
		if (n == 1) cover_in(a, al[0], COVER_PX, box);
		for (i = 0; i < 4 && n > 1; i++)
			cover_in(a, al[i % n], QUAD_PX,
			         (SDL_Rect){ box.x + (i % 2) * (box.w / 2), box.y + (i / 2) * (box.h / 2), box.w / 2, box.h / 2 });
		if (row == LIB_ARTISTS && m) snprintf(c->fact, sizeof c->fact, TN(S_MP4_N_ARTISTS, m->nartists), m->nartists);
		if (row == LIB_ALBUMS) {
			n = ml_count_kind(&g_mp4, ML_MUSIC);
			snprintf(c->fact, sizeof c->fact, TN(S_MP4_N_ALBUMS, n), n);
		}
		if ((row == LIB_SONGS || row == LIB_SHUFFLE) && m) {
			/* How long they all play, where the index knows: the row has
			 * their count at its end already, and both do not fit beside
			 * A's word in every language */
			length_words(m->total_ms, len, sizeof len);
			if (len[0]) snprintf(c->fact, sizeof c->fact, "%s", len);
			else snprintf(c->fact, sizeof c->fact, TN(S_MP4_N_SONGS, m->nsongs), m->nsongs);
		}
		if (row == LIB_SHUFFLE) word = T(S_MP4_HINT_PLAY);
	}
	/* A's word and the fact over the picture's foot */
	band = (SDL_Rect){ box.x, box.y + box.h - DS_LINE_LABEL, box.w, DS_LINE_LABEL };
	SDL_SetRenderDrawColor(r, UI_BG_R, UI_BG_G, UI_BG_B, 232);
	SDL_RenderFillRect(r, &band);
	aw = page_hint_width("A", word, true);
	page_hint_fade(r, "A", word, band.x + DS_SECTION, band.y + band.h / 2, true, false, 255);
	if (c->fact[0]) {
		ui_fit_text(chrome, c->fact, fit, sizeof fit, band.w - aw - 3 * DS_SECTION);
		ui_text(r, chrome, fit, band.x + band.w - DS_SECTION, ui_cap_y(chrome, band.y + band.h / 2), 1, UI_TEXT_SOFT);
	}
}

static int lib_hints(mpage *p, key_hint *h)
{
	(void)p;
	h[0] = (key_hint){ "B", T(S_CONTROLS_BACK) };
	h[1] = (key_hint){ "MENU", T(S_HOME_SETTINGS) };
	return 2;
}

static bool lib_accept(app *a, mpage *p, mp4_exit *how)
{
	lib_ctx *c = p->ctx;
	mp4_exit got = MP4_BACK;

	switch (c->row[p->cursor]) {
	case LIB_NOW:     got = mp4_now_screen(a); break;
	case LIB_LISTS:   got = playlists_page(a); break;
	case LIB_ARTISTS: got = artists_page(a); break;
	case LIB_ALBUMS:  got = mp4_shelf_kind(a, ML_MUSIC); break;
	case LIB_SONGS:   got = all_songs_page(a); break;
	case LIB_BOOKS:   got = mp4_shelf_kind(a, ML_BOOKS); break;
	case LIB_VIDEOS:  got = mp4_shelf_kind(a, ML_VIDEOS); break;
	case LIB_SEARCH:  got = lib_search(a); break;
	case LIB_SHUFFLE: if (mp4_shuffle_all()) got = mp4_now_screen(a); break;
	default: break;
	}
	/* A page under this one that was read again is only left: the Library
	 * builds its rows again each pass */
	if (got == MP4_CLOSE) { *how = MP4_CLOSE; return true; }
	return false;
}

mp4_exit music_library(app *a, bool now)
{
	lib_ctx c = { .n = 0 };
	mpage p = {
		.ctx = &c, .count = lib_count, .name_of = lib_name_of, .end_of = lib_end_of, .lead = lib_lead,
		.layout = lib_layout, .side = lib_side, .hints = lib_hints, .accept = lib_accept,
		.row_h = GL_ROW_H, .lead_w = DS_HINT_GLYPH + DS_SECTION,
	};
	mp4_exit how;

	g_lead_app = a;
	mp4idx_open();
	snprintf(p.heading, sizeof p.heading, "MP4 / %s", T(S_MP4_LIB_TITLE));
	/* Opened on something playing: straight to it, and SELECT there closes
	 * MP4 as it opened it (one button in, the same button out) */
	g_mp4_paged = false;
	if (now && loaded()) {
		how = mp4_now_screen(a);
		if (how == MP4_CLOSE) return MP4_CLOSE;
	}
	/* A library read again under the Library is only listed again */
	g_mp4_paged = g_shot_row < 0;
	do { how = page_run(a, &p); } while (how == MP4_REBUILT && a->running && !want_quit);
	g_mp4_paged = false;
	return how;
}

/* ---- shots (--music PAGE [N [ROW]], tools/i18n-shots.py) ----------------------------- */

/* --nowplaying ALBUM [TRACK [SECONDS]] with --music: that album's song as
 * the one that plays, with no daemon */
static void shot_playing(muq_mode mode)
{
	const ml_album *al;
	const char **paths;
	mu_now mn = { 0 };
	int i, ar, t;

	if (shot_np < 0 || shot_np >= g_mp4.nalbums) return;
	al = &g_mp4.albums[shot_np];
	if (al->n <= 0 || !(paths = calloc((size_t)al->n, sizeof *paths))) return;
	t = shot_np_track < al->n ? shot_np_track : al->n - 1;
	for (i = 0; i < al->n; i++) paths[i] = g_mp4.tracks[al->first + i].path;
	ar = mp4_artist_of(shot_np);
	mn.state = shot_np_paused ? MU_PAUSED : MU_PLAYING;
	snprintf(mn.title, sizeof mn.title, "%s", g_mp4.tracks[al->first + t].name);
	snprintf(mn.artist, sizeof mn.artist, "%s", g_mp4.artists[ar].name);
	snprintf(mn.album, sizeof mn.album, "%s", al->name);
	mn.at = shot_np_at;
	mn.len = 236.0;
	mp4c_shot_now(paths, al->n, t, mode, &mn);
	free(paths);
}

/* A song's details over the first album's page: `kind` 0 a page's (the song
 * under the cursor), 1 Now Playing's (the song that plays, its Mode
 * `turn` % 4 and its Sleep Timer `turn` / 4), 2 a playlist page's */
static void more_shot(app *a, int kind, int turn)
{
	const ms_lib *m = music();
	more_ctx c = { .picked = -1, .in_list = kind == 2 ? "Road Trip" : NULL, .queue_at = kind == 3 ? 1 : -1 };
	menu_row rows[MORE_IDS];
	const char *heading = "";
	const char *path = kind == 1 ? mp4c_track(mp4c_now()->index) : m && m->nsongs ? g_mp4.tracks[m->songs[m->order[0]].track].path : NULL;
	int n;

	if (kind == 1) slp_set(&g_sleep, (slp_kind)(turn / MUQ_MODES % SLP_KINDS), plat_now_ms());
	if (!m || !more_fill(&c, m, path, kind == 1)) return;
	n = more_build(&c, rows, MORE_IDS, &heading);
	g_shot_row = 0;
	music_album_page(a, 0);
	ui_scrim(a->r, 0);
	/* On a playlist's page `turn` is the cursor's row, so the rows under
	 * the fold (Move Down) come into the list */
	menu_draw(a, heading, rows, n, kind == 1 ? n - 1 : kind == 2 && turn < n ? turn : 0, menu_std_width(a),
	          ZYPEROS_ACCENT);
}

void music_shot(app *a, const char *page, int arg, int row)
{
	static const str_id SAID[] = {
		S_MP4_SAID_NEXT, S_MP4_SAID_ADDED, S_MP4_SAID_REMOVED, S_MP4_SAID_FAV, S_MP4_SAID_UNFAV,
		S_MP4_SAID_LISTED, S_MP4_SAID_ALREADY, S_MP4_SAID_UNLISTED,
	};
	const ms_lib *m = music();

	g_shot_row = row;
	shot_playing(!strcmp(page, "more") && arg == 1 ? (muq_mode)(row % MUQ_MODES) : MUQ_IN_ORDER);
	if (!strcmp(page, "library")) music_library(a, false);
	else if (!strcmp(page, "artists")) artists_page(a);
	else if (!strcmp(page, "songs")) all_songs_page(a);
	else if (!strcmp(page, "playlists")) playlists_page(a);
	else if (!strcmp(page, "lyrics")) music_lyrics(a);
	else if (!strcmp(page, "upnext")) music_up_next(a);
	else if (!strcmp(page, "artist") && m && arg < m->nartists) artist_page(a, arg);
	else if (!strcmp(page, "album")) music_album_page(a, arg);
	else if (!strcmp(page, "more")) more_shot(a, arg, row);
	else if (!strcmp(page, "playlist-more")) {
		/* X on one of the card's own playlists: its Rename and Delete,
		 * over the playlists */
		pl_more x = { .name = "Road Trip" };
		menu_row rows[2];
		const char *heading = "";
		int n = pl_more_build(&x, rows, 2, &heading);

		g_shot_row = KL_KEPT;
		playlists_page(a);
		ui_scrim(a->r, 0);
		menu_draw(a, heading, rows, n, 0, menu_std_width(a), ZYPEROS_ACCENT);
	}
	else if (!strcmp(page, "playlist") && m) {
		/* A list ZyperOS keeps (0 the favorites ... 3 the most played), or
		 * from 4 the card's own, by name */
		static lists_ctx c;
		mpage p = { .ctx = &c, .cursor = arg };
		mp4_exit how;

		lists_count(&p);
		g_shot_row = 0;
		if (arg < KL_KEPT + c.n) lists_accept(a, &p, &how);
	} else if (!strcmp(page, "said") && arg >= 0 && arg < (int)(sizeof SAID / sizeof SAID[0])) {
		/* What a key said, in its pill over an album's page */
		char text[PL_NAME + 64];

		snprintf(text, sizeof text, T(SAID[arg]), "Road Trip");
		/* ...risen, and held (src/ds/pop.h takes the clock it is given) */
		ds_pop_say(arg >= 3 && arg <= 4 ? UI_GLYPH_HEART : UI_GLYPH_LIST, text, plat_now_ms() - DS_MS_FADE_OUT);
		g_shot_row = 0;
		music_album_page(a, 0);
	} else if (!strcmp(page, "search") && m && m->nsongs > 0) {
		/* What Search found for words typed: the first album's songs */
		album_ctx s = { .album = -1, .artist = -1 };
		char heading[200];
		int i, n = m->albums[0].n;

		if ((s.songs = calloc((size_t)n + 1, sizeof *s.songs))) {
			for (i = 0; i < n; i++) s.songs[i] = m->order[m->albums[0].first + i];
			snprintf(s.name, sizeof s.name, "%s", "light");
			snprintf(s.by, sizeof s.by, "%s", T(S_MP4_SEARCH_KIND));
			album_set(&s, n);
			snprintf(heading, sizeof heading, "%s / %s", T(S_SYSMENU_MP4_MUSIC), T(S_MP4_SEARCH));
			g_shot_row = 0;
			songs_page(a, &s, heading, 0);
			free(s.songs);
		}
	}
	g_shot_row = -1;
}
