/* SPDX-License-Identifier: GPL-3.0-only */
#include "saver_screen.h"

#include "album_show.h"
#include "app.h"
#include "card2_shelf.h"
#include "card2io.h"
#include "cartlabel.h"
#include "clock.h"
#include "clock_saver.h"
#include "ctl_channel.h"
#include "ds/focus.h"
#include "esmedia.h"
#include "mp4video.h"
#include "mp4c.h"
#include "home.h"
#include "panel.h"
#include "pixelbox.h"
#include "randgame.h"
#include "saver.h"
#include "shelf_draw.h"
#include "shelfbuild.h"
#include "snaps.h"
#include "snapview.h"
#include "taskhold.h"
#include "ui.h"
#include "uisound.h"
#include "zyper.h"
#include "zyperdraw.h"

#include <SDL.h>
#include <SDL_image.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>

/* ---------- the screensaver (src/saver.h; DESIGN.md 11.37) ---------------- *
 *
 * A MODE OF THE SHELF'S LOOP, not a screen of its own: the loop goes on
 * doing everything it does (the power button and Auto Off, the dark screen on
 * the cable, a computer plugged in, px2-open's commands), and where it would
 * draw the shelf it draws this. So the screensaver never has to remember to
 * be a good citizen, and cannot outlive what ends the shelf: idle_due is
 * asked before saver_pass on every pass.
 *
 * What it plays is the video snaps the scraper keeps (src/snaps.c), one at a
 * time through the same daemon thread the shelf's focused cover uses
 * (snap_ask), muted always; with no snap on the card, the covers, one drawn
 * frame each; with neither, nothing, and it does not try again until a button
 * is pressed. */

static struct {
	bool         on;
	bool         video;              /* the pool is of snaps; else of covers */
	bool         album, waits;       /* Album's slideshow in place of them; the card being read for it */
	bool         clock;              /* the clock in place of them */
	unsigned     started, last_draw;
	saver_beat   beat;               /* its passes' ends: another had the screen */
	saver_start  st;                 /* when it starts: lives while it is off too */
	saver_show   show;
	saver_recent recent;
	int         *shelf, *game;       /* the pool: a game on a shelf with a snap */
	int          n, cap;
	int          at;                 /* the pool entry on screen */
	char         title[LIB_NAME], sysname[CFG_STR];
	unsigned     accent;
	SDL_Texture *cover;
	int          cw, ch;
	char         tag[CFG_STR], art_tag[CFG_STR];   /* its system's, and the one `art` is of */
	SDL_Texture *art;
	int          art_w, art_h;
	pixelbox     game_box, keys_box, time_box;
	SDL_Texture *head;               /* Zyper, who looks over the game's box */
} g_sv;

static void saver_art_free(void)
{
	if (g_sv.art) SDL_DestroyTexture(g_sv.art);
	g_sv.art = NULL;
	g_sv.art_tag[0] = 0;
	pixelbox_free(&g_sv.game_box);
	pixelbox_free(&g_sv.keys_box);
	pixelbox_free(&g_sv.time_box);
	if (g_sv.head) SDL_DestroyTexture(g_sv.head);
	g_sv.head = NULL;
}

/* Zyper looks over the game's box (DESIGN.md 11.37): he stands behind it, on its own cells, his head up,
 * and only the SAVER_HEAD_ROWS of his head that are over its top show: his ears, his eyes and his nose.
 * `up` is how far he is up, 0 to 1: a new clip and he is down behind the box until it has faded in.
 * (x, top) is where his picture's corner is when he is up. */
#define SAVER_HEAD_ROWS 11
#define SAVER_HEAD_COLS 27   /* his picture's cells before his head begins: his tail's tip stays behind the box */
#define SAVER_HEAD_FIRST 14   /* ...and the rows of it over his head's top, his head up */

