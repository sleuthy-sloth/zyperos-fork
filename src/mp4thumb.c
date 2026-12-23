/* SPDX-License-Identifier: GPL-3.0-only */
/* See mp4thumb.h. */
#include "mp4thumb.h"

#include "mp4_screen.h"
#include "panel.h"       /* shot_path: a shot decodes on the frame */
#include "ui.h"

#include <SDL_image.h>
#include <string.h>

typedef enum { TH_FREE, TH_WAIT, TH_READY } th_state;

typedef struct {
	th_state     st;
	int          al, side;
	unsigned     gen, serial, used;
	SDL_Texture *tex;
} th_slot;

typedef struct { int slot, side; unsigned serial; char path[LIB_PATH * 2 + 8]; } th_job;
typedef struct { int slot; unsigned serial; SDL_Surface *s; } th_done;

#define TH_QUEUE 16
/* The covers that can be done before they are taken: every one that waits,
 * and the one being read. With room for all, none is dropped, and no slot
 * waits for a cover that will not come */
#define TH_DONE (TH_QUEUE + 1)

static th_slot    g_slot[MP4THUMB_KEEP];
static unsigned   g_serial, g_clock;
static bool       g_landed;

static SDL_Thread *g_thread;
static SDL_mutex  *g_mu;
static SDL_cond   *g_cond;
static th_job      g_jobs[TH_QUEUE];
static th_done     g_out[TH_DONE];
static int         g_njobs, g_nout;

/* The picture at `path`, square, `side` across at most; NULL when it will
 * not decode */
static SDL_Surface *decode(const char *path, int side)
{
	SDL_Surface *raw = IMG_Load(path), *s, *small;

	if (!raw) return NULL;
	s = SDL_ConvertSurfaceFormat(raw, SDL_PIXELFORMAT_ARGB8888, 0);
	SDL_FreeSurface(raw);
	if (!s) return NULL;
	cover_shape(&s);
	if (side <= 0 || s->w <= side) return s;
	small = SDL_CreateRGBSurfaceWithFormat(0, side, side, 32, SDL_PIXELFORMAT_ARGB8888);
	if (!small) return s;
	SDL_SetSurfaceBlendMode(s, SDL_BLENDMODE_NONE);
	/* Halved until within twice the size asked, then scaled the last step:
	 * one step from 1400 to 64 keeps one pixel in twenty and shimmers */
	while (s->w >= side * 4) {
		SDL_Surface *half = SDL_CreateRGBSurfaceWithFormat(0, s->w / 2, s->h / 2, 32, SDL_PIXELFORMAT_ARGB8888);

		if (!half) break;
		SDL_BlitScaled(s, NULL, half, NULL);
		SDL_FreeSurface(s);
		s = half;
		SDL_SetSurfaceBlendMode(s, SDL_BLENDMODE_NONE);
	}
	SDL_BlitScaled(s, NULL, small, NULL);
	SDL_FreeSurface(s);
	return small;
}

static int worker(void *arg)
{
	(void)arg;
	for (;;) {
		th_job j;
		SDL_Surface *s;

		SDL_LockMutex(g_mu);
		while (g_njobs == 0) SDL_CondWait(g_cond, g_mu);
		j = g_jobs[0];
		memmove(&g_jobs[0], &g_jobs[1], (size_t)(--g_njobs) * sizeof g_jobs[0]);
		SDL_UnlockMutex(g_mu);

		s = decode(j.path, j.side);

		SDL_LockMutex(g_mu);
		if (g_nout < TH_DONE) g_out[g_nout++] = (th_done){ j.slot, j.serial, s };
		else if (s) SDL_FreeSurface(s);
		SDL_UnlockMutex(g_mu);
	}
	return 0;
}

static void land(app *a, int slot, unsigned serial, SDL_Surface *s)
{
	th_slot *t = &g_slot[slot];

	if (t->st != TH_WAIT || t->serial != serial) { if (s) SDL_FreeSurface(s); return; }
	t->tex = s ? SDL_CreateTextureFromSurface(a->r, s) : NULL;
	if (s) SDL_FreeSurface(s);
	/* There, and not a picture: the cover ZyperOS draws */
	if (!t->tex && t->al >= 0 && t->al < g_mp4.nalbums) {
		int w, h;

		t->tex = ui_make_cover(a->r, g_mp4.albums[t->al].name, ZYPEROS_ACCENT, &w, &h);
	}
	if (t->tex) SDL_SetTextureBlendMode(t->tex, SDL_BLENDMODE_BLEND);
	t->st = t->tex ? TH_READY : TH_FREE;
	g_landed = true;
}

