/* SPDX-License-Identifier: GPL-3.0-only */
/* Album's page. See src/album_screen.h. */
#include "album_screen.h"

#include "album_immich.h"
#include "album_state.h"
#include "album_show.h"
#include "album_view.h"
#include "albumfit.h"
#include "albumkeys_screen.h"
#include "card2img.h"
#include "artshrink.h"
#include "artsrc.h"
#include "card2_shelf.h"
#include "mediafetch.h"
#include "snapshelf.h"
#include "aout_route.h"
#include "clock.h"
#include "confirmq.h"
#include "db.h"
#include "device/desk.h"
#include "ds/focus.h"
#include "ds/layout.h"
#include "ds/pop.h"
#include "home.h"
#include "immich_screen.h"
#include "immichd.h"
#include "i18n.h"
#include "keyhints_draw.h"
#include "levels.h"
#include "library.h"
#include "menumotion.h"
#include "panel.h"
#include "pixelart.h"
#include "shotname.h"
#include "stats.h"
#include "texload.h"
#include "vidstill_img.h"
#include "theme.h"
#include "ui.h"
#include "uisound.h"
#include "zyperdraw.h"
#include "shelfbuild.h"
#include "spritetex.h"

#include <SDL_image.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

/* How long the first frame waits for the card's pictures: a card of a few
 * hundred has them by then, and opens with them; a larger one opens at once
 * and has them when they are read */
#define READ_WAIT 100
/* ...and how long it is before the page says that it reads them */
#define READ_SAID 500
/* The pictures asked of the art workers and not yet back, at most: under
 * their queue of 24, so none asked is ever dropped unseen */
#define ASK_MAX 12
/* A tile's and an album's corners, and the size of the words on them */
#define TILE_RADIUS 6
#define CARD_RADIUS 10
/* A game's cover in its album's corner: the side it is read at, and drawn at */
#define COVER_SIDE 96
#define COVER_DRAWN 40
/* A cell of the pixel art on an album with no picture to show, in units */
#define ART_CELL 8

#define ALBUM_OLDEST_KEY "album.oldest"
#define ALBUM_ZOOM_KEY "album.zoom"
/* A tile too small for words on it */
#define SMALL_TILE 100

static int g_pending;

/* ---- the clock, as src/shotname.h keeps a time -------------------------- */

/* When a picture was taken, as the shelf said it: "today 21:40", "3d ago"
 * (stats_ago's days, and the time it was taken for today and yesterday) */
static void when_words(long when, char *out, size_t n)
{
	char ago[48], clock[16];
	int y, mo, d, h, mi, s;
	time_t now = time(NULL), then;
	struct tm tm;

	shot_parts(when, &y, &mo, &d, &h, &mi, &s);
	memset(&tm, 0, sizeof tm);
	tm.tm_year = y - 1900;
	tm.tm_mon = mo - 1;
	tm.tm_mday = d;
	tm.tm_hour = h;
	tm.tm_min = mi;
	tm.tm_sec = s;
	tm.tm_isdst = -1;
	then = mktime(&tm);
	stats_ago((long)then, (long)now, ago, sizeof ago);
	if (shot_days_before(when, album_now()) <= 1) {
		strftime(clock, sizeof clock, g_clock24 ? "%H:%M" : "%I:%M %p", &tm);
		snprintf(out, n, "%s %s", ago, clock[0] == '0' && !g_clock24 ? clock + 1 : clock);
	} else {
		snprintf(out, n, "%s", ago);
	}
}

/* ---- names -------------------------------------------------------------- */

void album_path(const alb_item *it, char *out, size_t n)
{
	if (it->days > 0) snprintf(out, n, "%s/%s/%s", P_CARD, ALB_DELETED_DIR, it->path);
	else snprintf(out, n, "%s/%s", P_CARD, it->path);
}

/* A game's name as its shelf shows it, from the part of a file's name that
 * is the game's (the hotkey's shot_game_part, OpenBOR's module): the game's
 * own title when it is on the card, else that part as a title */
static void game_title(album_state *st, int owner, const char *part, size_t plen, char *out, size_t n)
{
	app *a = st->a;
	char key[256], name[256];
	const game_list *gl;

	if (owner < 0 || owner >= sys_kept(a)) {
		snprintf(out, n, "%.*s", (int)plen, part);
		return;
	}
	gl = sys_games_c(&a->view[owner]);
	for (int k = 0; k < gl->count; k++) {
		if (gl->items[k].folder) continue;
		shot_game_part(gl->items[k].name, key, sizeof key);
		if (strlen(key) == plen && !memcmp(key, part, plen)) {
			snprintf(out, n, "%s", gl->items[k].title);
			return;
		}
	}
	snprintf(name, sizeof name, "%.*s", (int)plen, part);
	lib_display_title(db_lib(), a->sys.systems[owner].folder, "", name, out, n);
}

bool album_game_of(album_state *st, const alb_item *it, int *shelf, int *game)
{
	app *a = st->a;
	const char *part = alb_base(it);
	const game_list *gl;
	char key[256];

	if (!alb_of_game(it) || it->owner < 0 || it->owner >= sys_kept(a)) return false;
	gl = sys_games_c(&a->view[it->owner]);
	for (int k = 0; k < gl->count; k++) {
		if (gl->items[k].folder) continue;
		shot_game_part(gl->items[k].name, key, sizeof key);
		if (strlen(key) == it->glen && !memcmp(key, part, it->glen)) {
			*shelf = it->owner;
			*game = k;
			return true;
		}
	}
	return false;
}

void album_words(album_state *st, const alb_item *it, char *name, size_t nn, char *facts, size_t fn)
{
	app *a = st->a;
	const char *base = alb_base(it), *sys;
	char when[80];

	if (st->list_imm) {
		album_imm_words(st, it, name, nn, facts, fn);
		return;
	}
	if (it->kind == ALB_PIC) {
		const char *dot = strrchr(base, '.');

		snprintf(name, nn, "%.*s", (int)(dot ? dot - base : (long)strlen(base)), base);
		sys = ALB_PICTURES_DIR;
	} else {
		game_title(st, it->owner, base, it->glen, name, nn);
		sys = it->owner >= 0 && it->owner < sys_kept(a) ? a->sys.systems[it->owner].name : SHOT_LAUNCHER_DIR;
	}
	if (it->days > 0) {
		snprintf(facts, fn, TN(S_ALBUM_GOES_IN, it->days), it->days);
	} else {
		when_words(it->when, when, sizeof when);
		snprintf(facts, fn, "%s \xc2\xb7 %s", sys, when);
	}
	if (it->ms) {
		const size_t have = strlen(facts);
		char len[24];

		vidstill_time(it->ms, len, sizeof len);
		snprintf(facts + have, fn - have, " \xc2\xb7 %s", len);
	}
}

/* ---- the model ---------------------------------------------------------- */

/* The system a deleted picture was of, by the folder its path kept */
static int owner_of(app *a, const char *path)
{
	size_t pre = strlen(SHOT_DIR);
	const char *f, *e;

	if (strncmp(path, SHOT_DIR, pre) || path[pre] != '/') {
		if (!strncmp(path, SHOT_OPENBOR_DIR, strlen(SHOT_OPENBOR_DIR)))
			for (int si = 0; si < sys_kept(a); si++)
				if (!strcmp(a->sys.systems[si].tag, "OPENBOR")) return si;
		return -1;
	}
	f = path + pre + 1;
	if (!(e = strchr(f, '/'))) return -1;
	for (int si = 0; si < sys_kept(a); si++) {
		const system_cfg *sc = &a->sys.systems[si];

		if (a->view[si].owner || is_mp4(sc) || !sc->folder[0]) continue;
		if (strlen(sc->folder) == (size_t)(e - f) && !memcmp(sc->folder, f, (size_t)(e - f))) return si;
	}
	return -1;
}

static void model_free(album_state *st)
{
	free(st->it);
	free(st->del);
	st->it = st->del = NULL;
	st->n = st->ndel = st->nal = 0;
}

static void albums_build(album_state *st);
static void list_build(album_state *st, int cur, int top);

/* What the reader read, taken into the model */
static void model_take(album_state *st)
{
	model_free(st);
	album_read_take(st->rd, &st->it, &st->n, &st->del, &st->ndel);
	st->rd = NULL;
	fprintf(stderr, "album: read the card, %d pictures\n", st->n);
	alb_fav_load(db_lib(), P_CARD, st->it, st->n);
	for (int i = 0; i < st->ndel; i++)
		if (alb_of_game(&st->del[i])) st->del[i].owner = (short)owner_of(st->a, st->del[i].path);
	albums_build(st);
}

/* Recently Deleted read again: its list, a small file, and no folder */
static void deleted_read(album_state *st)
{
	free(st->del);
	st->del = NULL;
	st->ndel = alb_deleted(P_CARD, album_now() / 86400, &st->del);
	if (st->ndel < 0) st->ndel = 0;
	for (int i = 0; i < st->ndel; i++)
		if (alb_of_game(&st->del[i])) st->del[i].owner = (short)owner_of(st->a, st->del[i].path);
}

/* The albums and their names, from the pictures in memory */
static void albums_build(album_state *st)
{
	if (st->tab == ALBUM_TAB_IMMICH) {
		album_imm_albums(st);
		return;
	}
	st->nal = alb_albums(st->it, st->n, st->del, st->ndel, st->al, ALBUM_ALBUMS);
	for (int i = 0; i < st->nal; i++) {
		const alb_album *al = &st->al[i];

		switch (al->kind) {
		case ALB_A_FAV: snprintf(st->al_name[i], sizeof st->al_name[i], "%s", T(S_LIBRARY_FAVORITES)); break;
		case ALB_A_PICS: snprintf(st->al_name[i], sizeof st->al_name[i], "%s", ALB_PICTURES_DIR); break;
		case ALB_A_VIDEOS: snprintf(st->al_name[i], sizeof st->al_name[i], "%s", T(S_ALBUM_VIDEOS)); break;
		case ALB_A_DELETED: snprintf(st->al_name[i], sizeof st->al_name[i], "%s", T(S_ALBUM_DELETED)); break;
		case ALB_A_GAME:
			if (al->owner < 0) snprintf(st->al_name[i], sizeof st->al_name[i], "%s", al->game);
			else game_title(st, al->owner, al->game, strlen(al->game), st->al_name[i], sizeof st->al_name[i]);
			break;
		case ALB_A_IMMICH: break;
		}
	}
}