static void saver_head(SDL_Renderer *r, float x, float box_top, float u, float up, Uint8 al, unsigned now)
{
	uint8_t cells[ZY_BODY_ROWS][ZY_BODY_COLS];
	uint32_t px[ZY_BODY_ROWS * ZY_BODY_COLS];
	const zy_body_pose pose = { .squash = 1, .pitch = .8f, .shut = now % 4300u < 130 };
	const float down = (1 - up * up * (3 - 2 * up)) * (float)(SAVER_HEAD_ROWS + 1) * u;
	const SDL_Rect over = { (int)(x + (float)SAVER_HEAD_COLS * u), 0, ZYPEROS_SCREEN_W, (int)box_top };

	if (!g_sv.head) {
		g_sv.head = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, ZY_BODY_COLS, ZY_BODY_ROWS);
		if (!g_sv.head) return;
		SDL_SetTextureScaleMode(g_sv.head, SDL_ScaleModeNearest);
		SDL_SetTextureBlendMode(g_sv.head, SDL_BLENDMODE_BLEND);
	}
	zy_body(&pose, now, cells);
	zy_outline(&cells[0][0], ZY_BODY_COLS, ZY_BODY_ROWS, ZY_BODY_COLS);
	for (int i = 0; i < ZY_BODY_ROWS * ZY_BODY_COLS; i++) {
		const uint8_t c = cells[i / ZY_BODY_COLS][i % ZY_BODY_COLS];

		px[i] = c ? 0xFF000000u | zy_rgb[c] : 0;
	}
	SDL_UpdateTexture(g_sv.head, NULL, px, ZY_BODY_COLS * (int)sizeof *px);
	SDL_SetTextureAlphaMod(g_sv.head, al);
	SDL_RenderSetClipRect(r, &over);
	SDL_RenderCopyF(r, g_sv.head, NULL, &(SDL_FRect){ x, box_top - (float)(SAVER_HEAD_FIRST + SAVER_HEAD_ROWS) * u + down, (float)ZY_BODY_COLS * u, (float)ZY_BODY_ROWS * u });
	SDL_RenderSetClipRect(r, NULL);
}

static void saver_pool_free(void)
{
	free(g_sv.shelf);
	free(g_sv.game);
	g_sv.shelf = g_sv.game = NULL;
	g_sv.n = g_sv.cap = 0;
}

static bool saver_pool_add(int shelf, int game)
{
	if (g_sv.n == g_sv.cap) {
		int cap = g_sv.cap ? g_sv.cap * 2 : 256;
		int *s = realloc(g_sv.shelf, (size_t)cap * sizeof *s);
		int *g;

		if (!s) return false;
		g_sv.shelf = s;
		if (!(g = realloc(g_sv.game, (size_t)cap * sizeof *g))) return false;
		g_sv.game = g;
		g_sv.cap = cap;
	}
	g_sv.shelf[g_sv.n] = shelf;
	g_sv.game[g_sv.n++] = game;
	return true;
}

/* A console's covers by stem, sorted, as snap_names_for lists its snaps: one
 * listing of its .media. NULL, and 0, when there are none. The caller frees. */
static char **saver_cover_stems(const char *roms, const char *folder, int *count)
{
	char dir[CFG_STR * 4], **v = NULL;
	struct dirent *e;
	int n = 0, cap = 0;
	DIR *d;

	*count = 0;
	snprintf(dir, sizeof dir, "%s/%s/.media", roms, folder);
	/* the second card's through src/card2io.h */
	if (!(d = card2io_opendir(dir))) return NULL;
	while ((e = readdir(d))) {
		size_t len = strlen(e->d_name);
		char *stem;

		if (e->d_name[0] == '.' || len < 5 || strcasecmp(e->d_name + len - 4, ".png")) continue;
		if (n == cap) {
			char **w = realloc(v, (size_t)(cap = cap ? cap * 2 : 64) * sizeof *w);

			if (!w) break;
			v = w;
		}
		if (!(stem = strndup(e->d_name, len - 4))) break;
		v[n++] = stem;
	}
	closedir(d);
	if (n) qsort(v, (size_t)n, sizeof *v, snap_name_cmp);
	*count = n;
	return v;
}

/* The games it may show: those Random Game picks from every system (not MP4's
 * albums, not Favorites' copies, not a Ports shelf with only PortMaster's
 * offer) that have a snap on the card and on for their console with `video`,
 * else a cover, as the shelf finds them (src/esmedia.h's game_media_listed:
 * the game's own in .media, else EmulationStation's, gamelist.xml's
 * ./images/... too). One listing of each console's .media and its index,
 * here and once, as the screensaver begins: no file is looked at per game.
 * Until 2026-11-23 it read .media alone, and a system whose gamelist.xml
 * named its pictures never came on (moroboshi69 on the Discord). */
