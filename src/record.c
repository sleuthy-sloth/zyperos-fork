/* SPDX-License-Identifier: GPL-3.0-only */
/* A screen recording, the launcher's half. See src/record.h. */
#include "record.h"

#include "border_pic.h"
#include "ds/layout.h"
#include "i18n.h"
#include "menukeys.h"
#include "menukeys_screen.h"
#include "platform.h"
#include "portmenu.h"
#include "recpill.h"
#include "recsign.h"
#include "recsys.h"
#include "shotname.h"
#include "shots_screen.h"
#include "sysrec_screen.h"
#include "theme.h"
#include "ui.h"

#include <SDL.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define WORDS_FILE "/tmp/zyperos-rec-words.dtov"
/* The words' line in the pill, in units: the type, the glyphs, and the
 * air between them and round a "+" */
#define WORDS_H    DS_LINE_META
#define WORDS_TYPE 27
#define WORDS_KEY  32
#define KEY_GAP    DS_REC_KEY_GAP
#define PLUS_GAP   7
#define WORDS_EDGE 4

static bool g_refused;
static char g_shots[CFG_STR * 4];     /* the game's, for the whole screen's recording */
static int  g_told;                   /* recwhole= as Diatom has it */
static bool g_timed;                  /* ...and recms= from its first picture on */

static int whole_now(void) { return !sysrec_can() ? 0 : sysrec_runs() ? 2 : 1; }

/* `add` onto RUN's keys, whole or not at all */
static void key_on(char *keys, size_t n, const char *add)
{
	const size_t at = strlen(keys);

	if (at + strlen(add) + 2 <= n) snprintf(keys + at, n - at, "%s%s", at ? "\t" : "", add);
}

void record_run_keys(const system_cfg *s, const char *shots, char *keys, size_t n)
{
	const recsys on = recsys_of(s->tag);
	char bin[512], add[560];

	snprintf(g_shots, sizeof g_shots, "%s", shots);
	g_told = whole_now();
	g_timed = sysrec_ms() > 0;
	if (g_told) {
		snprintf(add, sizeof add, "recwhole=%d\trecms=%ld", g_told, sysrec_ms());
		key_on(keys, n, add);
	}
	if (on == RECSYS_NONE) return;
	snprintf(bin, sizeof bin, "%s/zyrec", P_ROOT);
	/* A card with no encoder (its ZyperOS folder an older one's) records as
	 * a handheld with none does */
	if (access(bin, X_OK) != 0) return;
	if (on == RECSYS_OFF) snprintf(add, sizeof add, "rec=off");
	else snprintf(add, sizeof add, "rec=%s%s", bin, on == RECSYS_ALL ? "\trecgpu=1" : "");
	key_on(keys, n, add);
}

void record_tick(void)
{
	sysrec_poll_over();
	if (whole_now() == g_told && (g_told != 2 || g_timed == (sysrec_ms() > 0))) return;
	g_told = whole_now();
	g_timed = sysrec_ms() > 0;
	plat_resident_line("SETREC\trecwhole=%d\trecms=%ld", g_told, sysrec_ms());
}

/* ---- the pill's words ---------------------------------------------------- */

/* The line laid out from its left end, or measured alone with no `r`; its
 * width, a margin at each end */
