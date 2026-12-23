/* SPDX-License-Identifier: GPL-3.0-only */
/* Album's Immich tab. See src/album_immich.h. */
#include "album_immich.h"

#include "ds/layout.h"
#include "ds/pop.h"
#include "i18n.h"
#include "immich_screen.h"
#include "immichcache.h"
#include "immichd.h"
#include "immichpics.h"
#include "panel.h"
#include "platform.h"
#include "shotname.h"
#include "syncfile.h"
#include "theme.h"
#include "ui.h"
#include "uisound.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* The next page is asked for this many photos before the last one here */
#define NEAR_END 120
/* An item is made from its record as it is asked for: this many at once */
#define RING 8

struct album_immich {
	bool open;
	/* The albums as they are in st->al: each's cover */
	uint8_t cover[ALBUM_ALBUMS][16];
	bool has_cover[ALBUM_ALBUMS];
	unsigned gen;
	/* The list: what it is of, and its photos so far */
	bool begun, oldest;
	bool another;                    /* ...and has taken it */
	bool fresh;                      /* asked for again: what comes takes the place of what there is */
	imm_list kind;
	char album[IMM_ID_MAX];
	imm_photo *p;
	int n, cap;
	imp_state state;
	bool more;
	int total;                       /* the album's own count, -1 not known */
	/* The newest of all, and the newest favorite: the covers of the two
	 * albums that are no album of the server's */
	uint8_t first[2][16];
	bool has_first[2];
	bool was_offline;
	uint8_t want[IMP_WANT][16];
	int nwant;
	bool shot;
};

static alb_item g_ring[RING];
static unsigned g_ring_at;

int album_tabs(void)
{
	return immichd_on() && immichd_shows() != IMMICHD_NONE ? ALBUM_TABS : ALBUM_TAB_IMMICH;
}

static struct album_immich *im_of(album_state *st)
{
	if (!st->im && (st->im = calloc(1, sizeof *st->im))) st->im->total = -1;
	return st->im;
}

/* ---- the albums ------------------------------------------------------------ */

static void album_put_in(album_state *st, const char *what, const char *name, int count, const uint8_t *cover)
{
	alb_album *al;
	int i = st->nal;

	if (i >= ALBUM_ALBUMS) return;
	al = &st->al[st->nal++];
	memset(al, 0, sizeof *al);
	al->kind = ALB_A_IMMICH;
	al->owner = -1;
	al->first = -1;
	al->count = count;
	snprintf(al->game, sizeof al->game, "%s", what);
	snprintf(st->al_name[i], sizeof st->al_name[i], "%s", name);
	st->im->has_cover[i] = cover != NULL;
	if (cover) memcpy(st->im->cover[i], cover, 16);
}

void album_imm_albums(album_state *st)
{
	static imm_album a[ALBUM_ALBUMS];
	struct album_immich *im = im_of(st);
	int n;

	st->nal = 0;
	if (!im) return;
	if (!im->open) {
		im->open = true;
		if (!im->shot) imp_open();
	}
	if (im->shot) {
		n = immichd_albums(a, ALBUM_ALBUMS);
		im->state = IMP_HERE;
	} else {
		imp_albums(a, ALBUM_ALBUMS - 2, &n, &im->gen);
	}
	if (immichd_shows() == IMMICHD_ALL) {
		album_put_in(st, "all", T(S_IMMICH_ALL_ALBUM), -1, im->has_first[0] ? im->first[0] : NULL);
		album_put_in(st, "favorites", T(S_LIBRARY_FAVORITES), -1, im->has_first[1] ? im->first[1] : NULL);
		/* All Photos' first page, before it is opened: its newest is the
		 * cover, and it opens at once */
		if (!im->begun && !im->shot) {
			im->begun = true;
			im->kind = IMM_L_ALL;
			im->oldest = st->oldest;
			im->state = IMP_LOADING;
			imp_list(IMM_L_ALL, NULL, st->oldest);
		}
	}
	for (int i = 0; i < n; i++) {
		uint8_t id[16];

		album_put_in(st, a[i].id, a[i].name, a[i].count, imm_id_pack(a[i].cover, id) ? id : NULL);
	}
}