static void saver_pool_build(app *a, bool video)
{
	int i, j;

	saver_pool_free();
	for (i = 0; i < a->sys.count; i++) {
		const system_cfg *s = &a->sys.systems[i];
		/* Every game of the system, in every folder (sys_games): the index
		 * is pick_launch's, which opens the game's folder */
		const game_list *gl = sys_games(&a->view[i]);

		if (is_mp4(s) || a->view[i].owner || pm_only_offer(a, i) || !s->folder[0]) continue;
		/* Each card's games of the system from that card's folder: the
		 * system card's, then a second card's (src/card2_shelf.h), whose
		 * games are not shown while it is out */
		for (int card = 0; card < 2; card++) {
			const game_entry *first = NULL;
			const char *roms, *folder;
			char **stems = NULL;
			int n = 0;

			for (j = 0; j < gl->count && !first; j++)
				if (!gl->items[j].folder && gl->items[j].card == card && !card2_shelf_grey(&gl->items[j]))
					first = &gl->items[j];
			if (!first) continue;
			roms = game_roms_root(s, first);
			folder = game_folder(s, first);
			/* EmulationStation's index of the folder, as the shelf's cover
			 * worker builds it (nothing to read where there is none) */
			es_build(roms, folder);
			if (video) {
				const snap_names *sn = snap_names_for(roms, folder, s->folder);

				if (!sn->on) continue;
				stems = sn->stems;
				n = sn->n;
			} else {
				stems = saver_cover_stems(roms, folder, &n);
			}
			for (j = 0; j < gl->count; j++) {
				const game_entry *g = &gl->items[j];

				if (g->folder || g->card != card || card2_shelf_grey(g)) continue;
				if (game_media_listed(roms, folder, g->file, g->name, video ? ES_VIDEO : ES_COVER,
				                      stems, n) &&
				    !saver_pool_add(i, j))
					break;
			}
			/* snap_names_for's lists are its own, kept; the covers' are ours */
			if (!video) {
				while (n > 0) free(stems[--n]);
				free(stems);
			}
		}
	}
}

/* A cover as a texture, through the surface texload makes one from: ARGB8888,
 * the one format every GPU path of the launcher takes (a texture straight
 * from IMG_LoadTexture of an RGB file drew nothing on the Pixel 2's GL). */
static SDL_Texture *saver_cover_load(SDL_Renderer *r, const char *path, int *w, int *h)
{
	SDL_Surface *conv = cart_label_load(path);   /* a PICO-8 cart as its label */
	SDL_Texture *t;

	if (!conv) return NULL;
	t = SDL_CreateTextureFromSurface(r, conv);
	cart_label_sharp(t, conv);
	*w = conv->w;
	*h = conv->h;
	SDL_FreeSurface(conv);
	if (t) SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
	return t;
}

/* The next one: picked, checked to be on the card, and asked for. False when
 * none could be found. */
static bool saver_next(app *a, unsigned now)
{
	int tries = 6, k;

	if (g_sv.cover) { SDL_DestroyTexture(g_sv.cover); g_sv.cover = NULL; }
	for (k = 0; k < tries; k++) {
		int i = saver_pick(g_sv.n, rg_random(), &g_sv.recent);
		const system_cfg *s;
		const game_entry *g;
		char path[LIB_PATH * 2];

		if (i < 0) return false;
		saver_recent_add(&g_sv.recent, i);
		if (g_sv.shelf[i] >= a->sys.count || g_sv.game[i] >= sys_games(&a->view[g_sv.shelf[i]])->count)
			continue;
		s = &a->sys.systems[g_sv.shelf[i]];
		g = &sys_games(&a->view[g_sv.shelf[i]])->items[g_sv.game[i]];
		/* The file as the shelf takes it: its own, else EmulationStation's */
		if (card2_shelf_grey(g) ||
		    !game_media(game_roms_root(s, g), game_folder(s, g), g->file, g->name,
		                g_sv.video ? ES_VIDEO : ES_COVER, true, path, sizeof path))
			continue;
		if (!g_sv.video && !(g_sv.cover = saver_cover_load(a->r, path, &g_sv.cw, &g_sv.ch))) continue;
		g_sv.at = i;
		snprintf(g_sv.title, sizeof g_sv.title, "%s", g->title[0] ? g->title : g->name);
		snprintf(g_sv.sysname, sizeof g_sv.sysname, "%s", s->name);
		g_sv.accent = s->accent;
		snprintf(g_sv.tag, sizeof g_sv.tag, "%s", s->tag);
		saver_show_begin(&g_sv.show, now, !g_sv.video);
		if (g_sv.video) {
			/* Muted, whatever the setting says for the shelf: a screensaver
			 * is never a sound that nobody asked for */
			g_snap_force_vol = 0;
			snap_ask(path, false);
			g_snap_force_vol = -1;
		}
		fprintf(stderr, "saver: %s/%s (%s)\n", s->folder, g->file, g_sv.video ? "video" : "cover");
		return true;
	}
	return false;
}