/* ---- what is in sight --------------------------------------------------- */

static bool pictures(const album_state *st)
{
	return st->tab == ALBUM_TAB_LIBRARY || st->open >= 0;
}

bool pictures_in_sight(const album_state *st)
{
	return pictures(st);
}

static void tex_free(album_state *st)
{
	for (int i = 0; i < st->ntex; i++)
		if (st->tex[i].t) SDL_DestroyTexture(st->tex[i].t);
	for (int i = 0; st->cov && i < st->ntex; i++)
		if (st->cov[i].t) SDL_DestroyTexture(st->cov[i].t);
	free(st->cov);
	st->cov = NULL;
	free(st->tex);
	st->tex = NULL;
	st->ntex = 0;
	st->win_first = 0;
	st->win_last = -1;
	st->said_read = false;
	for (int i = 0; i < 4; i++) {
		if (st->art[i]) SDL_DestroyTexture(st->art[i]);
		st->art[i] = NULL;
	}
	if (st->view.t) SDL_DestroyTexture(st->view.t);
	memset(&st->view, 0, sizeof st->view);
	st->view_for = -1;
	/* What was asked is for places that are no more */
	texload_bump();
	g_pending = 0;
}

static void ring_rest(album_state *st)
{
	if (st->cur >= 0 && st->cur < st->lay.n) {
		const alb_cell *c = &st->lay.cell[st->cur];

		st->ring_to[0] = (float)c->x;
		st->ring_to[1] = (float)c->y;
		st->ring_to[2] = (float)c->w;
		st->ring_to[3] = (float)c->h;
	}
	memcpy(st->ring_from, st->ring_to, sizeof st->ring_from);
	st->ring_at = 0;
}

/* The longer side a cell's picture is read at: no less than the cell is on
 * the panel, so none is drawn larger than it was read, and no more than
 * that needs. A tile is cut square from a picture, mostly of 4:3. */
static int tile_side(const album_state *st)
{
	float px = st->lay.n ? (float)st->lay.cell[0].w * ds_focus_k() * (pictures(st) ? 4.0f / 3 : 1) : 0;

	return px <= 128 ? 128 : px <= 256 ? 256 : 512;
}

/* The server's photos so far, laid out: the list, and where each sits */
static void imm_lay(album_state *st, int n)
{
	long *key = n > 0 ? malloc((size_t)n * sizeof *key) : NULL;
	int *list = n > 0 ? realloc(st->list, (size_t)n * sizeof *list) : NULL;

	if (list) st->list = list;
	if (!key || !list) n = 0;
	for (int i = 0; i < n; i++) list[i] = i;
	if (n) album_imm_keys(st, key, album_now());
	st->nlist = n;
	alb_lay_free(&st->lay);
	alb_lay_photos(key, n, !album_imm_headed(st), alb_zoom_tile(st->zoom), ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H, &st->lay);
	free(key);
}

/* More of them came: they go after the ones there are, whose places,
 * pictures and the focus stay as they are. Or the list is another now, and
 * can be shorter, or empty: the focus stays on its photo where that is still
 * there, and else on the last place before it. */
static void imm_grow(album_state *st)
{
	bool other = album_imm_another(st);
	int was = st->ntex, n = album_imm_begin(st), to = st->cur < n ? st->cur : n - 1;
	album_tex *tex;

	if (!other && was && n == was) return;
	if (other || !was || n < was) {
		for (int i = 0; i < n && st->focus_id[0]; i++)
			if (!strcmp(album_imm_item(st, i)->path, st->focus_id)) { to = i; break; }
		st->list_no++;
		list_build(st, to, st->top_to);
		return;
	}
	imm_lay(st, n);
	if (!(tex = realloc(st->tex, (size_t)st->lay.n * sizeof *tex))) { list_build(st, st->cur, st->top_to); return; }
	memset(tex + was, 0, (size_t)(st->lay.n - was) * sizeof *tex);
	st->tex = tex;
	st->ntex = st->lay.n;
}

/* The list in sight and its layout, made from the model; the focus on `cur`
 * or the last place before it, the scroll at `top` or as near as shows it */
static void list_build(album_state *st, int cur, int top)
{
	long *key = NULL, now = album_now();
	int n = 0;

	tex_free(st);
	alb_lay_free(&st->lay);
	free(st->list);
	st->list = NULL;
	st->nlist = 0;
	st->list_del = st->list_imm = false;
	st->words_for = -1;

	if (!pictures(st)) {
		alb_lay_albums(st->nal, ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H, &st->lay);
	} else if (st->tab == ALBUM_TAB_IMMICH) {
		st->list_imm = true;
		imm_lay(st, album_imm_begin(st));
	} else {
		const alb_album *al = st->open >= 0 ? &st->al[st->open] : NULL;
		const alb_item *src = st->it;
		int count = st->n;

		if (al && al->kind == ALB_A_DELETED) {
			src = st->del;
			count = st->ndel;
			st->list_del = true;
		}
		if (count > 0) {
			st->list = malloc((size_t)count * sizeof *st->list);
			key = malloc((size_t)count * sizeof *key);
		}
		if (st->list && key) {
			for (int k = 0; k < count; k++) {
				/* Oldest First turns the stream round; Recently Deleted
				 * stays as it is, the one deleted last first */
				int i = st->oldest && !st->list_del ? count - 1 - k : k;
				alb_head h;

				if (al && !alb_in_album(al, &src[i])) continue;
				alb_head_of(src[i].when, now, album_group(st), &h);
				st->list[n] = i;
				key[n++] = h.key;
			}
		}
		st->nlist = n;
		alb_lay_photos(key, n, al != NULL, alb_zoom_tile(st->zoom), ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H, &st->lay);
		free(key);
	}
	st->zoom_at = 0;
	st->tile_side = tile_side(st);
	if (st->lay.n > 0) {
		st->tex = calloc((size_t)st->lay.n, sizeof *st->tex);
		st->ntex = st->tex ? st->lay.n : 0;
		if (st->ntex && !pictures(st)) st->cov = calloc((size_t)st->lay.n, sizeof *st->cov);
	}
	st->cur = cur < 0 ? 0 : cur >= st->lay.n ? st->lay.n - 1 : cur;
	if (st->cur < 0) st->cur = 0;
	st->top_from = st->top_to = alb_aim(&st->lay, st->cur, top);
	st->top_at = 0;
	ring_rest(st);
}

/* The pictures the list has read, kept across a change of it: a picture
 * that is still in the list keeps its texture, so a Delete leaves the others
 * on the screen and reads nothing again. */
typedef struct {
	int was;                /* its place in the list before */
	char path[256];
	album_tex x;
} kept_tex;

/* Takes them out of the list, which then frees none of them */
static int tex_keep(album_state *st, kept_tex **out)
{
	kept_tex *k;
	int n = 0;

	*out = NULL;
	if (!pictures(st) || !st->tex) return 0;
	for (int i = 0; i < st->ntex && i < st->nlist; i++) n += st->tex[i].t != NULL;
	if (!n || !(k = malloc((size_t)n * sizeof *k))) return 0;
	n = 0;
	for (int i = 0; i < st->ntex && i < st->nlist; i++) {
		if (!st->tex[i].t) continue;
		k[n].was = i;
		snprintf(k[n].path, sizeof k[n].path, "%s", album_at(st, i)->path);
		k[n++].x = st->tex[i];
		memset(&st->tex[i], 0, sizeof st->tex[i]);
	}
	*out = k;
	return n;
}

/* ...and puts each back where its picture is now: one place gone or come
 * moves the rest by one at most. One whose picture left is freed. */
static void tex_back(album_state *st, kept_tex *k, int n)
{
	for (int j = 0; j < n; j++) {
		int to = -1;

		for (int d = -1; pictures(st) && st->tex && d <= 1 && to < 0; d++) {
			int i = k[j].was + d;

			if (i >= 0 && i < st->ntex && i < st->nlist && !st->tex[i].t && !strcmp(album_at(st, i)->path, k[j].path)) to = i;
		}
		if (to < 0) {
			SDL_DestroyTexture(k[j].x.t);
		} else {
			st->tex[to] = k[j].x;
			st->tex[to].asked = false;
		}
	}
	free(k);
}

/* The albums and the list again after the model changed, the focus on place
 * `cur` or the last one before it */
static void list_again(album_state *st, int cur)
{
	int open_kind = st->open >= 0 ? (int)st->al[st->open].kind : -1;
	short owner = st->open >= 0 ? st->al[st->open].owner : -1;
	char game[128] = "";

	if (st->open >= 0) snprintf(game, sizeof game, "%s", st->al[st->open].game);
	albums_build(st);
	/* The album that was open, where it is now: a game's can have moved,
	 * or gone with its last picture */
	if (open_kind >= 0) {
		st->open = -1;
		for (int i = 0; i < st->nal; i++)
			if ((int)st->al[i].kind == open_kind && st->al[i].owner == owner && !strcmp(st->al[i].game, game)) st->open = i;
		if (st->open < 0) {
			st->tab = ALBUM_TAB_ALBUMS;
			cur = st->keep_cur[ALBUM_TAB_ALBUMS];
		}
	}
	list_build(st, cur, st->top_to);
}

/* The deleted picture at place `at` went back where it was: into the card's
 * pictures at its place in their order, the card not read */
static void album_came_back(album_state *st, int at)
{
	alb_item x = *album_at(st, at);
	kept_tex *k;
	int n = tex_keep(st, &k);

	x.days = 0;
	x.fav = 0;
	alb_put_in(&st->it, &st->n, &x);
	deleted_read(st);
	list_again(st, at);
	tex_back(st, k, n);
}

/* The picture at place `at` left the list in sight (deleted, deleted
 * forever, or no favorite any more in Favorites): the model changed in
 * memory, the card not read. `gone` when it left the card's pictures too. */