static int stop_line(SDL_Renderer *r, TTF_Font *f)
{
	const char *fmt = T(S_HOTKEYS_REC_STOP), *at = strstr(fmt, "%s"), *k;
	const SDL_Color ink = UI_TEXT_SOFT;
	const int mid = WORDS_H / 2;
	char head[96], chord[32], key[16];
	int hn = at ? (int)(at - fmt) : (int)strlen(fmt), x = WORDS_EDGE;

	while (hn > 0 && fmt[hn - 1] == ' ') hn--;
	snprintf(head, sizeof head, "%.*s", hn, fmt);
	if (head[0]) {
		if (r) ui_text(r, f, head, x, ui_cap_y(f, mid), -1, ink);
		x += ui_text_width(f, head) + KEY_GAP;
	}
	/* MENU+L1: each key its glyph, a + between */
	mk_chord(mk_now(), MK_SHOT, chord, sizeof chord);
	for (k = chord; *k;) {
		const size_t len = strcspn(k, "+");

		snprintf(key, sizeof key, "%.*s", (int)len, k);
		if (r) ui_button(r, key, x + ui_button_width(key, WORDS_KEY) / 2, mid, WORDS_KEY, UI_BUTTON_PLAIN);
		x += ui_button_width(key, WORDS_KEY);
		k += len;
		if (*k == '+') {
			k++;
			x += PLUS_GAP;
			if (r) ui_text(r, f, "+", x, ui_cap_y(f, mid), -1, ink);
			x += ui_text_width(f, "+") + PLUS_GAP;
		}
	}
	at = at ? at + 2 : "";
	while (*at == ' ') at++;
	if (*at) {
		x += KEY_GAP;
		if (r) ui_text(r, f, at, x, ui_cap_y(f, mid), -1, ink);
		x += ui_text_width(f, at);
	}
	return x + WORDS_EDGE;
}

static int half_line(SDL_Renderer *r, TTF_Font *f)
{
	if (r) ui_text(r, f, T(S_HOTKEYS_REC_HALF), WORDS_EDGE, ui_cap_y(f, WORDS_H / 2), -1, UI_TEXT_SOFT);
	return WORDS_EDGE + ui_text_width(f, T(S_HOTKEYS_REC_HALF)) + WORDS_EDGE;
}

static SDL_Surface *words_make(SDL_Renderer *r, int (*line)(SDL_Renderer *, TTF_Font *))
{
	TTF_Font *f = ui_face_at(WORDS_TYPE, false);
	SDL_Texture *t, *was = SDL_GetRenderTarget(r);
	SDL_Surface *s = NULL;
	SDL_Rect clip, view;
	const bool clipped = SDL_RenderIsClipEnabled(r);
	int w, lw, lh;
	float sx, sy;

	if (!f) return NULL;
	w = line(NULL, f);
	if (w > RECPILL_WORDS_W) {
		fprintf(stderr, "i18n: the recording pill's words are cut: %d units, %d at most\n", w, RECPILL_WORDS_W);
		w = RECPILL_WORDS_W;
	}
	if (w < 1 || !(t = SDL_CreateTexture(r, PLAT_TARGET_FORMAT, SDL_TEXTUREACCESS_TARGET, w, WORDS_H))) return NULL;
	SDL_RenderGetLogicalSize(r, &lw, &lh);
	SDL_RenderGetScale(r, &sx, &sy);
	SDL_RenderGetViewport(r, &view);
	SDL_RenderGetClipRect(r, &clip);
	if (SDL_SetRenderTarget(r, t) == 0) {
		SDL_RenderSetLogicalSize(r, 0, 0);
		SDL_RenderSetScale(r, 1, 1);
		SDL_RenderSetViewport(r, NULL);
		SDL_RenderSetClipRect(r, NULL);
		SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
		/* On the pill's own color, whole: their edges are then what they
		 * are on it, with no alpha to put back */
		SDL_SetRenderDrawColor(r, theme()->surface.r, theme()->surface.g, theme()->surface.b, 255);
		SDL_RenderClear(r);
		SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
		line(r, f);
		s = SDL_CreateRGBSurfaceWithFormat(0, w, WORDS_H, 32, SDL_PIXELFORMAT_ARGB8888);
		if (s && SDL_RenderReadPixels(r, NULL, SDL_PIXELFORMAT_ARGB8888, s->pixels, s->pitch) != 0) {
			SDL_FreeSurface(s);
			s = NULL;
		}
		SDL_SetRenderTarget(r, was);
		SDL_RenderSetLogicalSize(r, lw, lh);
		SDL_RenderSetScale(r, sx, sy);
		SDL_RenderSetViewport(r, &view);
		SDL_RenderSetClipRect(r, clipped ? &clip : NULL);
	}
	SDL_DestroyTexture(t);
	return s;
}