void saver_stop(app *a, const char *why)
{
	(void)a;
	if (!g_sv.on) return;
	g_sv.on = false;
	saver_beat_clear(&g_sv.beat);
	/* The daemon stops that same frame, and the picture is let go */
	snap_off();
	if (g_sv.album) album_saver_end();
	if (g_sv.clock) clock_saver_end();
	g_sv.album = g_sv.clock = false;
	if (g_sv.cover) { SDL_DestroyTexture(g_sv.cover); g_sv.cover = NULL; }
	saver_art_free();
	saver_pool_free();
	fprintf(stderr, "saver: ended, %s (%u s)\n", why, (plat_now_ms() - g_sv.started) / 1000);
	redraw_now();
}

static bool saver_begin(app *a, unsigned now)
{
	/* The shelf's own snap gives way, and the first listing is of snaps */
	snap_off();
	g_sv.video = true;
	saver_pool_build(a, true);
	if (g_sv.n == 0) {
		g_sv.video = false;
		saver_pool_build(a, false);
	}
	saver_recent_clear(&g_sv.recent);
	g_sv.started = g_sv.last_draw = now;
	if (g_sv.n == 0 || !saver_next(a, now)) {
		fprintf(stderr, "saver: nothing to show (no snaps, no covers); waits for a button\n");
		saver_pool_free();
		saver_spend(&g_sv.st);
		return false;
	}
	fprintf(stderr, "saver: starts, %d %s\n", g_sv.n, g_sv.video ? "games with a video" : "games (no snaps on the card: covers)");
	g_sv.on = true;
	return true;
}

/* The console's picture for the game's box, whole pixels of the panel for each
 * of its own, as near `ART_MOST` high as they come; false for a system with
 * none */
#define ART_MOST 168

static bool saver_art(SDL_Renderer *r, SDL_FPoint *size)
{
	const float k = ds_focus_k();
	int m;

	if (strcmp(g_sv.art_tag, g_sv.tag)) {
		const char *key = home_art_key(g_sv.tag);
		char path[LIB_PATH * 2];

		if (g_sv.art) SDL_DestroyTexture(g_sv.art);
		g_sv.art = NULL;
		snprintf(g_sv.art_tag, sizeof g_sv.art_tag, "%s", g_sv.tag);
		if (key && key[0]) {
			snprintf(path, sizeof path, "%s/system-icons/%s-still.png", P_ROOT, key);
			g_sv.art = load_image(r, path, &g_sv.art_w, &g_sv.art_h, NULL);
		}
		if (g_sv.art) SDL_SetTextureScaleMode(g_sv.art, SDL_ScaleModeNearest);
	}
	if (!g_sv.art || g_sv.art_h < 1) return false;
	m = (int)lroundf(ART_MOST * k / (float)g_sv.art_h);
	if (m < 1) m = 1;
	*size = (SDL_FPoint){ (float)(g_sv.art_w * m) / k, (float)(g_sv.art_h * m) / k };
	return true;
}

/* One frame, `alpha` of the clip faded up. The picture on the ink both
 * themes keep for content (MP4's full view does too), and the game's name and
 * system and the two keys in boxes of pixel art (src/pixelbox.h), the clock's
 * own cells, so they read on any picture. The game's console stands in its
 * box, on its system's color. */
