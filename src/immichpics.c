/* SPDX-License-Identifier: GPL-3.0-only */
/* The server's photos. See src/immichpics.h. */
#include "immichpics.h"

#include "albumfit.h"
#include "card2img.h"
#include "immichd.h"

#include <SDL.h>
#include <SDL_image.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* A page's reply at most, and the albums' */
#define PAGE_MAX   (4L * 1024 * 1024)
#define ALBUMS_ALL 1024
/* The ids the server has no picture of, remembered while the tab is open */
#define NONE_MAX 512
#define SMALL_JPEG 82
/* A larger one the server made as WebP, made a JPEG */
#define LARGE_JPEG 92

static struct {
	pthread_t th;
	bool on, ending, open, close_asked, shot, shot_offline;
	bool closing;                 /* the thread writes what is kept, or closes the pictures */
	/* The albums */
	imm_album *alb;
	int nalb;
	unsigned gen;
	imp_state alb_st;
	bool alb_ask;
	/* The list */
	imm_list kind;
	char album[IMM_ID_MAX], next[IMM_CURSOR_MAX];
	bool oldest, page_ask, first, more;
	unsigned list_no;             /* another for each list, so a late page is known */
	imm_photo *in;                /* what came and was not taken yet */
	int nin, at_in;
	int total;
	imp_state list_st;
	/* The list to keep */
	char keep_name[48];
	imm_photo *keep;
	int nkeep;
	/* The pictures */
	uint8_t want[IMP_WANT][16];
	int nwant;
	uint8_t large[16];
	bool want_large;
	uint8_t none[NONE_MAX][16];
	int nnone;
	bool landed;
	bool full;                    /* the card has no room for one */
	bool down;                    /* the last request had no answer: nothing more is asked till imp_again */
} g;
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
#define LOCK() pthread_mutex_lock(&mu)
#define UNLOCK() pthread_mutex_unlock(&mu)

/* The request on its way is for nobody any more: the tab closed, or another
 * list was opened */
static atomic_bool g_drop;

static bool stopped(void *ctx)
{
	(void)ctx;
	return immichd_halted() || atomic_load(&g_drop);
}

/* The same for a request on its way, which ends as its network does too: the
 * next one it finds may not be the account's own (immichd_away) */
static bool cut(void *ctx)
{
	return stopped(ctx) || !immichd_network();
}

/* ---- one thing at a time, on the thread ------------------------------------ */

static void list_name(imm_list kind, const char *album, char *out, size_t n)
{
	snprintf(out, n, "%s", kind == IMM_L_ALL ? "all" : kind == IMM_L_FAV ? "favorites" : album);
}

/* The answer to a request that carried the key: false, and what that means
 * noted, for one that is no answer to use */
static bool answered(const net_reply *r)
{
	if (r->http == 401 || r->http == 403) immichd_refused();
	if (r->stopped) return false;
	if (!r->http) {
		LOCK();
		g.down = true;
		UNLOCK();
	}
	return r->body != NULL;
}

/* The account, and an Immich there to send its key to. Asked once each time
 * the tab opens or a network comes. */
static bool there(immichd_account *a, bool *known)
{
	if (!immichd_network() || !immichd_account_now(a)) return false;
	if (*known) return true;
	if (immichd_there(a, cut, NULL)) return *known = true;
	if (!cut(NULL)) {
		LOCK();
		g.down = true;
		UNLOCK();
	}
	return false;
}

static void albums_get(const immichd_account *a)
{
	imm_album *all = malloc((size_t)ALBUMS_ALL * sizeof *all);
	net_reply r = { 0 };
	int n = -1;

	if (all) {
		immichd_ask(a, NET_GET, "/albums", NULL, PAGE_MAX, cut, NULL, &r);
		if (answered(&r)) n = imm_albums_read(r.body, r.len, all, ALBUMS_ALL);
	}
	free(r.body);
	if (n >= 0) imc_albums_save(all, n);
	LOCK();
	if (n >= 0) {
		free(g.alb);
		g.alb = all;
		g.nalb = n;
		g.gen++;
		g.alb_st = IMP_HERE;
		all = NULL;
	} else if (!stopped(NULL)) {
		/* No answer, or the network went before it came */
		g.alb_st = g.alb ? IMP_SAVED : IMP_NOTHING;
	}
	UNLOCK();
	free(all);
}

/* What was kept of the list, those with a small picture here: a photo that
 * could only be its color says nothing */