static void collect(app *a)
{
	th_done out[TH_DONE];
	int n, i;

	if (!g_mu) return;
	SDL_LockMutex(g_mu);
	n = g_nout;
	memcpy(out, g_out, (size_t)n * sizeof out[0]);
	g_nout = 0;
	SDL_UnlockMutex(g_mu);
	for (i = 0; i < n; i++) land(a, out[i].slot, out[i].serial, out[i].s);
}

void mp4thumb_forget(void)
{
	int i;

	for (i = 0; i < MP4THUMB_KEEP; i++) {
		if (g_slot[i].tex) SDL_DestroyTexture(g_slot[i].tex);
		g_slot[i] = (th_slot){ 0 };
	}
}

bool mp4thumb_landed(void)
{
	bool was = g_landed;

	g_landed = false;
	return was;
}

/* A slot for a new cover: a free one, else the least lately drawn that is in */
static int slot_for(void)
{
	int i, best = -1;

	for (i = 0; i < MP4THUMB_KEEP; i++)
		if (g_slot[i].st == TH_FREE) return i;
	for (i = 0; i < MP4THUMB_KEEP; i++)
		if (g_slot[i].st == TH_READY && (best < 0 || g_slot[i].used < g_slot[best].used)) best = i;
	if (best >= 0) {
		if (g_slot[best].tex) SDL_DestroyTexture(g_slot[best].tex);
		g_slot[best] = (th_slot){ 0 };
	}
	return best;
}

SDL_Texture *mp4thumb(app *a, int al, int side)
{
	char path[LIB_PATH * 2 + 8];
	th_slot *t;
	int i, k;

	if (al < 0 || al >= g_mp4.nalbums) return NULL;
	collect(a);
	g_clock++;
	for (i = 0; i < MP4THUMB_KEEP; i++) {
		t = &g_slot[i];
		if (t->st == TH_FREE || t->al != al || t->side != side) continue;
		/* The library was read again: this album is another now */
		if (t->gen != g_mp4_gen) {
			if (t->tex) SDL_DestroyTexture(t->tex);
			*t = (th_slot){ 0 };
			continue;
		}
		t->used = g_clock;
		return t->st == TH_READY ? t->tex : NULL;
	}
	if (cover_file(al, path, sizeof path)) {
		if ((k = slot_for()) < 0) return NULL;
		t = &g_slot[k];
		*t = (th_slot){ TH_WAIT, al, side, g_mp4_gen, ++g_serial, g_clock, NULL };
		if (shot_path) {
			land(a, k, t->serial, decode(path, side));
			return t->st == TH_READY ? t->tex : NULL;
		}
		if (!g_mu) {
			g_mu = SDL_CreateMutex();
			g_cond = SDL_CreateCond();
			if (g_mu && g_cond) g_thread = SDL_CreateThread(worker, "mp4thumb", NULL);
		}
		if (!g_thread) { land(a, k, t->serial, decode(path, side)); return t->st == TH_READY ? t->tex : NULL; }
		SDL_LockMutex(g_mu);
		if (g_njobs < TH_QUEUE) {
			th_job *j = &g_jobs[g_njobs++];

			j->slot = k;
			j->side = side;
			j->serial = t->serial;
			snprintf(j->path, sizeof j->path, "%s", path);
			SDL_CondSignal(g_cond);
		} else {
			t->st = TH_FREE;      /* asked again at a later frame */
		}
		SDL_UnlockMutex(g_mu);
		return NULL;
	}
	/* A shot has no MP4 to ask: an album with no picture on its card has
	 * the cover ZyperOS draws */
	if (cover_none(al) || shot_path) {
		int w, h;

		if ((k = slot_for()) < 0) return NULL;
		t = &g_slot[k];
		*t = (th_slot){ TH_READY, al, side, g_mp4_gen, ++g_serial, g_clock, NULL };
		t->tex = ui_make_cover(a->r, g_mp4.albums[al].name, ZYPEROS_ACCENT, &w, &h);
		if (!t->tex) { t->st = TH_FREE; return NULL; }
		return t->tex;
	}
	return NULL;                      /* MP4 was asked; cover_answers hears */
}