static void saver_draw(app *a, float alpha)
{
	SDL_Renderer *r = a->r;
	const ds_rgb ink = DS_THEME[DS_DARK].ink;
	const float u = pixelbox_cell();
	/* In cells: from the screen's edge, and round a box's words */
	const int edge = pixelbox_cells(48), pad = pixelbox_cells(26), padv = pixelbox_cells(18);
	const int gap = 12;
	TTF_Font *fl = ui_font(UI_F_LABEL), *fm = ui_font(UI_F_META), *fc = page_font(PAGE_CHROME);
	SDL_Texture *t = NULL;
	SDL_Rect src = { 0, 0, 0, 0 };
	int w = 0, h = 0;
	Uint8 al = (Uint8)(255 * (alpha < 0 ? 0 : alpha > 1 ? 1 : alpha) + 0.5f);
	/* The two boxes' places first: a cover goes where they are not
	 * (saver_art_place) */
	const char *back = T(S_SAVER_BACK), *play = T(S_GAMES_PLAY);
	const int line_m = ui_font_line(UI_F_META), line_l = ui_font_line(UI_F_LABEL);
	const int hint_w = page_hint_width("START", play, false), back_w = ui_text_width(fc, back);
	const int kw = pixelbox_cells((float)(hint_w > back_w ? hint_w : back_w)) + 2 * pad;
	const int keys_h = 2 * padv + pixelbox_cells(DS_HINT_GLYPH + DS_LINE_META), kh = keys_h < pixelbox_time_h() ? pixelbox_time_h() : keys_h;
	SDL_FPoint art = { 0, 0 };
	const bool has_art = saver_art(r, &art);
	const int tile = has_art ? pixelbox_cells(art.x) + 2 : 0;
	const int maxw = ZYPEROS_SCREEN_W - (int)((float)(2 * edge + 2 * pad + tile) * u);
	/* A long name goes on two lines of the game's own title */
	TTF_Font *ft = ui_face_at(34, true);
	const bool two = ui_text_width(fl, g_sv.title) > maxw;
	char name[2][LB_LINE];
	const int names = two ? ui_balance_lines(ft, g_sv.title, maxw, 2, name) : 1;
	const int gh = 2 * padv + pixelbox_cells((float)(line_m + gap + (two ? names * DS_LINE_META : line_l)));
	const float gx = (float)edge * u, gy = floorf((float)ZYPEROS_SCREEN_H / u - (float)(edge + gh)) * u;
	const float kx = floorf((float)ZYPEROS_SCREEN_W / u - (float)(edge + kw)) * u, ky = (float)edge * u;
	int tw, sw, gw;
	char fit_s[CFG_STR];
	SDL_FRect stand;
	struct tm tm;
	/* The time, at the top's left, as tall as the keys across from it */
	const bool told = clock_saver_time(&tm);
	const int tc = told ? pixelbox_time_w(&tm, g_clock24, pad) : 0;
	SDL_Rect game_q, keys_q;
	float head_x;
	bool head;

	ui_fit_text(fm, g_sv.sysname, fit_s, sizeof fit_s, maxw);
	tw = two ? 0 : ui_text_width(fl, g_sv.title);
	for (int i = 0; two && i < names; i++)
		if (ui_text_width(ft, name[i]) > tw) tw = ui_text_width(ft, name[i]);
	sw = ui_text_width(fm, fit_s);
	gw = pixelbox_cells((float)(tw > sw ? tw : sw)) + 2 * pad + tile;
	/* It stands on the box's foot, its head over the top of it where it is
	 * the taller */
	stand = (SDL_FRect){ gx + 2 * u, gy + (float)(gh - 3) * u - art.y, art.x, art.y };
	game_q = (SDL_Rect){ (int)gx, (int)(has_art && stand.y < gy ? stand.y : gy), (int)((float)(gw + 1) * u) + 1, 0 };
	game_q.h = (int)(gy + (float)(gh + 1) * u) + 1 - game_q.y;
	/* Zyper's head is over the box's right end, where the box is wide enough to keep him clear of the
	 * console; a cover keeps clear of him as it does of the box */
	head_x = gx + (float)(gw - ZY_BODY_COLS - 1) * u;
	head = head_x + (float)SAVER_HEAD_COLS * u >= stand.x + stand.w + 2 * u;
	if (head && gy - (float)SAVER_HEAD_ROWS * u < (float)game_q.y) {
		game_q.h += game_q.y - (int)(gy - (float)SAVER_HEAD_ROWS * u);
		game_q.y = (int)(gy - (float)SAVER_HEAD_ROWS * u);
	}
	keys_q = (SDL_Rect){ (int)kx, (int)ky, (int)((float)(kw + 1) * u) + 1, (int)((float)(kh + 1) * u) + 1 };

	SDL_SetRenderDrawColor(r, ink.r, ink.g, ink.b, 255);
	SDL_RenderClear(r);
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	if (g_sv.video) {
		t = snapv_texture(&w, &h, &src);
		/* A host shot has no daemon: a screenshot it is given, or the test
		 * picture MP4's shots use */
		if (g_shot_saver >= 0) {
			static SDL_Texture *pic;

			if (g_shot_saver_pic && !pic) pic = IMG_LoadTexture(r, g_shot_saver_pic);
			if (pic) {
				t = pic;
				SDL_QueryTexture(pic, NULL, NULL, &w, &h);
			} else {
				if (!mp4v_texture(NULL)) mp4v_test_picture(r, 640, 480);
				t = mp4v_texture(NULL);
				w = 640; h = 480;
			}
			src = (SDL_Rect){ 0, 0, 0, 0 };
		}
		if (t && w > 0 && h > 0) {
			/* The whole screen, in its own shape, never stretched, the
			 * slabs over it */
			saver_rect at = saver_fit((saver_rect){ 0, 0, ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H }, w, h, 8.0f);

			SDL_RenderCopyF(r, t, src.w > 0 ? &src : NULL, &(SDL_FRect){ at.x, at.y, at.w, at.h });
		}
	} else if (g_sv.cover && g_sv.cw > 0 && g_sv.ch > 0) {
		/* A cover is small: not blown up past a third more, on a ground of
		 * its own, as large as it goes clear of both slabs */
		saver_rect at = saver_art_place(ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H,
		                                (saver_rect){ game_q.x, game_q.y, game_q.w, game_q.h },
		                                (saver_rect){ keys_q.x, keys_q.y, keys_q.w, keys_q.h },
		                                (saver_rect){ gx, ky, tc ? (float)(tc + 1) * u : 0, (float)(kh + 1) * u },
		                                gap, g_sv.cw, g_sv.ch, 1.34f);

		SDL_RenderCopyF(r, g_sv.cover, NULL, &(SDL_FRect){ at.x, at.y, at.w, at.h });
	}
	/* Fading up from black, and to it */
	if (al < 255) {
		SDL_SetRenderDrawColor(r, ink.r, ink.g, ink.b, (Uint8)(255 - al));
		SDL_RenderFillRect(r, NULL);
	}
	if (al > 0) {
		const SDL_Color text = ui_fade(UI_TEXT, alpha), dim = ui_fade(UI_TEXT_DIM, alpha);
		const float x = gx + (float)(tile + pad) * u, y = gy + (float)padv * u;
		const float cx = kx + (float)pad * u, cy = ky + (float)padv * u;

		/* The game, at the foot: its console, and its system in the quiet
		 * line over its name, as a notice says its heading over its body */
		/* A shot's is never the one frame in thirty with his eyes shut */
		if (head) saver_head(r, head_x, gy, u, alpha < 0 ? 0 : alpha > 1 ? 1 : alpha, al, g_shot_saver >= 0 ? 1000 : SDL_GetTicks());
		pixelbox_draw(r, &g_sv.game_box, gx, gy, gw, gh, tile, ui_sys_mark(g_sv.accent), al);
		if (has_art) {
			SDL_SetTextureAlphaMod(g_sv.art, al);
			SDL_RenderCopyF(r, g_sv.art, NULL, &stand);
		}
		ui_text(r, fm, fit_s, (int)x, ui_line_y(UI_F_META, (int)y), -1, dim);
		if (!two) ui_text(r, fl, g_sv.title, (int)x, ui_line_y(UI_F_LABEL, (int)y + line_m + gap), -1, text);
		for (int i = 0; two && i < names; i++)
			ui_text(r, ft, name[i], (int)x, ui_cap_y(ft, (int)y + line_m + gap + i * DS_LINE_META + DS_LINE_META / 2), -1, text);
		/* The keys, at the top's right: START plays it, anything else goes
		 * back */
		pixelbox_draw(r, &g_sv.keys_box, kx, ky, kw, kh, 0, 0, al);
		page_hint_fade(r, "START", play, (int)cx, (int)(cy + DS_HINT_GLYPH / 2.0f), false, false, al);
		ui_text(r, fc, back, (int)cx, ui_cap_y(fc, (int)lroundf(ky + (float)(kh - padv) * u - DS_LINE_META / 3.0f)), -1, dim);
	}
	/* It stays while one clip fades out and the next one in */
	if (told) pixelbox_time(r, &g_sv.time_box, gx, ky, kh, pad, &tm, g_clock24);
	plat_draw_osd(r);
	plat_present();
}