static void list_saved(unsigned no)
{
	char name[48];
	imm_photo *p;
	bool oldest;
	int n, k = 0;

	LOCK();
	list_name(g.kind, g.album, name, sizeof name);
	oldest = g.oldest;
	UNLOCK();
	n = imc_list_load(name, &p);
	for (int i = 0; i < n; i++)
		if (imc_has(p[i].id, false)) p[k++] = p[i];
	for (int i = 0; oldest && i < k / 2; i++) {
		imm_photo t = p[i];

		p[i] = p[k - 1 - i];
		p[k - 1 - i] = t;
	}
	LOCK();
	if (no == g.list_no) {
		free(g.in);
		g.in = p;
		g.nin = k;
		g.at_in = 0;
		g.total = k;
		g.more = false;
		g.first = false;
		g.list_st = k ? IMP_SAVED : IMP_NOTHING;
		p = NULL;
	}
	UNLOCK();
	free(p);
}

/* The photos of a page; tools/immich-walk-check.py has small ones, for a
 * list of several with few photos */
static int page_size(void)
{
#ifdef ZYPEROS_DESK
	const char *n = getenv("ZYPEROS_DESK_IMMICH_PAGE");

	if (n && atoi(n) > 0 && atoi(n) < IMP_PAGE) return atoi(n);
#endif
	return IMP_PAGE;
}

static void page_get(const immichd_account *a, unsigned no)
{
	char body[IMM_CURSOR_MAX * 2 + 512], next[IMM_CURSOR_MAX], at[IMM_CURSOR_MAX], album[IMM_ID_MAX];
	imm_photo *p = malloc((size_t)IMP_PAGE * sizeof *p);
	net_reply r = { 0 };
	imm_list kind;
	bool oldest, first, ok = false;
	int n = -1;

	LOCK();
	kind = g.kind;
	oldest = g.oldest;
	first = g.first;
	snprintf(album, sizeof album, "%s", g.album);
	snprintf(at, sizeof at, "%s", g.next);
	UNLOCK();
	if (p && imm_search_body(&a->v, kind, album, oldest, page_size(), at, body, sizeof body)) {
		immichd_ask(a, NET_POST, "/search/metadata", body, PAGE_MAX, cut, NULL, &r);
		ok = answered(&r);
	}
	if (ok) n = imm_search_read(r.body, r.len, p, IMP_PAGE, next, sizeof next);
	free(r.body);
	if (n < 0) {
		free(p);
		if (cut(NULL)) return;
		if (first) { list_saved(no); return; }
		/* A page further on that did not come: what is there stays, and
		 * the end of it asks again as the cursor comes to it */
		LOCK();
		if (no == g.list_no) {
			g.page_ask = false;
			/* It answered, and with no page: there is none to ask for */
			if (!g.down) g.more = false;
		}
		UNLOCK();
		return;
	}
	LOCK();
	if (no == g.list_no) {
		int left = g.nin - g.at_in;
		imm_photo *in = malloc((size_t)(left + n + 1) * sizeof *in);

		if (in) {
			if (left) memcpy(in, g.in + g.at_in, (size_t)left * sizeof *in);
			memcpy(in + left, p, (size_t)n * sizeof *in);
			free(g.in);
			g.in = in;
			g.nin = left + n;
			g.at_in = 0;
			g.total += n;
		}
		/* The same place again is no way on: a server that says so would
		 * be asked for ever */
		g.more = in && next[0] && strcmp(next, at) && g.total < IMP_MAX;
		snprintf(g.next, sizeof g.next, "%s", next);
		g.first = false;
		g.page_ask = false;
		g.list_st = IMP_HERE;
	}
	UNLOCK();
	free(p);
}

/* ---- the pictures ----------------------------------------------------------- */

typedef struct { uint8_t id[IMP_BATCH][16]; char path[IMP_BATCH][1100]; bool told, down; } batch;

static bool none_locked(const uint8_t id[16])
{
	for (int i = 0; i < g.nnone && i < NONE_MAX; i++)
		if (!memcmp(g.none[i], id, 16)) return true;
	return false;
}

static void none_add(const uint8_t id[16])
{
	LOCK();
	memcpy(g.none[g.nnone % NONE_MAX], id, 16);
	g.nnone++;
	UNLOCK();
}

/* A larger one that came as WebP made a JPEG, in its place. True for one that
 * is a JPEG already; false with the file as it was where that failed. */