static void album_left(album_state *st, int at, bool gone)
{
	kept_tex *k;
	int n = tex_keep(st, &k);

	if (gone && !st->list_del) {
		int i = st->list[at];

		memmove(&st->it[i], &st->it[i + 1], (size_t)(st->n - i - 1) * sizeof *st->it);
		st->n--;
	}
	if (gone) deleted_read(st);
	list_again(st, at);
	tex_back(st, k, n);
}

/* ---- motion ------------------------------------------------------------- */

static float glide(float from, float to, unsigned at, unsigned now, unsigned ms)
{
	float t;

	if (!at || now - at >= ms) return to;
	t = ds_out((float)(now - at) / (float)ms);
	return from + (to - from) * t;
}

static float top_now(const album_state *st, unsigned now)
{
	return glide((float)st->top_from, (float)st->top_to, st->top_at, now, DS_MS_MOVE);
}

/* A zoom of the grid under way */
static bool zooming(const album_state *st, unsigned now)
{
	return st->zoom_at && now - st->zoom_at < DS_MS_MOVE;
}

/* The grid at another zoom: the focus stays on its picture, which stays
 * about where it is on the screen, and every texture read is kept (one read
 * small shows at once and is read again larger). */
static void zoom_to(album_state *st, int z)
{
	const alb_cell *c;
	kept_tex *k;
	unsigned now = anim_now();
	float s, x, y;
	int n, first = st->win_first, last = st->win_last, top;

	if (z == st->zoom) return;
	st->zoom = z;
	db_set_int(db_dev(), ALBUM_ZOOM_KEY, z);
	if (!pictures(st) || !st->lay.n) return;
	c = &st->lay.cell[st->cur];
	s = (float)c->w;
	x = (float)c->x + (float)c->w / 2;
	y = (float)c->y + (float)c->h / 2 - top_now(st, now);
	n = tex_keep(st, &k);
	list_build(st, st->cur, 0);
	tex_back(st, k, n);
	if (!st->lay.n) return;
	c = &st->lay.cell[st->cur];
	top = (int)lroundf((float)c->y + (float)c->h / 2 - y);
	st->top_from = st->top_to = alb_aim(&st->lay, st->cur, top);
	/* The cells that have a texture stay in the window while it zooms */
	st->win_first = first;
	st->win_last = last;
	st->zoom_s = s / (float)c->w;
	st->zoom_x = x;
	st->zoom_y = y;
	st->zoom_at = now ? now : 1;
}

static void focus_to(album_state *st, int to)
{
	unsigned now = anim_now();
	const alb_cell *c = &st->lay.cell[to];

	for (int k = 0; k < 4; k++) st->ring_from[k] = glide(st->ring_from[k], st->ring_to[k], st->ring_at, now, DS_MS_QUICK);
	st->top_from = (int)lroundf(top_now(st, now));
	st->cur = to;
	st->top_to = alb_aim(&st->lay, to, st->top_to);
	st->ring_to[0] = (float)c->x;
	st->ring_to[1] = (float)c->y;
	st->ring_to[2] = (float)c->w;
	st->ring_to[3] = (float)c->h;
	st->top_at = st->ring_at = now ? now : 1;
	st->words_for = -1;
}

/* ---- pictures ----------------------------------------------------------- */

SDL_Texture *album_load_now(SDL_Renderer *r, const char *path, int max_side, int *w, int *h)
{
	SDL_Surface *s = vidstill_named(path) ? vidstill_load(path) : albumfit_reads(path) ? card2_img_load(path) : NULL;
	SDL_Texture *t;

	s = max_side < 0 ? albumfit_tile(s, -max_side) : albumfit_shrink(s, max_side);
	if (!s) return NULL;
	t = SDL_CreateTextureFromSurface(r, s);
	if (t) {
		*w = s->w;
		*h = s->h;
	}
	SDL_FreeSurface(s);
	return t;
}

/* The picture a cell shows: a picture's own, an album's newest */
static const alb_item *cell_item(const album_state *st, int i)
{
	if (pictures(st)) return album_at(st, i);
	if (st->al[i].first < 0 || st->al[i].kind == ALB_A_DELETED) return NULL;
	return &st->it[st->al[i].first];
}

/* A picture read, in place of one read smaller where there was one */
static void tex_put(album_state *st, album_tex *x, SDL_Surface *s, int side)
{
	SDL_Texture *t = SDL_CreateTextureFromSurface(st->a->r, s);

	if (t) {
		if (x->t) SDL_DestroyTexture(x->t);
		x->t = t;
		x->w = s->w;
		x->h = s->h;
	}
	x->side = side;
	x->failed = !x->t;
}

static void album_got(void *ctx, texload_got *g)
{
	album_state *st = ctx;

	if (g->sys == ALBUM_TILE_SYS) {
		album_tex *x = g->idx >= 0 && g->idx < st->ntex ? &st->tex[g->idx] : NULL;

		if (g_pending > 0) g_pending--;
		if (x) {
			x->asked = false;      /* one that left the window on the way is asked again when it is back */
			/* One read larger that failed leaves the smaller, and is not
			 * asked again every frame */
			if (!g->surf) {
				x->failed = !x->t;
				x->side = st->tile_side;
			} else if (g->idx >= st->win_first && g->idx <= st->win_last) tex_put(st, x, g->surf, st->tile_side);
		}
	}
	if (g->sys == ALBUM_COVER_SYS) {
		album_tex *x = st->cov && g->idx >= 0 && g->idx < st->ntex ? &st->cov[g->idx] : NULL;

		if (g_pending > 0) g_pending--;
		if (x && !x->t && g->surf) {
			x->t = SDL_CreateTextureFromSurface(st->a->r, g->surf);
			x->w = g->surf->w;
			x->h = g->surf->h;
		}
		if (x) x->failed = !x->t;
	}
	if (g->sys == ALBUM_VIEW_SYS && g->idx == st->view_for) {
		st->view.asked = false;
		/* A second read, larger, that failed leaves the first */
		if (g->surf) tex_put(st, &st->view, g->surf, st->view_side);
		else if (st->view.t) st->view.side = st->view_side;
		else st->view.failed = true;
	}
	if (g->surf) {
		if (g->card) ui_card_free(g->surf);
		else SDL_FreeSurface(g->surf);
	}
	/* Every picture in sight read, said once a list: for the checks */
	if (!st->said_read && st->win_last >= st->win_first) {
		bool all = true;

		for (int i = st->win_first; all && i <= st->win_last && i < st->ntex; i++)
			all = st->tex[i].t || st->tex[i].failed;
		if (all) {
			st->said_read = true;
			fprintf(stderr, "album: in sight read\n");
		}
	}
}

/* The page that is open, for a picture that comes while a menu, a question
 * or a message is over it: those draw the page under them through the
 * shelf's own pass, which takes what the workers made (shelf_put) */
static album_state *g_page;

bool album_put(texload_got *g)
{
	if (g->sys == ALBUM_SHOW_SYS) {
		album_show_got(g);
		return true;
	}
	if (g->sys != ALBUM_TILE_SYS && g->sys != ALBUM_VIEW_SYS && g->sys != ALBUM_COVER_SYS) return false;
	if (g_page) {
		album_got(g_page, g);
	} else if (g->surf) {
		if (g->card) ui_card_free(g->surf);
		else SDL_FreeSurface(g->surf);
	}
	return true;
}

/* What the server sent since the last pass */
static void imm_pass(album_state *st)
{
	/* The photo in focus, by its id: its place is the list's, which can go */
	if (st->list_imm && st->cur >= 0 && st->cur < st->nlist) snprintf(st->focus_id, sizeof st->focus_id, "%s", album_at(st, st->cur)->path);
	else st->focus_id[0] = '\0';
	if (!album_imm_pass(st)) return;
	if (st->open >= 0) {
		imm_grow(st);
	} else {
		albums_build(st);
		list_build(st, st->cur, st->top_to);
	}
}

/* What was asked and will not come: another part (MP4, a list Sync brought)
 * told the workers to let go of everything */
void album_ask_again(album_state *st)
{
	const unsigned gen = texload_gen();

	if (gen == st->asked_gen) return;
	st->asked_gen = gen;
	g_pending = 0;
	st->view.asked = false;
	for (int i = 0; i < st->ntex; i++) {
		st->tex[i].asked = false;
		if (st->cov) st->cov[i].asked = false;
	}
}

static void textures(album_state *st, int top);

void album_tick(album_state *st)
{
	/* The strip's pictures after a fast step, whose turn had not come */
	textures(st, st->top_to);
	texload_deliver(theme_index(), album_got, st);
	imm_pass(st);
}

/* The box art of the game an album is of; false for an album that is no
 * game's, a game no longer on the card, or one with no cover */
static bool cover_path(album_state *st, const alb_album *al, char *out, size_t n)
{
	app *a = st->a;
	const game_list *gl;
	struct stat sb;
	char key[256];
	size_t plen = strlen(al->game);

	if (al->kind != ALB_A_GAME || al->owner < 0 || al->owner >= sys_kept(a)) return false;
	gl = sys_games_c(&a->view[al->owner]);
	for (int k = 0; k < gl->count; k++) {
		const game_entry *g = &gl->items[k];
		const system_cfg *s = &a->sys.systems[al->owner];

		if (g->folder) continue;
		shot_game_part(g->name, key, sizeof key);
		if (strlen(key) != plen || memcmp(key, al->game, plen)) continue;
		box_art_path(game_roms_root(s, g), game_folder(s, g), g->name, out, n);
		return stat(out, &sb) == 0 && sb.st_size > 0;
	}
	return false;
}

/* The cells near the window get their pictures, the nearest to the focus
 * first; those that left it give theirs back, but for while the grid zooms */