/* --saver [cover]: one frame of it for a host shot, the first game on the
 * first shelf that has one, a test picture for its video or its cover when
 * the card has none (there is no daemon to play a snap) */
void saver_shot(app *a)
{
	if (g_shot_clock) {
		clock_saver_draw(a, 0);
		return;
	}
	int i, j = 0;

	/* The game the shelf is on, else the first game on the first shelf */
	i = a->sys_cursor;
	if (i >= 0 && i < a->sys.count && !is_mp4(&a->sys.systems[i]) && a->view[i].list.count > 0)
		j = a->view[i].cursor;
	else
		for (i = 0; i < a->sys.count; i++)
			if (!is_mp4(&a->sys.systems[i]) && !a->view[i].owner && a->view[i].list.count > 0) break;
	if (i < a->sys.count) {
		const game_entry *g = &a->view[i].list.items[j < a->view[i].list.count ? j : 0];

		snprintf(g_sv.title, sizeof g_sv.title, "%s", g->title[0] ? g->title : g->name);
		snprintf(g_sv.sysname, sizeof g_sv.sysname, "%s", a->sys.systems[i].name);
		g_sv.accent = a->sys.systems[i].accent;
		snprintf(g_sv.tag, sizeof g_sv.tag, "%s", a->sys.systems[i].tag);
	}
	g_sv.video = g_shot_saver == 0;
	if (!g_sv.video && !g_sv.cover) {
		/* A file given is loaded as saver_next loads a cover; with none, a
		 * cover of the card's, as the screensaver picks one (saver_pool_build,
		 * saver_next) */
		if (g_shot_saver_pic &&
		    (g_sv.cover = saver_cover_load(a->r, g_shot_saver_pic, &g_sv.cw, &g_sv.ch))) {
			/* loaded as saver_next loads one */
		} else if (!g_shot_saver_pic && (saver_pool_build(a, false), g_sv.n > 0) &&
		           saver_next(a, plat_now_ms())) {
			/* the card's own, its title and system with it */
			saver_pool_free();
		} else {
			saver_pool_free();
			if (!mp4v_texture(NULL)) mp4v_test_picture(a->r, 640, 480);
			g_sv.cover = mp4v_texture(NULL);
			g_sv.cw = 640;
			g_sv.ch = 480;
		}
	}
	saver_draw(a, g_shot_saver_alpha);
	g_sv.cover = NULL;
}