static bool large_jpeg(const char *large)
{
	SDL_Surface *s;
	char tmp[1120];
	bool ok;

	if (albumfit_kind_of(large) != ALBUMFIT_WEBP) return true;
	if (!albumfit_reads(large) || !(s = card2_img_load(large))) return false;
	snprintf(tmp, sizeof tmp, "%s.part", large);
	ok = IMG_SaveJPG(s, tmp, LARGE_JPEG) == 0 && rename(tmp, large) == 0;
	if (!ok) unlink(tmp);
	SDL_FreeSurface(s);
	return ok;
}

/* The tile's picture made from the larger one: its shorter side no less
 * than two thirds of IMC_SMALL, since a tile is a square cut from it */
static bool small_make(const uint8_t id[16], const char *large)
{
	SDL_Surface *s = albumfit_reads(large) ? card2_img_load(large) : NULL;
	char path[1100], tmp[1120];
	int longer, shorter, side = IMC_SMALL;
	bool ok = false;

	if (!s) return false;
	longer = s->w > s->h ? s->w : s->h;
	shorter = s->w > s->h ? s->h : s->w;
	if (shorter > 0 && (long)side * shorter / longer < IMC_SMALL * 2 / 3) side = (int)((long)IMC_SMALL * 2 / 3 * longer / shorter);
	if (side > IMC_SMALL * 3) side = IMC_SMALL * 3;
	if ((s = albumfit_shrink(s, side))) {
		imc_path(id, false, path, sizeof path);
		snprintf(tmp, sizeof tmp, "%s.part", path);
		ok = IMG_SaveJPG(s, tmp, SMALL_JPEG) == 0 && rename(tmp, path) == 0;
		if (!ok) unlink(tmp);
		SDL_FreeSurface(s);
	}
	if (ok) imc_put(id, false);
	return ok;
}

static void got_one(void *ctx, int i, int http, bool here)
{
	batch *b = ctx;

	if (here) {
		if (large_jpeg(b->path[i]) && (imc_has(b->id[i], false) || small_make(b->id[i], b->path[i]))) {
			imc_put(b->id[i], true);
		} else {
			/* Not a picture this can read, or no picture at all */
			unlink(b->path[i]);
			none_add(b->id[i]);
			if (!b->told) fprintf(stderr, "immich: a picture this cannot read\n");
			b->told = true;
		}
	} else if (http == 401 || http == 403) {
		immichd_refused();
		b->down = true;
	} else if (http) {
		none_add(b->id[i]);
	} else {
		b->down = true;
	}
	LOCK();
	g.landed = true;
	if (b->down) g.down = true;
	UNLOCK();
}

static bool batch_stop(void *ctx)
{
	return cut(NULL) || ((batch *)ctx)->down;
}

static void pictures_get(const immichd_account *a)
{
	char url[IMP_BATCH][IMM_URL_MAX + 128], head[IMM_KEY_MAX + 16], t[IMM_ID_MAX];
	const char *heads[1] = { head };
	batch *b = calloc(1, sizeof *b);
	net_item it[IMP_BATCH];
	int n = 0, went;

	if (!b) return;
	/* Before anything is on its way: a file is written as it comes */
	if (!imc_room()) {
		LOCK();
		if (!g.full) fprintf(stderr, "immich: the card has no room for its pictures\n");
		g.full = true;
		g.want_large = false;
		g.nwant = 0;
		UNLOCK();
		free(b);
		return;
	}
	LOCK();
	if (g.want_large) memcpy(b->id[n++], g.large, 16);
	/* The page's word is a frame old: one that landed since is not asked
	 * for again */
	for (int i = 0; i < g.nwant && n < IMP_BATCH; i++)
		if ((!n || memcmp(b->id[0], g.want[i], 16)) && !imc_has(g.want[i], false) && !none_locked(g.want[i])) memcpy(b->id[n++], g.want[i], 16);
	g.want_large = false;
	g.nwant = 0;
	UNLOCK();
	if (!n) { free(b); return; }
	for (int i = 0; i < n; i++) {
		imm_id_text(b->id[i], t);
		/* The picture as it was edited there, where a server knows of edits */
		snprintf(url[i], sizeof url[i], "%s/api/assets/%s/thumbnail?size=preview%s", a->url, t, a->v.major >= 3 ? "&edited=true" : "");
		imc_path(b->id[i], true, b->path[i], sizeof b->path[i]);
		it[i] = (net_item){ url[i], b->path[i] };
	}
	snprintf(head, sizeof head, "x-api-key: %s", a->key);
	went = net_fetch(it, n, heads, 1, IMP_FILE_MAX, got_one, batch_stop, b);
	memset(head, 0, sizeof head);
	/* The one that ended the run before its own end (a file with no end to
	 * it) is not asked for again */
	if (went < n && !batch_stop(b)) none_add(b->id[went]);
	free(b);
}