static void textures(album_state *st, int top)
{
	int first, last;
	bool hold = zooming(st, anim_now()) && st->win_last >= st->win_first;

	album_ask_again(st);
	if (!st->ntex) return;
	alb_window(&st->lay, top, &first, &last);
	for (int i = st->win_first; !hold && i <= st->win_last && i < st->ntex; i++) {
		album_tex *x = &st->tex[i];

		if ((i < first || i > last) && x->t) {
			SDL_DestroyTexture(x->t);
			x->t = NULL;
		}
	}
	st->win_first = hold && st->win_first < first ? st->win_first : first;
	st->win_last = hold && st->win_last > last ? st->win_last : last;
	for (int d = 0; d <= last - first; d++) {
		for (int s = -1; s <= 1; s += 2) {
			int i = st->cur + s * d;
			const alb_item *it;
			album_tex *x;
			char path[1536];

			if (i < first || i > last || i >= st->ntex || (d == 0 && s > 0)) continue;
			x = &st->tex[i];
			if (x->asked || x->failed || (x->t && (x->side >= st->tile_side || !album_tex_cut(x)))) continue;
			if (st->tab == ALBUM_TAB_IMMICH) {
				if (!album_imm_tile(st, i, path, sizeof path)) continue;
			} else {
				if (!(it = cell_item(st, i))) continue;
				album_path(it, path, sizeof path);
			}
			if (!texload_running()) {
				if (x->t) SDL_DestroyTexture(x->t);
				x->t = album_load_now(st->a->r, path, -st->tile_side, &x->w, &x->h);
				x->side = st->tile_side;
				x->failed = !x->t;
			} else if (g_pending < ASK_MAX && texload_want_fit(ALBUM_TILE_SYS, i, path, -st->tile_side)) {
				x->asked = true;
				g_pending++;
			}
		}
	}
	if (st->tab == ALBUM_TAB_IMMICH) album_imm_asked(st);
	/* A game's album has the game's cover small in its corner, as the
	 * shelf's card of a screenshot had: its own box art, where it has one */
	for (int i = first; st->cov && i <= last && i < st->ntex; i++) {
		album_tex *x = &st->cov[i];
		char path[1536];

		if (x->t || x->asked || x->failed) continue;
		if (!cover_path(st, &st->al[i], path, sizeof path)) { x->failed = true; continue; }
		if (!texload_running()) {
			x->t = album_load_now(st->a->r, path, COVER_SIDE, &x->w, &x->h);
			x->failed = !x->t;
			x->asked = true;
		} else if (g_pending < ASK_MAX && texload_want_fit(ALBUM_COVER_SYS, i, path, -COVER_SIDE)) {
			x->asked = true;
			g_pending++;
		}
	}
}

/* ---- the frame ---------------------------------------------------------- */

static void heading_words(const alb_head *h, char *out, size_t n)
{
	static const str_id WDAY[7] = { S_ALBUM_WDAY_SUN, S_ALBUM_WDAY_MON, S_ALBUM_WDAY_TUE, S_ALBUM_WDAY_WED,
	                                S_ALBUM_WDAY_THU, S_ALBUM_WDAY_FRI, S_ALBUM_WDAY_SAT };

	switch (h->kind) {
	case ALB_H_TODAY: snprintf(out, n, "%s", T(S_ALBUM_TODAY)); break;
	case ALB_H_YESTERDAY: snprintf(out, n, "%s", T(S_ALBUM_YESTERDAY)); break;
	case ALB_H_WEEKDAY: snprintf(out, n, "%s", T(WDAY[h->wday % 7])); break;
	case ALB_H_DAY:
		if (h->dated) snprintf(out, n, T(S_ALBUM_DAY_YEAR), T((str_id)(S_CLOCK_MONTH_JAN + h->mon - 1)), h->day, h->year);
		else snprintf(out, n, T(S_ALBUM_DAY), T((str_id)(S_CLOCK_MONTH_JAN + h->mon - 1)), h->day);
		break;
	case ALB_H_MONTH:
		if (h->dated) snprintf(out, n, T(S_ALBUM_MONTH_YEAR), T((str_id)(S_CLOCK_MONTH_JAN + h->mon - 1)), h->year);
		else snprintf(out, n, "%s", T((str_id)(S_CLOCK_MONTH_JAN + h->mon - 1)));
		break;
	case ALB_H_YEAR: snprintf(out, n, "%d", h->year); break;
	}
}

static void head_text(album_state *st, int hi, char *out, size_t n)
{
	alb_head h;

	alb_head_of(album_at(st, st->lay.head[hi].item)->when, album_now(), album_group(st), &h);
	heading_words(&h, out, n);
}

/* A picture's middle, cut to the shape of `dst`, drawn: by the nearest
 * pixel when it is drawn larger than it is, smoothly when smaller */
static void draw_cut(SDL_Renderer *r, const album_tex *x, const SDL_Rect *dst)
{
	SDL_Rect src = { 0, 0, x->w, x->h };

	if ((long)x->w * dst->h > (long)x->h * dst->w) {
		src.w = (int)((long)x->h * dst->w / dst->h);
		src.x = (x->w - src.w) / 2;
	} else {
		src.h = (int)((long)x->w * dst->h / dst->w);
		src.y = (x->h - src.h) / 2;
	}
	SDL_SetTextureScaleMode(x->t, (float)dst->w * ds_focus_k() >= (float)src.w ? SDL_ScaleModeNearest : SDL_ScaleModeLinear);
	SDL_RenderCopy(r, x->t, &src, dst);
}

static void draw_tabs(album_state *st)
{
	const char *const TAB[ALBUM_TABS] = { T(S_ALBUM_LIBRARY), T(S_ALBUM_ALBUMS), "Immich" };
	const int tabs = album_tabs();
	SDL_Renderer *r = st->a->r;
	TTF_Font *on = ui_face_at(34, true), *off = ui_face_at(34, false);
	int cy = DS_ALBUM_TABS_Y + DS_ALBUM_TABS_H / 2, w[ALBUM_TABS], total = 0, x, gap = 30;
	const char *prev = abk_name(st->keys.key[ABK_PREV]), *next = abk_name(st->keys.key[ABK_NEXT]);
	int bw = ui_button_width(prev, 32), nw2 = ui_button_width(next, 32);

	if (st->open >= 0) {
		char count[32];
		int nw, cw;

		if (st->list_imm) album_imm_count(st, count, sizeof count);
		else snprintf(count, sizeof count, "%d", st->lay.n);
		int full = ui_text_width(on, st->al_name[st->open]);

		nw = full;
		cw = ui_text_width(off, count);
		/* The room between the clock and the battery: a longer name slides */
		if (nw > ZYPEROS_SCREEN_W - 460) nw = ZYPEROS_SCREEN_W - 460;
		x = (ZYPEROS_SCREEN_W - nw - 16 - cw) / 2;
		if (full > nw) ui_text_marquee(r, on, st->al_name[st->open], x, ui_cap_y(on, cy), nw, anim_now(), UI_TEXT);
		else ui_text(r, on, st->al_name[st->open], x, ui_cap_y(on, cy), -1, UI_TEXT);
		ui_text(r, off, count, x + nw + 16, ui_cap_y(off, cy), -1, UI_TEXT_DIM);
		return;
	}
	for (int i = 0; i < tabs; i++) {
		w[i] = ui_text_width(i == st->tab ? on : off, TAB[i]);
		total += w[i] + gap;
	}
	total += bw + nw2 + gap;
	x = (ZYPEROS_SCREEN_W - total) / 2;
	ui_button(r, prev, x + bw / 2, cy, 32, UI_BUTTON_PLAIN);
	x += bw + gap;
	for (int i = 0; i < tabs; i++) {
		TTF_Font *f = i == st->tab ? on : off;

		ui_text(r, f, TAB[i], x, ui_cap_y(f, cy), -1, i == st->tab ? UI_TEXT : UI_TEXT_DIM);
		if (i == st->tab)
			ui_round_rect(r, &(SDL_Rect){ x, DS_ALBUM_TABS_Y + DS_ALBUM_TABS_H - 7, w[i], 5 }, 2, ui_col(theme()->accent_ink, 255));
		x += w[i] + gap;
	}
	ui_button(r, next, x + nw2 / 2, cy, 32, UI_BUTTON_PLAIN);
}

/* An album with no picture of its own to show: its art, on its plate. */
static void draw_album_art(album_state *st, SDL_Renderer *r, const alb_album *al, const SDL_Rect *q)
{
	const char *const *rows;
	int w, h, at;

	switch (al->kind) {
	case ALB_A_IMMICH:
		/* One of the server's whose cover is not here: a heart on its
		 * favorites, the prints on all of it, and nothing on an album */
		if (!strcmp(al->game, "favorites")) goto heart;
		if (strcmp(al->game, "all")) return;
		at = 3, rows = PIXEL_THINGS_IMMICH_PHOTOS_ALL;
		w = PIXEL_THINGS_IMMICH_PHOTOS_ALL_W, h = PIXEL_THINGS_IMMICH_PHOTOS_ALL_H;
		break;
	case ALB_A_FAV:
	heart:
		at = 0, rows = PIXEL_THINGS_ALBUM_FAVORITES;
		w = PIXEL_THINGS_ALBUM_FAVORITES_W, h = PIXEL_THINGS_ALBUM_FAVORITES_H;
		break;
	case ALB_A_PICS:
		at = 1, rows = PIXEL_THINGS_ALBUM_PICTURES;
		w = PIXEL_THINGS_ALBUM_PICTURES_W, h = PIXEL_THINGS_ALBUM_PICTURES_H;
		break;
	case ALB_A_DELETED:
		at = 2, rows = PIXEL_THINGS_ALBUM_DELETED;
		w = PIXEL_THINGS_ALBUM_DELETED_W, h = PIXEL_THINGS_ALBUM_DELETED_H;
		break;
	default:
		return;
	}
	if (!st->art[at]) st->art[at] = sprite_texture(r, rows, w, h);
	if (!st->art[at]) return;
	sprite_draw_in(r, st->art[at], w, h, at == 3 ? 5 : ART_CELL, q);
}

/* The few words on a picture: a pill at one of its corners */
static void draw_pill(SDL_Renderer *r, const char *s, int right, int top)
{
	TTF_Font *f = ui_face_at(24, false);
	int w = ui_text_width(f, s) + 20;
	SDL_Rect q = { right - w, top, w, 32 };

	ui_round_rect(r, &q, 16, (SDL_Color){ 0, 0, 0, 168 });
	ui_text(r, f, s, q.x + 10, ui_cap_y(f, q.y + 16), -1, (SDL_Color){ 255, 255, 255, 255 });
}