bool album_imm_waits(const album_state *st)
{
	static imm_album one[1];
	unsigned gen;
	int n;

	if (!st->im || st->im->shot) return false;
	if (st->open >= 0) return st->im->state == IMP_LOADING;
	return imp_albums(one, 1, &n, &gen) == IMP_LOADING;
}

/* ---- a list ------------------------------------------------------------------ */

static void list_kind(const album_state *st, imm_list *kind, const char **album)
{
	const char *what = st->al[st->open].game;

	*kind = !strcmp(what, "all") ? IMM_L_ALL : !strcmp(what, "favorites") ? IMM_L_FAV : IMM_L_ALBUM;
	*album = *kind == IMM_L_ALBUM ? what : "";
}

/* The list there is, kept for a time with no network */
static void list_keep(struct album_immich *im)
{
	if (im->begun && !im->shot && im->state == IMP_HERE && !im->oldest) imp_keep(im->kind, im->album, im->p, im->n);
}

void album_imm_opened(album_state *st)
{
	struct album_immich *im = st->im;

	/* The player asks: what had no answer is asked again, once */
	if (!im || im->shot || im->state == IMP_HERE || im->state == IMP_LOADING) return;
	im->begun = false;
	imp_again();
}

int album_imm_begin(album_state *st)
{
	struct album_immich *im = im_of(st);
	imm_list kind;
	const char *album;

	if (!im) return 0;
	list_kind(st, &kind, &album);
	im->total = st->al[st->open].count;
	if (im->shot) return im->n;
	if (im->begun && im->kind == kind && !strcmp(im->album, album) && im->oldest == st->oldest) return im->n;
	/* The same list asked for again: the photos there are stay in sight,
	 * and under the viewer, until the first page of it is here */
	if (im->n && im->kind == kind && !strcmp(im->album, album) && im->oldest == st->oldest) {
		im->begun = im->fresh = true;
		im->more = false;
		imp_list(kind, album, st->oldest);
		return im->n;
	}
	list_keep(im);
	im->fresh = false;
	im->begun = true;
	im->kind = kind;
	snprintf(im->album, sizeof im->album, "%s", album);
	im->oldest = st->oldest;
	im->n = 0;
	im->more = false;
	im->state = IMP_LOADING;
	imp_list(kind, album, st->oldest);
	return 0;
}

bool album_imm_headed(const album_state *st)
{
	return st->open >= 0 && !strcmp(st->al[st->open].game, "all");
}

void album_imm_keys(const album_state *st, long *key, long now)
{
	const struct album_immich *im = st->im;

	for (int i = 0; i < im->n; i++) {
		alb_head h;

		alb_head_of((long)im->p[i].when, now, album_group(st), &h);
		key[i] = h.key;
		/* The server's order is by the moment, and a heading by the clock
		 * where each was taken: one out of place stays with the last */
		if (i && (st->oldest ? key[i] < key[i - 1] : key[i] > key[i - 1])) key[i] = key[i - 1];
	}
}

alb_item *album_imm_item(const album_state *st, int i)
{
	alb_item *it = &g_ring[g_ring_at++ % RING];
	char id[IMM_ID_MAX];

	memset(it, 0, sizeof *it);
	it->owner = -1;
	it->kind = ALB_PIC;
	if (!st->im || i < 0 || i >= st->im->n) return it;
	imm_id_text(st->im->p[i].id, id);
	snprintf(it->path, sizeof it->path, "immich/%s", id);
	it->when = (long)st->im->p[i].when;
	it->fav = (st->im->p[i].flags & IMM_FAV) != 0;
	return it;
}

int album_imm_ms(const album_state *st, int i)
{
	const imm_photo *p = st->im && i >= 0 && i < st->im->n ? &st->im->p[i] : NULL;

	return !p || !(p->flags & IMM_VIDEO) ? 0 : p->ms > 0 ? p->ms : 1;
}

/* The newest of all and the newest favorite, of the photos from place `i` */
static void covers_take(struct album_immich *im, int i)
{
	if (im->oldest) return;
	if (im->kind == IMM_L_ALL && i == 0 && im->n) {
		memcpy(im->first[0], im->p[0].id, 16);
		im->has_first[0] = true;
	}
	for (; i < im->n && !im->has_first[1] && im->kind != IMM_L_ALBUM; i++)
		if (im->p[i].flags & IMM_FAV) {
			memcpy(im->first[1], im->p[i].id, 16);
			im->has_first[1] = true;
		}
}