/* ---- the thread --------------------------------------------------------------- */

static void *worker(void *arg)
{
	immichd_account a;
	bool known = false, was_down = false;

	(void)arg;
	LOCK();
	while (!g.ending || g.keep) {
		bool go;

		if (g.keep) {
			imm_photo *p = g.keep;
			char name[48];
			int n = g.nkeep;

			snprintf(name, sizeof name, "%s", g.keep_name);
			g.keep = NULL;
			g.closing = true;
			UNLOCK();
			imc_list_save(name, p, n);
			free(p);
			LOCK();
			g.closing = false;
			pthread_cond_broadcast(&cv);
			continue;
		}
		if (g.close_asked) {
			g.close_asked = false;
			g.closing = true;
			UNLOCK();
			imc_close();
			LOCK();
			g.closing = false;
			pthread_cond_broadcast(&cv);
			known = false;
			continue;
		}
		if (g.open && !imc_ready()) {
			char dir[1024];
			bool ok;

			UNLOCK();
			immichd_cache_dir(dir, sizeof dir);
			ok = imc_open(dir, IMC_CAP, IMC_LARGE_CAP);
			LOCK();
			if (!ok) {
				fprintf(stderr, "immich: no folder for its pictures\n");
				g.alb_st = g.list_st = IMP_NOTHING;
				g.open = false;
				continue;
			}
			/* The albums as they were, at once */
			if (!g.alb && (g.alb = malloc((size_t)ALBUMS_ALL * sizeof *g.alb))) {
				g.nalb = imc_albums_load(g.alb, ALBUMS_ALL);
				if (g.nalb < 0) { free(g.alb); g.alb = NULL; g.nalb = 0; }
				g.gen++;
			}
			g.landed = true;
			continue;
		}
		if (was_down && !g.down) known = false;
		was_down = g.down;
		go = g.open && !immichd_halted() && (g.alb_ask || g.first || g.page_ask || g.want_large || g.nwant);
		if (go) {
			unsigned no = g.list_no;
			bool alb = g.alb_ask, first = g.first, page = g.page_ask, ok;

			atomic_store(&g_drop, false);
			/* The list the player waits for, then its pictures, then the
			 * albums' news */
			if (g.down) ok = false;
			else {
				UNLOCK();
				ok = there(&a, &known);
				LOCK();
			}
			if (stopped(NULL) || no != g.list_no) continue;
			if (!ok) {
				if (first) { UNLOCK(); list_saved(no); LOCK(); }
				if (alb) { g.alb_ask = false; g.alb_st = g.alb ? IMP_SAVED : IMP_NOTHING; }
				g.page_ask = g.want_large = false;
				g.nwant = 0;
				g.landed = true;
				continue;
			}
			if (alb && !first) g.alb_ask = false;
			UNLOCK();
			if (first || page) page_get(&a, no);
			else if (alb) albums_get(&a);
			else pictures_get(&a);
			LOCK();
			g.landed = true;
			continue;
		}
		pthread_cond_wait(&cv, &mu);
	}
	UNLOCK();
	imc_close();
	return NULL;
}

static void wake_locked(void)
{
	if (g.shot || g.ending) return;
	if (!g.on) {
		if (pthread_create(&g.th, NULL, worker, NULL) == 0) g.on = true;
		else fprintf(stderr, "immich: no thread for the photos\n");
	}
	pthread_cond_broadcast(&cv);
}

/* ---- the page's side ------------------------------------------------------------- */

void imp_open(void)
{
	LOCK();
	if (!g.open) {
		g.open = true;
		g.close_asked = false;
		g.down = g.full = false;
		g.nnone = 0;
		g.alb_ask = true;
		g.alb_st = IMP_LOADING;
		wake_locked();
	}
	UNLOCK();
}

void imp_close(void)
{
	LOCK();
	if (g.open) {
		g.open = false;
		g.first = g.page_ask = g.alb_ask = g.want_large = false;
		g.nwant = 0;
		free(g.in);
		g.in = NULL;
		g.nin = g.at_in = 0;
		g.list_no++;
		free(g.alb);
		g.alb = NULL;
		g.nalb = 0;
		g.close_asked = true;
		atomic_store(&g_drop, true);
		wake_locked();
	}
	UNLOCK();
}