void album_play_mark(SDL_Renderer *r, float x, float cy, float h, SDL_Color c)
{
	const float w = h * .86f;
	SDL_Vertex v[3] = { { { x, cy - h / 2 }, c, { 0, 0 } }, { { x + w, cy }, c, { 0, 0 } }, { { x, cy + h / 2 }, c, { 0, 0 } } };

	SDL_RenderGeometry(r, NULL, v, 3, NULL, 0);
}

/* A recording's pill at its tile's lower right: the play mark and how long
 * it is; on the smallest tiles the mark alone */
static void draw_length(SDL_Renderer *r, const alb_item *it, const SDL_Rect *q, bool small)
{
	TTF_Font *f = ui_face_at(24, false);
	char s[24] = "";
	SDL_Rect p = { 0, 0, small ? 26 : 32, small ? 24 : 32 };
	const int in = small ? 4 : 6;

	if (!small && it->ms) {
		vidstill_time(it->ms, s, sizeof s);
		p.w = 12 + 14 + 8 + ui_text_width(f, s) + 12;
	}
	p.x = q->x + q->w - in - p.w;
	p.y = q->y + q->h - in - p.h;
	ui_round_rect(r, &p, p.h / 2, (SDL_Color){ 0, 0, 0, 168 });
	album_play_mark(r, (float)p.x + (s[0] ? 12 : ((float)p.w - 12) / 2 + 1), (float)p.y + (float)p.h / 2, small ? 12 : 14,
	                (SDL_Color){ 255, 255, 255, 255 });
	if (s[0]) ui_text(r, f, s, p.x + 12 + 14 + 8, ui_cap_y(f, p.y + p.h / 2), -1, (SDL_Color){ 255, 255, 255, 255 });
}

/* Where the grid is in a zoom's move: the focused cell's middle in the
 * window, that middle in the grid, how large the cells are of their size,
 * and how far the move is (1 at rest) */
typedef struct { float x, y, cx, cy, s, t; } grid_at;

static grid_at grid_now(const album_state *st, int top, unsigned now)
{
	const alb_cell *c = &st->lay.cell[st->cur];
	grid_at g = { .cx = (float)c->x + (float)c->w / 2, .cy = (float)c->y + (float)c->h / 2, .s = 1, .t = 1 };

	g.x = g.cx;
	g.y = g.cy - (float)top;
	if (zooming(st, now)) {
		g.t = ds_out((float)(now - st->zoom_at) / (float)DS_MS_MOVE);
		g.s = st->zoom_s + (1 - st->zoom_s) * g.t;
		g.x = st->zoom_x + (g.x - st->zoom_x) * g.t;
		g.y = st->zoom_y + (g.y - st->zoom_y) * g.t;
	}
	return g;
}

static SDL_Rect cell_at(const album_state *st, int i, const grid_at *g)
{
	const alb_cell *c = &st->lay.cell[i];
	float x = g->x + ((float)c->x - g->cx) * g->s, y = g->y + ((float)c->y - g->cy) * g->s;
	int l = (int)lroundf(x), t = (int)lroundf(y);

	return (SDL_Rect){ l, t + DS_ALBUM_TOP, (int)lroundf(x + (float)c->w * g->s) - l, (int)lroundf(y + (float)c->h * g->s) - t };
}

/* The first heading worth drawing at `top`, a zoom's room over it kept: a
 * card can have a heading a day for years */
static int heads_from(const alb_layout *l, int top)
{
	int lo = 0, hi = l->nhead;

	while (lo < hi) {
		int mid = (lo + hi) / 2;

		if (l->head[mid].y < top - 2 * l->view_h) lo = mid + 1;
		else hi = mid;
	}
	return lo;
}

/* The grid's place while the card is read: plates where the first pictures
 * will be, and after a moment a line that says so */
static void draw_reading(album_state *st)
{
	SDL_Renderer *r = st->a->r;
	int w = 0, gap = DS_ALBUM_GAP, cols, tile = alb_zoom_tile(st->zoom), room = ZYPEROS_SCREEN_W - 2 * DS_ALBUM_SIDE;

	if (st->tab == ALBUM_TAB_LIBRARY) {
		cols = (room + gap + (tile + gap) / 2) / (tile + gap);
		w = (room - gap * (cols - 1)) / cols;
		SDL_RenderSetClipRect(r, &(SDL_Rect){ 0, DS_ALBUM_TOP, ZYPEROS_SCREEN_W, st->lay.view_h });
		for (int y = DS_ALBUM_TOP + DS_ALBUM_HEAD_H; y < DS_ALBUM_TOP + st->lay.view_h; y += w + gap)
			for (int c = 0; c < cols; c++)
				ui_round_rect(r, &(SDL_Rect){ DS_ALBUM_SIDE + c * (w + gap), y, w, w }, TILE_RADIUS, ui_col(theme()->raised, 255));
		SDL_RenderSetClipRect(r, NULL);
	}
	if (anim_now() - st->rd_at >= READ_SAID) {
		TTF_Font *f = ui_font(UI_F_META);

		ui_text(r, f, T(S_ALBUM_READING), DS_ALBUM_SIDE, ui_cap_y(f, ZYPEROS_SCREEN_H - DS_ALBUM_INFO_UP + 26), -1, UI_TEXT_DIM);
	}
}

static void draw_cells(album_state *st, int top)
{
	SDL_Renderer *r = st->a->r;
	TTF_Font *hf = ui_face_at(28, true), *nf = page_font(PAGE_META);
	int first = st->win_first, last = st->win_last;
	bool pics = pictures(st);
	unsigned now = anim_now();
	grid_at g = grid_now(st, top, now);
	char s[160];

	if (pics)
		for (int i = heads_from(&st->lay, top); i < st->lay.nhead; i++) {
			SDL_Color col = UI_TEXT_SOFT;
			int y = (int)lroundf(g.y + ((float)st->lay.head[i].y - g.cy) * g.s) + DS_ALBUM_TOP;

			if (y > DS_ALBUM_TOP + st->lay.view_h) break;
			/* The headings of the new zoom come in as it settles */
			col.a = (Uint8)lroundf((float)col.a * g.t);
			head_text(st, i, s, sizeof s);
			ui_text(r, hf, s, DS_ALBUM_SIDE, ui_cap_y(hf, y + DS_ALBUM_HEAD_H / 2), -1, col);
			if (!i && st->tab == ALBUM_TAB_LIBRARY) album_backup_words_draw(r, ZYPEROS_SCREEN_W - DS_ALBUM_SIDE, y + DS_ALBUM_HEAD_H / 2, col.a);
		}
	/* Smaller than they will be, more of them are in sight */
	while (g.s < 1 && first > 0 && cell_at(st, first - 1, &g).y + cell_at(st, first - 1, &g).h > DS_ALBUM_TOP) first--;
	while (g.s < 1 && last + 1 < st->lay.n && cell_at(st, last + 1, &g).y < DS_ALBUM_TOP + st->lay.view_h) last++;
	for (int i = first; i <= last && i < st->lay.n; i++) {
		const alb_cell *c = &st->lay.cell[i];
		const album_tex *x = st->ntex ? &st->tex[i] : NULL;
		SDL_Rect q = cell_at(st, i, &g);

		if (q.y + q.h < DS_ALBUM_TOP - 80 || q.y > DS_ALBUM_TOP + st->lay.view_h + 80) continue;

		if (x && x->t) {
			draw_cut(r, x, &q);
		} else {
			ui_round_rect(r, &q, pics ? TILE_RADIUS : CARD_RADIUS, st->list_imm ? album_imm_color(st, i) : ui_col(theme()->raised, 255));
			if (!pics) draw_album_art(st, r, &st->al[i], &q);
		}
		if (pics) {
			const alb_item *it = album_at(st, i);
			ui_glyph cloud = album_backup_mark(it);

			if (it->kind == ALB_VIDEO) draw_length(r, it, &q, c->w < SMALL_TILE);
			if (cloud != UI_GLYPH_COUNT) album_backup_mark_draw(r, &q, cloud);
			if (st->list_imm && album_imm_ms(st, i)) album_imm_video_mark(r, &q, album_imm_ms(st, i));
			/* On the smallest tiles the days are the line's to say, under the grid */
			if (it->days > 0) {
				if (c->w < SMALL_TILE) continue;
				snprintf(s, sizeof s, T(S_ALBUM_DAYS_LEFT), it->days);
				draw_pill(r, s, q.x + q.w - 6, q.y + 6);
			} else if (it->fav) {
				float hr = c->w < SMALL_TILE ? 7 : 10, in = hr * 2;

				draw_heart(r, (float)q.x + in, (float)(q.y + q.h) - in + 1, hr + 1, (SDL_Color){ 0, 0, 0, 120 });
				draw_heart(r, (float)q.x + in, (float)(q.y + q.h) - in, hr, (SDL_Color){ 255, 255, 255, 255 });
			}
		} else {
			const alb_album *al = &st->al[i];
			char name[160];

			if (st->cov && st->cov[i].t && x && x->t) {
				SDL_Rect cq = { q.x + 8, q.y + q.h - 8 - COVER_DRAWN, COVER_DRAWN, COVER_DRAWN };

				ui_round_rect(r, &(SDL_Rect){ cq.x - 2, cq.y - 2, cq.w + 4, cq.h + 4 }, 4, (SDL_Color){ 255, 255, 255, 255 });
				draw_cut(r, &st->cov[i], &cq);
			}
			if (al->count > 0) {
				snprintf(s, sizeof s, "%d", al->count);
				draw_pill(r, s, q.x + q.w - 8, q.y + q.h - 40);
			}
			ui_fit_text(nf, st->al_name[i], name, sizeof name, c->w - 4);
			ui_text(r, nf, name, q.x + 2, ui_cap_y(nf, q.y + q.h + 26), -1, UI_TEXT_SOFT);
		}
	}
}