/* What came, put after what there is. True for something. */
static bool list_take(struct album_immich *im)
{
	static imm_photo first[IMP_PAGE];
	bool any = false;

	if (im->fresh) {
		int n = imp_take(first, IMP_PAGE);
		imp_state s = imp_list_state(&im->more);

		if (n <= 0 && s == IMP_LOADING) return false;
		im->fresh = false;
		/* No answer after all: what there is stays */
		if (n <= 0 && s != IMP_HERE) return false;
		im->n = 0;
		any = im->another = true;
		if (n > 0 && im->cap >= n) {
			memcpy(im->p, first, (size_t)n * sizeof *first);
			im->n = n;
			covers_take(im, 0);
		}
	}
	for (;;) {
		int n;

		if (im->cap - im->n < IMP_PAGE) {
			int cap = im->cap ? im->cap * 2 : IMP_PAGE * 2;
			imm_photo *p = realloc(im->p, (size_t)cap * sizeof *p);

			if (!p) return any;
			im->p = p;
			im->cap = cap;
		}
		if ((n = imp_take(im->p + im->n, im->cap - im->n)) <= 0) return any;
		im->n += n;
		covers_take(im, im->n - n);
		any = true;
	}
}

bool album_imm_another(album_state *st)
{
	bool a = st->im && st->im->another;

	if (a) st->im->another = false;
	return a;
}

bool album_imm_pass(album_state *st)
{
	static imm_album one[1];
	struct album_immich *im = st->im;
	bool off, news = false;
	imp_state was;
	unsigned gen;
	int n;

	if (!im || !im->open || im->shot) return false;
	off = imp_offline();
	/* A network again: what had no answer is asked once more */
	if (im->was_offline && !off) {
		imp_again();
		if (im->state == IMP_SAVED || im->state == IMP_NOTHING) im->begun = false;
	}
	/* Down with a network there: asked again as the player opens something */
	im->was_offline = off && !immichd_network();
	was = im->state;
	if (im->begun) {
		news = list_take(im);
		if (!im->fresh) im->state = imp_list_state(&im->more);
		if (im->more && st->tab == ALBUM_TAB_IMMICH && st->open >= 0 && st->cur > im->n - NEAR_END) imp_more();
	}
	imp_albums(one, 1, &n, &gen);
	if (st->tab != ALBUM_TAB_IMMICH) return false;
	if (st->open < 0) return gen != im->gen || news || !im->begun;
	return news || was != im->state || !im->begun;
}

void album_imm_close(album_state *st)
{
	struct album_immich *im = st->im;

	if (!im) return;
	if (im->open && !im->shot) {
		list_keep(im);
		imp_close();
	}
	free(im->p);
	free(im);
	st->im = NULL;
}

/* ---- the pictures ---------------------------------------------------------------- */

static const uint8_t *cell_id(const album_state *st, int i)
{
	const struct album_immich *im = st->im;

	if (!im || i < 0) return NULL;
	if (st->open >= 0) return i < im->n ? im->p[i].id : NULL;
	return i < st->nal && im->has_cover[i] ? im->cover[i] : NULL;
}

bool album_imm_tile(album_state *st, int i, char *path, size_t n)
{
	const uint8_t *id = cell_id(st, i);

	if (!id || !st->im) return false;
	if (imc_has(id, false)) {
		imc_seen(id);
		imc_path(id, false, path, n);
		return true;
	}
	if (st->im->nwant < IMP_WANT && !imp_none(id)) memcpy(st->im->want[st->im->nwant++], id, 16);
	return false;
}

void album_imm_asked(album_state *st)
{
	struct album_immich *im = st->im;

	if (!im) return;
	if (im->nwant && !im->shot && imc_ready() && !imp_offline() && !imp_full()) imp_want((const uint8_t (*)[16])im->want, im->nwant);
	im->nwant = 0;
}

SDL_Color album_imm_color(const album_state *st, int i)
{
	const struct album_immich *im = st->im;

	if (im && st->open >= 0 && i >= 0 && i < im->n) return (SDL_Color){ im->p[i].rgb[0], im->p[i].rgb[1], im->p[i].rgb[2], 255 };
	return ui_col(theme()->raised, 255);
}