SDL_Surface *record_words(SDL_Renderer *r) { return words_make(r, stop_line); }
SDL_Surface *record_words_half(SDL_Renderer *r) { return words_make(r, half_line); }

void record_pill_shot(SDL_Renderer *r, unsigned ms, bool bar, bool half)
{
	SDL_Surface *words = half ? record_words_half(r) : record_words(r), *s;
	SDL_Texture *t;
	recpill_look l;
	int w, h, x, y;

	recpill_at(ms, &l);
	recpill_size(1, &l, words ? words->w : 0, &w, &h);
	if (bar) recsign_place(1, w, h, canvas_w, &x, &y);
	else recpill_place(1, w, ZYPEROS_SCREEN_W, 0, false, &x, &y);
	s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
	if (s) {
		recpill_render(s->pixels, w, h, s->pitch / 4, 1, &l, words ? words->pixels : NULL, words ? words->w : 0,
		               words ? words->h : 0, theme());
		if ((t = SDL_CreateTextureFromSurface(r, s))) {
			SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
			SDL_RenderCopy(r, t, NULL, &(SDL_Rect){ x, y, w, h });
			SDL_DestroyTexture(t);
		}
		SDL_FreeSurface(s);
	}
	if (words) SDL_FreeSurface(words);
}

/* ---- over the game ------------------------------------------------------- */

void record_words_port(SDL_Renderer *r)
{
	if (!sysrec_can()) return;
	for (int half = 0; half < 2; half++) {
		SDL_Surface *s = half ? record_words_half(r) : record_words(r);

		if (!s || !border_write_dtov(s, plat_flag(half ? PORT_REC_HALF : PORT_REC_WORDS)))
			fprintf(stderr, "record: no words for the pill over a port\n");
		if (s) SDL_FreeSurface(s);
	}
}

/* The pill's words, for the one that Diatom has up */
static void words_send(SDL_Surface *s, bool again)
{
	if (s && border_write_dtov(s, plat_flag(WORDS_FILE))) plat_resident_line("SETREC\tpath=%s%s", plat_flag(WORDS_FILE), again ? "\trecagain=1" : "");
	else fprintf(stderr, "record: no words for the pill\n");
	if (s) SDL_FreeSurface(s);
}

void record_half_over(void)
{
	words_send(record_words_half(plat_renderer()), true);
}

bool record_said(app *a, const char *key, const char *path)
{
	if (!strcmp(key, "rec")) {
		words_send(a ? record_words(a->r) : NULL, false);
		return true;
	}
	if (!strcmp(key, "recwhole")) {
		const bool ran = sysrec_runs();

		sysrec_held_over(g_shots[0] ? g_shots : NULL);
		record_tick();
		if (!ran && sysrec_runs()) words_send(a ? record_words(a->r) : NULL, false);
		return true;
	}
	if (!strcmp(key, "norec")) {
		g_refused = true;
		return true;
	}
	if (!strncmp(key, "rec-saved", 9) && path) {
		popup_picture(T(S_HOTKEYS_REC_SAVED), !strcmp(key + 9, "-full") ? T(S_HOTKEYS_REC_FULL) :
		              !strcmp(key + 9, "-big") ? T(S_HOTKEYS_REC_BIG) : NULL, path);
		/* and Album's group read again once the game ends */
		shots_taken();
		return true;
	}
	if (!strcmp(key, "rec-failed-full")) {
		popup_say(T(S_HOTKEYS_REC_FAILED), T(S_HOTKEYS_REC_FULL));
		return true;
	}
	if (!strcmp(key, "rec-failed")) {
		const char *base = path ? strrchr(path, '/') : NULL;
		char name[256];

		snprintf(name, sizeof name, "%s", base ? base + 1 : "");
		if (strlen(name) > SHOT_TAIL_LEN) name[strlen(name) - SHOT_TAIL_LEN] = '\0';
		popup_say(T(S_HOTKEYS_REC_FAILED), name);
		return true;
	}
	return false;
}

bool record_refused(void)
{
	const bool was = g_refused;

	g_refused = false;
	return was;
}