static void album_draw(album_state *st)
{
	app *a = st->a;
	SDL_Renderer *r = a->r;
	unsigned now = anim_now();
	int W = ZYPEROS_SCREEN_W, H = ZYPEROS_SCREEN_H, top = (int)lroundf(top_now(st, now));
	int info = H - DS_ALBUM_INFO_UP + 26, foot = H - (768 - DS_FOOT_Y), nf = 0;
	bool pics = pictures(st);
	key_hint hints[5];
	char zoom[24];
	float ring[4];

	draw_background(a);
	draw_status(a);
	draw_tabs(st);

	if (!st->lay.n) {
		TTF_Font *f = ui_font(UI_F_META);
		bool del = st->open >= 0 && st->al[st->open].kind == ALB_A_DELETED;

		if (st->rd) draw_reading(st);
		else if (st->tab == ALBUM_TAB_IMMICH) ui_text(r, f, album_imm_nothing(st), W / 2, ui_cap_y(f, DS_ALBUM_TOP + st->lay.view_h / 2), 0, UI_TEXT_DIM);
		else ui_text(r, f, T(del ? S_ALBUM_DELETED_EMPTY : S_ALBUM_EMPTY), W / 2, ui_cap_y(f, DS_ALBUM_TOP + st->lay.view_h / 2), 0, UI_TEXT_DIM);
		hints[nf++] = (key_hint){ "B", T(st->open >= 0 ? S_GAMES_BACK : S_GAMES_SYSTEMS) };
		keyhints_draw(r, hints, nf, DS_ALBUM_SIDE, W - DS_ALBUM_SIDE, foot, KEYHINTS_SPREAD, true, 255);
		ds_pop_draw(r, plat_now_ms());
		return;
	}

	textures(st, top);
	SDL_RenderSetClipRect(r, &(SDL_Rect){ 0, DS_ALBUM_TOP, W, st->lay.view_h });
	draw_cells(st, top);
	for (int k = 0; k < 4; k++) ring[k] = glide(st->ring_from[k], st->ring_to[k], st->ring_at, now, DS_MS_QUICK);
	if (zooming(st, now)) {
		grid_at g = grid_now(st, top, now);
		SDL_Rect q = cell_at(st, st->cur, &g);

		ring[0] = (float)q.x, ring[1] = (float)(q.y - DS_ALBUM_TOP + top), ring[2] = (float)q.w, ring[3] = (float)q.h;
	}
	ds_focus_ring(r, (SDL_FRect){ ring[0], ring[1] + (float)(DS_ALBUM_TOP - top), ring[2], ring[3] },
	              pics ? TILE_RADIUS : CARD_RADIUS, 255);
	SDL_RenderSetClipRect(r, NULL);

	/* The heading that scrolled away, kept in sight */
	if (pics) {
		int hi = alb_head_at(&st->lay, top);

		if (hi >= 0) {
			TTF_Font *f = ui_face_at(26, true);
			char s[160];
			int w;

			head_text(st, hi, s, sizeof s);
			w = ui_text_width(f, s) + 32;
			ui_round_rect(r, &(SDL_Rect){ DS_ALBUM_SIDE - 8, DS_ALBUM_TOP + 4, w, 42 }, 21, ui_col(theme()->ground, 230));
			ui_text(r, f, s, DS_ALBUM_SIDE + 8, ui_cap_y(f, DS_ALBUM_TOP + 25), -1, UI_TEXT_SOFT);
		}
	}
	/* With no way to the server: only what was seen before shows */
	if (album_imm_pill(st)) {
		TTF_Font *f = ui_face_at(26, false);
		const char *s = album_imm_pill(st);
		int w = ui_text_width(f, s) + 32;

		ui_round_rect(r, &(SDL_Rect){ W - DS_ALBUM_SIDE + 8 - w, DS_ALBUM_TOP + 4, w, 42 }, 21, ui_col(theme()->ground, 230));
		ui_text(r, f, s, W - DS_ALBUM_SIDE - 8, ui_cap_y(f, DS_ALBUM_TOP + 25), 1, UI_TEXT_DIM);
	}
	/* The rail, as the Grid view's */
	if (st->lay.height > st->lay.view_h) {
		int x = W - DS_RAIL_INSET - DS_BAR, h = st->lay.view_h - 16, mh = h * st->lay.view_h / st->lay.height, my;

		if (mh < DS_RAIL_MIN) mh = DS_RAIL_MIN;
		my = DS_ALBUM_TOP + 8 + (int)((long)(h - mh) * top / (st->lay.height - st->lay.view_h));
		ui_round_rect(r, &(SDL_Rect){ x, DS_ALBUM_TOP + 8, DS_BAR, h }, DS_BAR / 2, ui_col(theme()->track, 255));
		ui_round_rect(r, &(SDL_Rect){ x, my, DS_BAR, mh }, DS_BAR / 2, ui_col(theme()->accent_ink, 255));
	}

	/* The line about what is in focus: its name, and at the right its facts */
	{
		TTF_Font *title = page_font(PAGE_GAME_TITLE), *meta = page_font(PAGE_META);
		int x = DS_ALBUM_SIDE, right = W - DS_ALBUM_SIDE, room, fw;
		bool fav = false;

		if (st->words_for != st->cur) {
			if (pics) {
				album_words(st, album_at(st, st->cur), st->name, sizeof st->name, st->facts, sizeof st->facts);
			} else {
				const alb_album *al = &st->al[st->cur];

				snprintf(st->name, sizeof st->name, "%s", st->al_name[st->cur]);
				st->facts[0] = '\0';
				if (al->kind == ALB_A_VIDEOS) snprintf(st->facts, sizeof st->facts, TN(S_ALBUM_VIDEO_COUNT, al->count), al->count);
				else if (al->count >= 0) snprintf(st->facts, sizeof st->facts, TN(S_ALBUM_COUNT, al->count), al->count);
			}
			st->words_for = st->cur;
			st->name_at = now;
		}
		if (pics) fav = album_at(st, st->cur)->fav && !st->list_del;
		fw = ui_text_width(meta, st->facts);
		ui_text(r, meta, st->facts, right, ui_cap_y(meta, info), 1, UI_TEXT_DIM);
		if (fav) {
			float hr = ui_cap_height(title) * .55f;

			draw_heart(r, (float)x + hr, (float)info, hr, ui_col(theme()->favorite, 255));
			x += (int)lroundf(hr * 2) + 16;
		}
		room = right - fw - 36 - x;
		if (ui_text_width(title, st->name) > room) ui_text_marquee(r, title, st->name, x, ui_cap_y(title, info), room, now - st->name_at, UI_TEXT);
		else ui_text(r, title, st->name, x, ui_cap_y(title, info), -1, UI_TEXT);
	}

	hints[nf++] = (key_hint){ "B", T(st->open >= 0 ? S_GAMES_BACK : S_GAMES_SYSTEMS) };
	if (pics) {
		const char *del = abk_name(st->keys.key[ABK_DELETE]), *fav = abk_name(st->keys.key[ABK_FAV]);

		/* The server's photos are looked at, and nothing else */
		if (!st->list_imm) hints[nf++] = (key_hint){ del, T(st->list_del ? S_ALBUM_FOREVER : S_GAMEMENU_DELETE_YES) };
		if (!st->list_imm) hints[nf++] = (key_hint){ fav, T(st->list_del ? S_ALBUM_RESTORE : album_at(st, st->cur)->fav ? S_ALBUM_UNFAVORITE : S_ALBUM_FAVORITE) };
		/* Recently Deleted's words are long, and its pictures few */
		if (!st->list_del) {
			snprintf(zoom, sizeof zoom, "%s/%s", abk_name(st->keys.key[ABK_OUT]), abk_name(st->keys.key[ABK_IN]));
			hints[nf++] = (key_hint){ zoom, T(S_ALBUM_ZOOM) };
		}
		hints[nf++] = (key_hint){ "A", T(S_GAMES_VIEW) };
	} else {
		hints[nf++] = (key_hint){ "A", T(S_GAMES_OPEN) };
	}
	keyhints_draw(r, hints, nf, DS_ALBUM_SIDE, W - DS_ALBUM_SIDE, foot, KEYHINTS_SPREAD, true, 255);
	ds_pop_draw(r, plat_now_ms());
}

#ifdef ZYPEROS_DESK
/* tools/desk's `state`: "Album Library", "Album Albums" or "Album <the
 * album that is open>", the focused place, and the picture's path or the
 * album's name ("" with nothing in sight): tools/album-walk-check.py */
static void album_desk_note(const album_state *st)
{
	char screen[192];

	snprintf(screen, sizeof screen, "Album %s", st->open >= 0 ? st->al_name[st->open]
	         : st->tab == ALBUM_TAB_LIBRARY ? "Library" : st->tab == ALBUM_TAB_IMMICH ? "Immich" : "Albums");
	desk_note_focus(screen, st->lay.n ? st->cur : -1,
	                !st->lay.n ? "" : pictures(st) ? album_at(st, st->cur)->path : st->al_name[st->cur]);
}
#endif

static void album_base(app *a, void *ctx)
{
	(void)a;
	album_draw(ctx);
}

void album_draw_page(album_state *st)
{
	album_draw(st);
}

SDL_Rect album_cell_on_screen(const album_state *st, int i)
{
	const alb_cell *c;

	if (i < 0 || i >= st->lay.n) return (SDL_Rect){ ZYPEROS_SCREEN_W / 2, ZYPEROS_SCREEN_H / 2, 0, 0 };
	c = &st->lay.cell[i];
	return (SDL_Rect){ c->x, c->y + DS_ALBUM_TOP - st->top_to, c->w, c->h };
}

void album_focus(album_state *st, int to)
{
	if (to < 0 || to >= st->lay.n) return;
	st->cur = to;
	st->top_from = st->top_to = alb_aim(&st->lay, to, st->top_to);
	st->top_at = 0;
	st->words_for = -1;
	ring_rest(st);
	textures(st, st->top_to);
}

void album_tile_draw(album_state *st, int i, const SDL_Rect *dst)
{
	if (i >= 0 && i < st->ntex && st->tex[i].t) draw_cut(st->a->r, &st->tex[i], dst);
	else ui_round_rect(st->a->r, dst, TILE_RADIUS, st->list_imm ? album_imm_color(st, i) : ui_col(theme()->raised, 255));
}

/* ---- Album's menu ------------------------------------------------------- */

static const str_id ZOOM[ALB_ZOOMS] = { S_ALBUM_ZOOM_DAYS, S_ALBUM_ZOOM_RECENT, S_ALBUM_ZOOM_MONTHS, S_ALBUM_ZOOM_YEARS };