bool album_imm_large(album_state *st, int i, char *path, size_t n)
{
	const uint8_t *id = cell_id(st, i);

	if (!id || st->im->shot) return false;
	if (imc_has(id, true)) {
		imc_seen(id);
		imc_path(id, true, path, n);
		return true;
	}
	if (!imp_none(id) && !imp_offline() && !imp_full()) imp_want_large(id);
	return false;
}

bool album_imm_show(album_state *st, int i, char *path, size_t n, bool *none)
{
	const uint8_t *id = cell_id(st, i);

	*none = !id || album_imm_ms(st, i) || imp_none(id);
	if (*none) return false;
	if (album_imm_large(st, i, path, n)) return true;
	/* With no way to the server, or no room for another, the small one that
	 * was kept */
	if (!imp_offline() && !imp_full() && !st->im->shot) return false;
	if (!imc_has(id, false)) { *none = true; return false; }
	imc_path(id, false, path, n);
	return true;
}

/* ---- words ------------------------------------------------------------------------- */

static void length_words(int ms, char *out, size_t n)
{
	int s = (ms + 500) / 1000;

	if (s >= 3600) snprintf(out, n, "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
	else snprintf(out, n, "%d:%02d", s / 60, s % 60);
}

void album_imm_words(const album_state *st, const alb_item *it, char *name, size_t nn, char *facts, size_t fn)
{
	const imm_photo *p = NULL;
	uint8_t id[16];
	alb_head h;
	char day[96];

	if (!st->im || !imm_id_pack(it->path + 7, id)) return;
	/* The one in focus, or near it */
	for (int d = 0; d < st->im->n && !p; d++) {
		for (int s = -1; s <= 1 && !p; s += 2) {
			int i = st->cur + s * d;

			if (i >= 0 && i < st->im->n && !memcmp(st->im->p[i].id, id, 16)) p = &st->im->p[i];
		}
	}
	/* Its day, always the whole of it: a photo can be of any year */
	alb_head_of(it->when, album_now(), ALB_G_DAYS, &h);
	if (h.kind == ALB_H_DAY || h.kind == ALB_H_WEEKDAY) snprintf(day, sizeof day, T(S_ALBUM_DAY_YEAR), T((str_id)(S_CLOCK_MONTH_JAN + h.mon - 1)), h.day, h.year);
	else snprintf(day, sizeof day, "%s", T(h.kind == ALB_H_TODAY ? S_ALBUM_TODAY : S_ALBUM_YESTERDAY));
	if (p && (p->flags & IMM_VIDEO) && p->ms > 0) {
		char len[24];

		length_words(p->ms, len, sizeof len);
		snprintf(facts, fn, "%s \xc2\xb7 %s", day, len);
	} else {
		snprintf(facts, fn, "%s", day);
	}
	snprintf(name, nn, "%s", p && p->name[0] ? p->name : "Immich");
}

void album_imm_count(const album_state *st, char *out, size_t n)
{
	const struct album_immich *im = st->im;

	if (im && im->total > st->nlist) snprintf(out, n, "%d", im->total);
	else snprintf(out, n, "%d%s", st->nlist, im && im->more ? "+" : "");
}

void album_imm_place(const album_state *st, int i, char *out, size_t n)
{
	const struct album_immich *im = st->im;

	if (im && im->more) {
		if (im->total > im->n) snprintf(out, n, "%d / %d", i + 1, im->total);
		else snprintf(out, n, "%d / %d+", i + 1, im->n);
		return;
	}
	snprintf(out, n, "%d / %d", i + 1, st->nlist);
}

const char *album_imm_nothing(const album_state *st)
{
	if (album_imm_waits(st)) return T(S_ALBUM_READING);
	if (imp_offline()) return T(S_IMMICH_NOTHING_SAVED);
	return T(st->open >= 0 ? S_ALBUM_EMPTY : S_IMMICH_PICK_NONE);
}

const char *album_imm_pill(const album_state *st)
{
	if (st->tab != ALBUM_TAB_IMMICH) return NULL;
	/* Why the tiles stay their colors */
	if (!imp_offline()) return imp_full() ? T(S_HOTKEYS_REC_FULL) : NULL;
	return T(immichd_network() ? S_IMMICH_SILENT : immichd_away() ? S_IMMICH_HOME_ONLY : S_IMMICH_SAVED_ONLY);
}

void album_imm_video_mark(SDL_Renderer *r, const SDL_Rect *q, int ms)
{
	TTF_Font *f = ui_face_at(24, false);
	char s[24] = "";
	int w;
	SDL_Rect p;

	/* A length the server did not say (ms is 1): the mark alone */
	if (ms > 1 && q->w >= 120) length_words(ms, s, sizeof s);
	w = 34 + (s[0] ? ui_text_width(f, s) + 8 : 0);
	p = (SDL_Rect){ q->x + q->w - 6 - w, q->y + q->h - 6 - 32, w, 32 };
	ui_round_rect(r, &p, 16, (SDL_Color){ 0, 0, 0, 168 });
	ui_glyph_draw(r, UI_GLYPH_PLAY, p.x + 18, p.y + 16, 24, (SDL_Color){ 255, 255, 255, 255 });
	if (s[0]) ui_text(r, f, s, p.x + 32, ui_cap_y(f, p.y + 16), -1, (SDL_Color){ 255, 255, 255, 255 });
}

/* ---- Save to Handheld ------------------------------------------------------------------ */

static bool copy_new(const char *from, const char *to, long when)
{
	int in = open(from, O_RDONLY | O_CLOEXEC), out = in >= 0 ? open(to, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0644) : -1;
	int y, mo, d, h, mi, s;
	struct timespec ts[2];
	struct tm tm;
	char b[32768];
	ssize_t r = -1;
	bool ok = false;

	if (out >= 0) {
		while ((r = read(in, b, sizeof b)) > 0)
			if (write(out, b, (size_t)r) != r) break;
		ok = r == 0 && fsync(out) == 0;
		/* The Library shows a file of Pictures/ at its own time: the photo's */
		memset(&tm, 0, sizeof tm);
		shot_parts(when, &y, &mo, &d, &h, &mi, &s);
		tm = (struct tm){ .tm_year = y - 1900, .tm_mon = mo - 1, .tm_mday = d, .tm_hour = h, .tm_min = mi, .tm_sec = s, .tm_isdst = -1 };
		ts[0].tv_sec = ts[1].tv_sec = mktime(&tm);
		ts[0].tv_nsec = ts[1].tv_nsec = 0;
		if (ts[0].tv_sec > 0) futimens(out, ts);
		if (close(out) != 0) ok = false;
		if (!ok) unlink(to);
	}
	if (in >= 0) close(in);
	return ok;
}

bool album_imm_save(album_state *st, int i)
{
	const uint8_t *id = cell_id(st, i);
	alb_item it = { .owner = -1, .kind = ALB_PIC };
	char from[1100], to[1536], dir[1024];
	int y, mo, d, h, mi, s;
	bool ok = false;

	if (!id || !imc_has(id, true)) {
		/* Not here yet: asked for, and the answer is to press again */
		if (id) imp_want_large(id);
		uisound_play(DS_SOUND_DENY);
		result_message(st->a, "Immich", T(S_IMMICH_NOT_SAVED));
		return false;
	}
	imc_path(id, true, from, sizeof from);
	it.when = (long)st->im->p[i].when;
	shot_parts(it.when, &y, &mo, &d, &h, &mi, &s);
	snprintf(dir, sizeof dir, "%s/%s", P_CARD, ALB_PICTURES_DIR);
	syncfile_mkdirs(dir);
	/* Named by its date: the server's own name for it is a stranger's */
	for (int k = 1; k < 100 && !ok; k++) {
		if (k == 1) snprintf(it.path, sizeof it.path, "%s/Immich %04d-%02d-%02d %02d.%02d.%02d.jpg", ALB_PICTURES_DIR, y, mo, d, h, mi, s);
		else snprintf(it.path, sizeof it.path, "%s/Immich %04d-%02d-%02d %02d.%02d.%02d (%d).jpg", ALB_PICTURES_DIR, y, mo, d, h, mi, s, k);
		snprintf(to, sizeof to, "%s/%s", P_CARD, it.path);
		if (access(to, F_OK) == 0) continue;
		if (!(ok = copy_new(from, to, it.when))) break;
	}
	if (!ok) {
		uisound_play(DS_SOUND_DENY);
		result_message(st->a, "Immich", T(S_IMMICH_NOT_SAVED));
		return false;
	}
	if (it.when < 0) it.when = 0;
	alb_put_in(&st->it, &st->n, &it);
	uisound_play(DS_SOUND_ACCEPT);
	ds_pop_say(-1, T(S_IMMICH_SAVED), plat_now_ms());
	fprintf(stderr, "album: saved %s\n", it.path);
	return true;
}

/* ---- the backup's marks --------------------------------------------------------------------- */

ui_glyph album_backup_mark(const alb_item *it)
{
	int done, total;
	immichd_state s;

	if (it->kind != ALB_SHOT || it->days > 0 || !immichd_waits(it->path)) return UI_GLYPH_COUNT;
	s = immichd_status(&done, &total);
	return s == IMMICHD_BUSY || s == IMMICHD_DONE ? UI_GLYPH_CLOUD_UP : UI_GLYPH_CLOUD_OFF;
}

void album_backup_mark_draw(SDL_Renderer *r, const SDL_Rect *q, ui_glyph g)
{
	int d = q->w < 100 ? DS_ALBUM_CLOUD * 2 / 3 : DS_ALBUM_CLOUD, in = d / 5, b = d + 2 * in;
	SDL_Rect p = { q->x + q->w - b - in, q->y + in, b, b };

	ui_round_rect(r, &p, b / 2, (SDL_Color){ 0, 0, 0, 168 });
	ui_glyph_draw(r, g, p.x + b / 2, p.y + b / 2, d, (SDL_Color){ 255, 255, 255, 255 });
}

const char *album_backup_where(const alb_item *it)
{
	switch (it->kind == ALB_SHOT ? immichd_where(it->path) : IMMICHD_AT_UNKNOWN) {
	case IMMICHD_AT_WAITS: return T(S_IMMICH_ON_WAITS);
	case IMMICHD_AT_THERE: return T(S_IMMICH_ON_BOTH);
	case IMMICHD_AT_UNKNOWN: break;
	}
	return T(S_ALBUM_ON_CARD);
}

void album_backup_words_draw(SDL_Renderer *r, int right, int cy, Uint8 alpha)
{
	TTF_Font *f = ui_face_at(26, false);
	SDL_Color c = UI_TEXT_DIM;
	char s[160];
	ui_glyph g;

	if (!immichd_on() || !immichd_backup()) return;
	immich_status_words(s, sizeof s, &g);
	if (!s[0]) return;
	c.a = (Uint8)((int)c.a * alpha / 255);
	ui_text(r, f, s, right, ui_cap_y(f, cy), 1, c);
	ui_glyph_draw(r, g, right - ui_text_width(f, s) - 8 - DS_ALBUM_CLOUD / 2, cy, DS_ALBUM_CLOUD, c);
}

/* ---- a shot ------------------------------------------------------------------------------------ */

void album_imm_shot(album_state *st, const char *kind)
{
	struct album_immich *im = im_of(st);
	long now = album_now();
	char dir[1024];

	if (!im) return;
	im->shot = im->begun = true;
	im->state = IMP_HERE;
	imp_shot(strstr(kind, "offline") || strstr(kind, "silent") || !strcmp(kind, "tab-away"));
	/* The pictures the shot's card has of them */
	immichd_cache_dir(dir, sizeof dir);
	imc_open(dir, IMC_CAP, IMC_LARGE_CAP);
	im->n = strstr(kind, "nothing") ? 0 : 60;
	im->more = im->n > 0;
	if (!(im->p = calloc(60, sizeof *im->p))) { im->n = 0; return; }
	for (int i = 0; i < im->n; i++) {
		imm_photo *p = &im->p[i];

		p->id[0] = 0x20;
		p->id[6] = 0x40;
		p->id[8] = 0x80;
		p->id[15] = (uint8_t)i;
		p->when = now - (long)i * 3 * 86400;
		p->rgb[0] = (uint8_t)(70 + i * 37 % 150);
		p->rgb[1] = (uint8_t)(80 + i * 53 % 130);
		p->rgb[2] = (uint8_t)(90 + i * 71 % 140);
		if (i % 7 == 2) p->flags |= IMM_FAV;
		if (i % 9 == 4) p->flags |= IMM_VIDEO, p->ms = 83456;
		snprintf(p->name, sizeof p->name, "IMG_%04d", 2480 - i);
	}
}