void imp_drop(void)
{
	imp_close();
	LOCK();
	free(g.keep);
	g.keep = NULL;
	while (g.on && (g.close_asked || g.closing)) pthread_cond_wait(&cv, &mu);
	UNLOCK();
}

void imp_quit(void)
{
	bool on;

	LOCK();
	on = g.on;
	g.on = false;
	g.ending = true;
	atomic_store(&g_drop, true);
	pthread_cond_broadcast(&cv);
	UNLOCK();
	if (on) pthread_join(g.th, NULL);
}

void imp_again(void)
{
	LOCK();
	if (g.open && !g.shot) {
		g.down = false;
		g.alb_ask = true;
		wake_locked();
	}
	UNLOCK();
}

imp_state imp_albums(imm_album *out, int max, int *n, unsigned *gen)
{
	bool some = immichd_shows() == IMMICHD_SOME;
	imp_state st;
	int k = 0;

	LOCK();
	for (int i = 0; i < g.nalb && k < max; i++)
		if (!some || immichd_chosen(g.alb[i].id)) out[k++] = g.alb[i];
	*n = k;
	*gen = g.gen;
	st = g.alb && g.alb_st == IMP_LOADING ? IMP_HERE : g.alb_st;
	UNLOCK();
	return st;
}

void imp_list(imm_list kind, const char *album, bool oldest)
{
	LOCK();
	g.kind = kind;
	snprintf(g.album, sizeof g.album, "%s", album ? album : "");
	g.oldest = oldest;
	g.next[0] = '\0';
	free(g.in);
	g.in = NULL;
	g.nin = g.at_in = g.total = 0;
	g.first = true;
	g.more = g.page_ask = false;
	g.list_st = IMP_LOADING;
	g.list_no++;
	g.nwant = 0;
	g.want_large = g.full = false;
	atomic_store(&g_drop, true);
	wake_locked();
	UNLOCK();
}

int imp_take(imm_photo *out, int max)
{
	int n;

	LOCK();
	n = g.nin - g.at_in < max ? g.nin - g.at_in : max;
	if (n > 0) memcpy(out, g.in + g.at_in, (size_t)n * sizeof *out);
	g.at_in += n;
	if (g.in && g.at_in == g.nin) {
		free(g.in);
		g.in = NULL;
		g.nin = g.at_in = 0;
	}
	UNLOCK();
	return n;
}

imp_state imp_list_state(bool *more)
{
	imp_state st;

	LOCK();
	st = g.list_st;
	*more = g.more;
	UNLOCK();
	return st;
}

bool imp_full(void)
{
	bool f;

	LOCK();
	f = g.full;
	UNLOCK();
	return f;
}

void imp_more(void)
{
	LOCK();
	if (g.more && !g.page_ask && !g.down) {
		g.page_ask = true;
		wake_locked();
	}
	UNLOCK();
}

void imp_keep(imm_list kind, const char *album, const imm_photo *p, int n)
{
	if (n <= 0) return;
	if (n > IMC_LIST_MAX) n = IMC_LIST_MAX;
	LOCK();
	free(g.keep);
	if ((g.keep = malloc((size_t)n * sizeof *g.keep))) {
		memcpy(g.keep, p, (size_t)n * sizeof *g.keep);
		g.nkeep = n;
		list_name(kind, album, g.keep_name, sizeof g.keep_name);
		wake_locked();
	}
	UNLOCK();
}

void imp_want(const uint8_t (*id)[16], int n)
{
	if (n > IMP_WANT) n = IMP_WANT;
	LOCK();
	if (g.open && !g.down && n != 0) {
		memcpy(g.want, id, (size_t)n * 16);
		g.nwant = n;
		wake_locked();
	}
	UNLOCK();
}

void imp_want_large(const uint8_t *id)
{
	LOCK();
	if (!id) g.want_large = false;
	else if (g.open && !g.down) {
		memcpy(g.large, id, 16);
		g.want_large = true;
		wake_locked();
	}
	UNLOCK();
}

bool imp_none(const uint8_t id[16])
{
	bool in;

	LOCK();
	in = none_locked(id);
	UNLOCK();
	return in;
}

bool imp_landed(void)
{
	bool l;

	LOCK();
	l = g.landed;
	g.landed = false;
	UNLOCK();
	return l;
}

bool imp_offline(void)
{
	bool o;

	LOCK();
	o = g.shot ? g.shot_offline : g.down || !immichd_network();
	UNLOCK();
	return o;
}

void imp_shot(bool offline)
{
	LOCK();
	g.shot = true;
	g.shot_offline = offline;
	UNLOCK();
}