/* Immich's last, and only where there is one */
enum { MENU_SHOW, MENU_SORT, MENU_ZOOM, MENU_KEYS, MENU_IMMICH, MENU_ROWS };

/* The rows' choices, by place, for the runner's list (menu.h) */
static struct { menu_choice c[MENU_ROWS]; const char *sort[2], *zoom[ALB_ZOOMS]; } g_menu;

static int menu_build(void *ctx, menu_row *rows, int max, const char **heading)
{
	album_state *st = ctx;

	(void)max;
	*heading = T(S_ALBUM_NAME);
	g_menu.sort[0] = T(S_ALBUM_NEWEST);
	g_menu.sort[1] = T(S_ALBUM_OLDEST);
	for (int z = 0; z < ALB_ZOOMS; z++) g_menu.zoom[z] = T(ZOOM[z]);
	g_menu.c[MENU_SORT] = (menu_choice){ .n = 2, .cur = st->oldest, .labels = g_menu.sort };
	g_menu.c[MENU_ZOOM] = (menu_choice){ .n = ALB_ZOOMS, .cur = (unsigned char)st->zoom, .labels = g_menu.zoom };
	rows[MENU_SHOW] = (menu_row){ T(S_ALBUM_SHOW), "", pictures(st) && st->nlist > 0 && !st->list_del };
	rows[MENU_SORT] = (menu_row){ T(S_SYSMENU_SORT_BY), g_menu.sort[st->oldest], true };
	rows[MENU_ZOOM] = (menu_row){ T(S_ALBUM_ZOOM), g_menu.zoom[st->zoom], true };
	rows[MENU_KEYS] = (menu_row){ T(S_ALBUM_SHORTCUTS), "", true };
	if (!immichd_on()) return MENU_IMMICH;
	rows[MENU_IMMICH] = (menu_row){ "Immich", immich_row_value(), true };
	return MENU_ROWS;
}

/* Immich's settings were open: what shows of it can be other, or nothing */
static void imm_changed(album_state *st)
{
	album_imm_close(st);
	if (st->tab != ALBUM_TAB_IMMICH) return;
	st->open = -1;
	if (album_tabs() <= ALBUM_TAB_IMMICH) st->tab = ALBUM_TAB_LIBRARY;
	albums_build(st);
	list_build(st, 0, 0);
}

static menu_result menu_key(app *a, void *ctx, in_button key, int sel)
{
	album_state *st = ctx;
	bool side = key == IN_LEFT || key == IN_RIGHT;

	if (!side && key != IN_ACCEPT) return MENU_STAY;
	switch (sel) {
	case MENU_SHOW:
		/* It has the whole screen: started once the menu is gone */
		if (side || !pictures(st) || !st->nlist || st->list_del) return MENU_STAY;
		st->show_asked = true;
		return MENU_DONE;
	case MENU_SORT:
		st->oldest = !st->oldest;
		db_set_int(db_dev(), ALBUM_OLDEST_KEY, st->oldest);
		/* The other end of the stream, on its first picture */
		st->keep_cur[ALBUM_TAB_LIBRARY] = st->keep_top[ALBUM_TAB_LIBRARY] = 0;
		if (pictures(st)) list_build(st, 0, 0);
		return MENU_CHANGED;
	case MENU_ZOOM: {
		int z = st->zoom + (key == IN_LEFT ? -1 : 1);

		if (z < 0 || z >= ALB_ZOOMS) return MENU_STAY;
		zoom_to(st, z);
		return MENU_CHANGED;
	}
	case MENU_KEYS:
		if (side) return MENU_STAY;
		album_keys_screen(a, &st->keys);
		return MENU_CHANGED;
	case MENU_IMMICH:
		if (side) return MENU_STAY;
		immich_row_open(a);
		imm_changed(st);
		return MENU_CHANGED;
	default:
		return MENU_STAY;
	}
}

static menu_style page_menu(app *a)
{
	return (menu_style){ .accent = MENU_ZYPEROS, .fixed_w = menu_std_width(a), .choices = g_menu.c };
}

/* ---- the keys ----------------------------------------------------------- */

static void said_failed(album_state *st)
{
	uisound_play(DS_SOUND_DENY);
	result_message(st->a, T(S_ALBUM_NAME), T(S_ALBUM_NOT_MOVED));
}

bool album_do_delete(album_state *st, int at)
{
	if (!alb_delete(db_lib(), P_CARD, album_at(st, at), album_now() / 86400)) { said_failed(st); return false; }
	uisound_play(DS_SOUND_ACCEPT);
	ds_pop_say(-1, T(S_ALBUM_MOVED), plat_now_ms());
	album_left(st, at, true);
	immichd_look();
	return true;
}

bool album_do_restore(album_state *st, int at)
{
	if (!alb_restore(P_CARD, album_at(st, at))) { said_failed(st); return false; }
	uisound_play(DS_SOUND_ACCEPT);
	ds_pop_say(-1, T(S_ALBUM_RESTORED), plat_now_ms());
	album_came_back(st, at);
	immichd_look();
	return true;
}

bool album_do_forever(album_state *st, int at)
{
	app *a = st->a;

	uisound_play(DS_SOUND_ACCEPT);
	if (!confirm_ask(a, CQ_ALBUM_FOREVER, T(S_ALBUM_FOREVER_ASK)) || !a->running) return false;
	if (!alb_forever(P_CARD, album_at(st, at))) { said_failed(st); return false; }
	album_left(st, at, true);
	return true;
}

bool album_do_fav(album_state *st, int at)
{
	alb_item *it = album_at(st, at);

	if (st->list_del || !alb_fav_set(db_lib(), it, !it->fav)) { uisound_play(DS_SOUND_DENY); return false; }
	uisound_play(DS_SOUND_ACCEPT);
	/* In Favorites, one that is no favorite any more leaves the album */
	if (st->open >= 0 && st->al[st->open].kind == ALB_A_FAV) album_left(st, at, false);
	else st->nal = alb_albums(st->it, st->n, st->del, st->ndel, st->al, ALBUM_ALBUMS);
	return true;
}

/* Use as Cover (Board 21): the picture copied in as the game's cover, as
 * the Cover and Video page's own choice is (mf_file_use), the cover there
 * was kept as Before; no source's, so it has no record of one */
bool album_do_cover(album_state *st, int at, int shelf, int game)
{
	app *a = st->a;
	const system_cfg *s = &a->sys.systems[shelf];
	const game_entry *g = &sys_games_c(&a->view[shelf])->items[game];
	art_source as = { .src = AS_NONE, .kind = AK_SHOT };
	char from[1536], dest[1536], said[320];

	album_path(album_at(st, at), from, sizeof from);
	if (!mf_file_use(game_roms_root(s, g), game_folder(s, g), g->name, from, &as, dest, (int)sizeof dest)) {
		result_message(a, T(S_ALBUM_NAME), T(S_ALBUM_NO_COVER));
		return false;
	}
	art_shrink(dest);
	st->covers_changed = true;
	snprintf(said, sizeof said, T(S_ALBUM_COVER_NOW), g->title);
	ds_pop_say(-1, said, plat_now_ms());
	return true;
}

static void turn_tab(album_state *st, int d)
{
	unsigned now = anim_now();

	st->keep_cur[st->tab] = st->cur;
	st->keep_top[st->tab] = (int)lroundf(top_now(st, now));
	st->tab = (st->tab + d + album_tabs()) % album_tabs();
	if (st->tab != ALBUM_TAB_LIBRARY) albums_build(st);
	list_build(st, st->keep_cur[st->tab], st->keep_top[st->tab]);
}

/* A press on a picture. False when the page is to close. */
static bool picture_keys(album_state *st)
{
	app *a = st->a;

	if (a->in.pressed[IN_ACCEPT]) {
		int to;

		uisound_play(DS_SOUND_ACCEPT);
		to = album_view(st, st->cur, album_cell_on_screen(st, st->cur));
		if (to == ALBUM_VIEW_PLAY) return false;
		if (to >= 0) album_focus(st, to);
		plat_input_flush();
		memset(&a->in, 0, sizeof a->in);
	} else if (st->list_imm && (a->in.pressed[st->keys.key[ABK_FAV]] || a->in.pressed[st->keys.key[ABK_DELETE]])) {
		uisound_play(DS_SOUND_DENY);
	} else if (a->in.pressed[st->keys.key[ABK_FAV]]) {
		if (st->list_del) album_do_restore(st, st->cur);
		else album_do_fav(st, st->cur);
	} else if (a->in.pressed[st->keys.key[ABK_DELETE]]) {
		if (st->list_del) album_do_forever(st, st->cur);
		else album_do_delete(st, st->cur);
	}
	return true;
}