static bool saver_pass_once(app *a);

/* One pass of the shelf's loop, after the power button and Auto Off have had
 * theirs. True when the screensaver took the pass (the loop goes round
 * again). Its end is kept, whatever the pass did and however long its snap
 * took to open, so the next pass's gap is only what came between
 * (saver_beat_lost). */
bool saver_pass(app *a)
{
	bool took = saver_pass_once(a);

	if (g_sv.on) saver_beat_done(&g_sv.beat, plat_now_ms());
	return took;
}

static bool saver_pass_once(app *a)
{
	unsigned now = plat_now_ms();
	bool any = false, press = false, busy, newpic = false, ready, draw;
	saver_end why;
	float alpha = 0;
	int pct = -1, b;
	bool charging = false;

	/* A gap: a menu, a game or a message had the screen in between, and
	 * whatever this drew is not on it any more */
	if (g_sv.on && saver_beat_lost(&g_sv.beat, now)) saver_stop(a, "something else had the screen");
	for (b = 0; b < IN_COUNT && !any; b++)
		any = a->in.pressed[b] || a->in.down[b];
	if (!battery_now(&pct, &charging)) pct = -1;
	/* Not idle: music playing, File Transfer on, a long task at work, or
	 * the Video view's snap playing on the shelf: a video somebody is
	 * watching, which the screensaver's own would take the place of, and
	 * whose first press it would eat (2026-11-19, on the 1.1.0 test build:
	 * every key only brought the collapsed bar up) */
	busy = mp4c_playing() || g_xs.on || long_task_busy() || shelf_video_playing();

	if (!g_sv.on) {
		if (g_sv.waits && (any || busy)) {
			album_saver_end();
			g_sv.waits = false;
			return false;
		}
		if (!g_sv.waits && !saver_due(&g_sv.st, now, g_saver_s, any, busy || saver_low_battery(pct, charging)))
			return false;
		/* Screensaver Shows on Album: its slideshow, once the card is
		 * read; the games' videos where it has no picture */
		/* A handheld whose clock was never set has no time to tell: the games */
		if (g_saver_shows == SAVER_SHOWS_CLOCK && clock_is_set(time(NULL))) {
			snap_off();
			g_sv.on = g_sv.clock = true;
			g_sv.video = false;
			g_sv.started = now;
			g_sv.last_draw = 0;
			fprintf(stderr, "saver: starts, the clock\n");
		} else if (g_saver_shows == SAVER_SHOWS_ALBUM) {
			album_saver_is is = album_saver_begin(a);

			g_sv.waits = is == ALBUM_SAVER_WAIT;
			if (g_sv.waits) return false;
			if (is == ALBUM_SAVER_READY) {
				snap_off();
				g_sv.on = g_sv.album = true;
				g_sv.video = false;
				g_sv.started = now;
				g_sv.last_draw = 0;
			}
		}
		if (!g_sv.on && !saver_begin(a, now)) return false;
	}
	/* Decoding video warms the chip: "Getting hot" (src/heat.h) is due, so
	 * the screensaver goes, and the shelf says it as it does on any pass
	 * (heat_watch takes it). It stays gone until a button. */
	if (g_heat.due) {
		saver_spend(&g_sv.st);
		saver_stop(a, "the chip is getting hot");
		return true;
	}
	why = saver_must_end(now, g_sv.started, busy, pct, charging);
	if (why != SAVER_GO_ON) {
		/* Ended on its own: on battery's cap or a low battery it waits for a
		 * button; a task starting only waits for the task */
		if (why != SAVER_END_HELD) saver_spend(&g_sv.st);
		saver_stop(a, why == SAVER_END_HELD ? "a long task began"
		              : why == SAVER_END_BATTERY ? "the battery is low" : "on battery for long enough");
		return true;
	}

	/* A button: START boots the game on screen, as A on its card would; the
	 * volume and brightness keys do their own work and leave it be; any
	 * other goes back to the shelf as it was, and is spent doing that */
	for (b = 0; b < IN_COUNT; b++)
		if (a->in.pressed[b] && b != IN_VOLUP && b != IN_VOLDN && b != IN_BRIGHTUP &&
		    b != IN_BRIGHTDN)
			press = true;
	if (press) {
		bool boot = !g_sv.album && !g_sv.clock && a->in.pressed[IN_START] && g_sv.at >= 0 && g_sv.at < g_sv.n;
		int shelf = boot ? g_sv.shelf[g_sv.at] : -1, game = boot ? g_sv.game[g_sv.at] : -1;

		saver_stop(a, boot ? "START" : "a button");
		plat_input_flush();
		memset(&a->in, 0, sizeof a->in);
		if (boot) {
			uisound_play(DS_SOUND_ACCEPT);
			g_pick.shelf = shelf;
			g_pick.game = game;
			g_pick.hold_ms = 0;
			pick_launch(a);
		}
		return true;
	}

	if (g_sv.clock) {
		newpic = clock_saver_step(now);
		ready = true;
	} else if (g_sv.album) {
		newpic = album_saver_step(a, now);
		ready = true;
	} else if (g_sv.video) {
		newpic = snapv_update(a->r);
		ready = snapv_texture(NULL, NULL, NULL) != NULL;
	} else {
		ready = g_sv.cover != NULL;
	}
	if (!g_sv.album && !g_sv.clock && saver_show_step(&g_sv.show, now, ready, &alpha)) {
		if (!saver_next(a, now)) {
			saver_spend(&g_sv.st);
			saver_stop(a, "nothing more to show");
			return true;
		}
		alpha = 0;
	}
	/* A frame when the daemon put out a new picture, while a fade moves, a
	 * moment after the volume bar, and once a second regardless (the
	 * heartbeat the shelf has): a cover or a held picture is one drawn frame */
	draw = newpic || (!g_sv.album && !g_sv.clock && saver_show_moving(&g_sv.show)) || now - g_sv.last_draw >= 1000 ||
	       plat_osd_until() != UINT32_MAX;
	/* The housekeeping every pass of the shelf's loop does through
	 * tick_theme - a File Transfer behind the shelf, the update's daily look,
	 * the theme's hour - and a theme that turned is a frame */
	g_ctl_shelf_pass = true;
	if (tick_theme(a)) draw = true;
	g_ctl_shelf_pass = false;
	if (draw) {
		if (g_sv.clock) {
			clock_saver_draw(a, now);
			plat_draw_osd(a->r);
			plat_present();
		} else if (g_sv.album) album_saver_draw(a, now);
		else saver_draw(a, alpha);
		g_sv.last_draw = now;
	} else {
		plat_input_wait(16);
	}
	return true;
}