/* This pass's keys; false when the page closes */
static bool album_keys(album_state *st)
{
	app *a = st->a;
	in_button b = in_repeat(&a->in, IN_LEFT) ? IN_LEFT : in_repeat(&a->in, IN_RIGHT) ? IN_RIGHT :
	              in_repeat(&a->in, IN_UP) ? IN_UP : in_repeat(&a->in, IN_DOWN) ? IN_DOWN : IN_NONE;
	const in_button prev = st->keys.key[ABK_PREV], next = st->keys.key[ABK_NEXT], out = st->keys.key[ABK_OUT], in = st->keys.key[ABK_IN];

	/* While the card is read there is nothing to do but leave */
	if (st->rd) {
		if (a->in.pressed[IN_BACK]) uisound_play(DS_SOUND_BACK);
		return !a->in.pressed[IN_BACK];
	}
	if (a->in.pressed[IN_MENU]) {
		menu_style ms = page_menu(a);

		uisound_play(DS_SOUND_ACCEPT);
		menu_run(a, &ms, menu_build, menu_key, st);
		if (st->show_asked && a->running) album_focus(st, album_show(st, st->cur));
		st->show_asked = false;
		return a->running;
	}
	if (a->in.pressed[IN_BACK]) {
		uisound_play(DS_SOUND_BACK);
		if (st->open < 0) return false;
		st->open = -1;
		list_build(st, st->keep_cur[st->tab], st->keep_top[st->tab]);
		return true;
	}
	if (st->open < 0 && (a->in.pressed[prev] || a->in.pressed[next])) {
		step_sound(a, a->in.pressed[prev] ? IN_L1 : IN_R1, 0, 1);
		turn_tab(st, a->in.pressed[prev] ? -1 : 1);
		return true;
	}
	if (!st->lay.n) return true;
	if (a->in.pressed[out] || a->in.pressed[in]) {
		int z = st->zoom + (a->in.pressed[out] ? 1 : -1);

		if (!pictures(st) || z < 0 || z >= ALB_ZOOMS) {
			uisound_play(DS_SOUND_EDGE);
		} else {
			step_sound(a, a->in.pressed[out] ? IN_L1 : IN_R1, 0, 1);
			zoom_to(st, z);
			fprintf(stderr, "album: zoom %d\n", z);
		}
		return true;
	}
	if (b != IN_NONE) {
		int to = alb_move(&st->lay, st->cur, b == IN_LEFT ? -1 : b == IN_RIGHT ? 1 : 0, b == IN_UP ? -1 : b == IN_DOWN ? 1 : 0);

		/* An end: heard on the press, never again while it is held */
		if (to < 0) {
			if (a->in.pressed[b]) uisound_play(DS_SOUND_EDGE);
		} else {
			step_sound(a, b, st->cur, to);
			focus_to(st, to);
		}
		return true;
	}
	if (pictures(st)) {
		return picture_keys(st);
	} else if (a->in.pressed[IN_ACCEPT]) {
		uisound_play(DS_SOUND_ACCEPT);
		st->keep_cur[st->tab] = st->cur;
		st->keep_top[st->tab] = st->top_to;
		st->open = st->cur;
		if (st->tab == ALBUM_TAB_IMMICH) album_imm_opened(st);
		list_build(st, 0, 0);
	}
	return true;
}

/* ---- the page ----------------------------------------------------------- */

/* The card's pictures are read: into the page */
static void card_in(album_state *st)
{
	model_take(st);
	list_build(st, 0, 0);
}

static void album_open(album_state *st, app *a, bool wait)
{
	memset(st, 0, sizeof *st);
	st->a = a;
	st->open = -1;
	st->win_last = -1;
	st->view_for = -1;
	st->play_shelf = st->play_game = -1;
	st->oldest = db_get_int(db_dev(), ALBUM_OLDEST_KEY, 0) != 0;
	st->zoom = db_get_int(db_dev(), ALBUM_ZOOM_KEY, ALB_ZOOM_SHIPS);
	if (st->zoom < 0 || st->zoom >= ALB_ZOOMS) st->zoom = ALB_ZOOM_SHIPS;
	album_keys_load(&st->keys);
	st->rd = album_read_start(a);
	st->rd_at = anim_now();
	list_build(st, 0, 0);
	/* A shot is of the page with its pictures, however long they take */
	if (st->rd && album_read_done(st->rd, wait ? SDL_MUTEX_MAXWAIT : READ_WAIT)) card_in(st);
}

static void album_close(album_state *st)
{
	album_imm_close(st);
	tex_free(st);
	alb_lay_free(&st->lay);
	free(st->list);
	model_free(st);
}

void album_screen(app *a)
{
	album_state *st = calloc(1, sizeof *st);
	unsigned opened = plat_now_ms();
	bool drawn = false;
	int base;

	if (!st) return;
	album_open(st, a, false);
	/* Album opened: what waits for Immich goes (nothing with none) */
	immichd_look();
	g_page = st;
	base = panel_base();
	g_base_page = album_base;
	g_base_ctx = st;
	while (!want_quit && a->running) {
		plat_input_poll(&a->in);
		mp4_poll();
		aout_apply(false);
		if (a->in.quit_requested) { a->running = false; break; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) { power_off(a); break; }
		if (a->in.pressed[IN_SELECT]) mp4_open(a, NULL, NULL);
		levels_keys(&a->in, BOOST_HIDE);
		if (st->rd && album_read_done(st->rd, 0)) card_in(st);
		if (!album_keys(st)) break;
		if (g_menu_closing) break;

		texload_deliver(theme_index(), album_got, st);
		imm_pass(st);
		tick_tint(a);
		tick_theme(a);
		album_draw(st);
#ifdef ZYPEROS_DESK
		album_desk_note(st);
#endif
		panel_leave_draw(a, 0);
		plat_draw_osd(a->r);
		plat_present();
		if (!drawn) {
			drawn = true;
			fprintf(stderr, "album: first frame %u ms\n", (unsigned)plat_now_ms() - opened);
		}
		ui_frame_rest(16);
	}
	mm_close(base, anim_now(), 0, g_menu_closing);
	g_base_page = NULL;
	g_base_ctx = NULL;
	{
		int shelf = st->play_shelf, game = st->play_game;
		bool covers = st->covers_changed, known = !st->rd;
		int n = st->n, ndel = st->ndel;

		if (st->rd) album_read_drop(st->rd);
		st->rd = NULL;
		g_page = NULL;
		album_close(st);
		free(st);
		/* The shelves' cards were made from the covers there were */
		if (covers) {
			free_all_textures(a);
			snapshelf_media_changed();
		}
		/* The home's group with what the page knows of the card, which is
		 * not read for it again */
		if (known && a->running) {
			shelf_album_counted(n, ndel);
			refresh_shots_shelf(a);
		}
		/* Play Game: the game's shelf, on it, and its start, as a pick from
		 * anywhere else is (pick_launch) */
		if (shelf >= 0 && a->running) {
			g_pick.shelf = shelf;
			g_pick.game = game;
			g_pick.hold_ms = 0;
			pick_launch(a);
		}
	}
}

/* ---- a shot ------------------------------------------------------------- */

const char *shot_album;

void album_shot(app *a)
{
	static album_state st;
	static bool made;
	const char *name = shot_album;

	if (!made) {
		made = true;
		album_open(&st, a, true);
		/* What the page read, for the checks that run a shot of it */
		fprintf(stderr, "album: %d pictures, first [%s] second [%s]\n", st.n, st.n > 0 ? st.it[0].path : "",
		        st.n > 1 ? st.it[1].path : "");
		/* delete-now: X on the first picture, as the page does it */
		if (!strcmp(name, "delete-now") && st.n > 0) {
			char was[256];

			snprintf(was, sizeof was, "%s", st.it[0].path);
			if (alb_delete(db_lib(), P_CARD, &st.it[0], album_now() / 86400)) fprintf(stderr, "album: deleted [%s]\n", was);
			album_left(&st, 0, true);
		}
		if (shot_immich && !strncmp(shot_immich, "tab-", 4)) {
			/* --immich tab-...: with --album, the tab, an album of it, or the viewer */
			if (strncmp(shot_immich, "tab-library", 11)) {
				album_imm_shot(&st, shot_immich);
				st.tab = ALBUM_TAB_IMMICH;
				albums_build(&st);
				if (strcmp(name, "immich")) st.open = strstr(shot_immich, "album") ? 2 : 0;
				list_build(&st, 0, 0);
			}
		} else if (!strcmp(name, "albums")) {
			st.tab = ALBUM_TAB_ALBUMS;
			list_build(&st, 0, 0);
		} else if (!strcmp(name, "open") || !strcmp(name, "videos")) {
			const alb_album_kind want = name[0] == 'v' ? ALB_A_VIDEOS : ALB_A_GAME;

			st.tab = ALBUM_TAB_ALBUMS;
			for (int i = 0; i < st.nal; i++)
				if (st.al[i].kind == want) { st.open = i; break; }
			list_build(&st, 0, 0);
		} else if (!strcmp(name, "deleted") || !strcmp(name, "deleted-empty") || !strcmp(name, "forever-ask")) {
			/* The newest picture deleted, for the album to have one */
			if (strcmp(name, "deleted-empty") && st.n > 0) {
				alb_delete(NULL, P_CARD, &st.it[0], album_now() / 86400 - 4);
				album_left(&st, 0, true);
			}
			st.tab = ALBUM_TAB_ALBUMS;
			st.open = st.nal - 1;
			list_build(&st, 0, 0);
		} else if (!strcmp(name, "empty")) {
			st.tab = ALBUM_TAB_ALBUMS;
			st.open = 0;                  /* Favorites, with none */
			list_build(&st, 0, 0);
		} else if (!strncmp(name, "zoom-", 5)) {
			/* The Library at each of its zooms */
			zoom_to(&st, atoi(name + 5) % ALB_ZOOMS);
			st.zoom_at = 0;
		} else if (!strcmp(name, "reading")) {
			/* Before the card is read, long enough for its line */
			model_free(&st);
			list_build(&st, 0, 0);
			st.rd = album_read_start(a);
			st.rd_at = anim_now() - READ_SAID;
		} else if (!strcmp(name, "library-scrolled")) {
			list_build(&st, st.lay.n - 1, 0);
		} else if (!strcmp(name, "sheet-deleted")) {
			if (st.n > 0) {
				alb_delete(NULL, P_CARD, &st.it[0], album_now() / 86400 - 4);
				album_left(&st, 0, true);
			}
			st.tab = ALBUM_TAB_ALBUMS;
			st.open = st.nal - 1;
			list_build(&st, 0, 0);
		}
	}
	if (!strncmp(name, "slideshow", 9)) {
		album_show_shot(&st, !strcmp(name, "slideshow-fade"));
		return;
	}
	if (!strncmp(name, "viewer", 6) || !strncmp(name, "sheet", 5)) {
		album_view_shot(&st, name);
		return;
	}
	album_draw(&st);
	if (!strcmp(name, "menu")) {
		/* MENU on the page: its rows, over the Library */
		menu_row rows[MENU_ROWS];
		const char *heading;
		int n = menu_build(&st, rows, MENU_ROWS, &heading);
		menu_style ms = page_menu(a);

		menu_draw_styled(a, &ms, heading, rows, n, MENU_ZOOM);
	} else if (!strcmp(name, "shortcuts") || !strcmp(name, "shortcut-wait")) {
		album_keys_shot(a, !strcmp(name, "shortcut-wait"));
	} else if (!strcmp(name, "forever-ask")) {
		/* X in Recently Deleted: the one question Album asks */
		confirm_preview(a, CQ_ALBUM_FOREVER, T(S_ALBUM_FOREVER_ASK));
	}
}
