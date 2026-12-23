/* SPDX-License-Identifier: GPL-3.0-only */
/* Immich's screens. See src/immich_screen.h. */
#include "immich_screen.h"

#include "aout_route.h"
#include "confirmq.h"
#include "device/desk.h"
#include "ds/layout.h"
#include "ds/mark.h"
#include "ds/page.h"
#include "ds/pop.h"
#include "home.h"
#include "i18n.h"
#include "immichd.h"
#include "keyboard.h"
#include "levels.h"
#include "link.h"
#include "panel.h"
#include "pixelart.h"
#include "shelfbuild.h"
#include "spritetex.h"
#include "theme.h"
#include "ui.h"
#include "uisound.h"
#include "usbdrive_screen.h"
#include "wifi.h"
#include "zyperdraw.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define NAME "Immich"
/* The albums the list can show to tick */
#define PICK_MAX 256

const char *shot_immich;
static bool g_network;

/* ---- the start and every pass ------------------------------------------- */

void immich_start(app *a)
{
	immichd_system sys[128];
	int n = 0;

	for (int i = 0; i < a->sys.count && n < 128; i++)
		if (a->sys.systems[i].folder[0]) sys[n++] = (immichd_system){ a->sys.systems[i].folder, a->sys.systems[i].name };
	immichd_init(link_self_name(), sys, n);
	if (shot_immich) {
		const char *k = shot_immich;

		/* "settings-busy", "row-busy", "tab-library-busy": the state is the last part */
		if (!strncmp(k, "settings-", 9)) k += 9;
		else if (!strncmp(k, "row-", 4)) k += 4;
		else if (!strncmp(k, "tab-library-", 12)) k += 12;
		immichd_shot(k);
		g_network = strcmp(k, "needs-wifi") != 0;
	}
}

/* The Wi-Fi it is on, "" for none */
static const char *wifi_name(char *out, int n)
{
	if (menu_wifi(out, n) != WIFI_CONNECTED) *out = '\0';
#ifdef ZYPEROS_DESK
	if (getenv("ZYPEROS_DESK_IMMICH_NET")) snprintf(out, (size_t)n, "Desk");
#endif
	return out;
}

/* While a page is up: a job of its own ends when the network changes */
static void wifi_look(void)
{
	char wifi[IMMICHD_WIFI_MAX];

	if (!shot_immich) immichd_wifi(wifi_name(wifi, sizeof wifi));
}

void immich_tick(app *a, bool home)
{
	immichd_facts f;
	bool metered = false, charging = false;
	int pct = -1;

	(void)a;
	/* What a handheld with no account pays: this */
	if (!immichd_on() || shot_immich) return;
	if (!battery_now(&pct, &charging)) pct = -1;   /* no reading is no low battery */
	/* Never by itself over a phone's own data */
	f.network = net_internet(&metered) || menu_wifi(NULL, 0) == WIFI_CONNECTED;
	if (metered) f.network = false;
#ifdef ZYPEROS_DESK
	/* tools/immich-walk-check.py: a network while this file is there */
	if (getenv("ZYPEROS_DESK_IMMICH_NET")) f.network = access(getenv("ZYPEROS_DESK_IMMICH_NET"), F_OK) == 0;
#endif
	wifi_name(f.wifi, sizeof f.wifi);
	f.charging = charging;
	f.battery = pct;
	if (immichd_tick(&f, home)) redraw_now();
}

/* Whether there is a way to a server now, asked by the pages */
static bool online(void)
{
	if (shot_immich) return g_network;
#ifdef ZYPEROS_DESK
	if (getenv("ZYPEROS_DESK_IMMICH_NET")) return access(getenv("ZYPEROS_DESK_IMMICH_NET"), F_OK) == 0;
#endif
	return net_internet(NULL) || menu_wifi(NULL, 0) == WIFI_CONNECTED;
}

/* ---- MENU's row ---------------------------------------------------------- */

bool immich_row_live(void)
{
	return plat_has_wifi() || online();
}

const char *immich_row_value(void)
{
	int done, total;

	if (!immich_row_live()) return T(S_MENU_NEEDS_WIFI);
	if (!immichd_on()) return NULL;
	if (immichd_status(&done, &total) == IMMICHD_SIGN_IN) return T(S_SYSMENU_SIGN_IN_AGAIN);
	return immichd_backup() ? T(S_MENU_ON_TITLE) : T(S_IMMICH_ST_OFF);
}

void immich_status_words(char *out, size_t n, ui_glyph *mark)
{
	int done, total;
	immichd_state s = immichd_status(&done, &total);

	*out = '\0';
	*mark = s == IMMICHD_DONE ? UI_GLYPH_CLOUD_OK : s == IMMICHD_BUSY ? UI_GLYPH_CLOUD_UP : UI_GLYPH_CLOUD_OFF;
	switch (s) {
	case IMMICHD_OFF: break;
	case IMMICHD_DONE: snprintf(out, n, "%s", T(S_IMMICH_ST_DONE)); break;
	case IMMICHD_BUSY: snprintf(out, n, T(S_IMMICH_ST_BUSY), done < total ? done + 1 : total, total); break;
	case IMMICHD_NO_NETWORK: snprintf(out, n, TN(S_IMMICH_ST_WIFI, total), total); break;
	case IMMICHD_BATTERY: snprintf(out, n, TN(S_IMMICH_ST_BATTERY, total), total); break;
	case IMMICHD_AWAY: snprintf(out, n, TN(S_IMMICH_ST_HOME, total), total); break;
	case IMMICHD_NO_SERVER: snprintf(out, n, TN(S_IMMICH_ST_SERVER, total), total); break;
	case IMMICHD_SIGN_IN: snprintf(out, n, "%s", T(S_SYSMENU_SIGN_IN_AGAIN)); break;
	case IMMICHD_OTHER_CARD: snprintf(out, n, "%s", T(S_IMMICH_ST_OTHER)); break;
	case IMMICHD_NOT_TAKEN: snprintf(out, n, TN(S_IMMICH_ST_NOT_TAKEN, total), total); break;
	case IMMICHD_CARD: snprintf(out, n, "%s", T(S_IMMICH_ST_CARD)); break;
	}
}

/* ---- the pages ------------------------------------------------------------- */

static void home_message(app *a);

typedef enum { P_INTRO, P_FIND, P_WAIT, P_SHOW, P_ASK_ALBUMS, P_PICK, P_BACKUP, P_DONE, P_FAIL } page_no;
enum { SPR_ALL, SPR_SOME, SPR_NONE, SPR_SERVER, SPR_ADDRESS, SPR_SEND, SPR_KEEP, SPR_N };

typedef struct {
	app *a;
	page_no page;
	unsigned at;                   /* when it came: a mark's dots start there */
	int sel;
	/* It was connected as this opened: What to Show Here is the whole of
	 * it, from the settings' Photos Here */
	bool was_on;
	char url[IMM_URL_MAX], typed[IMM_URL_MAX], email[128];
	char found[3][IMM_URL_MAX];
	int nfound;
	bool looking;
	immichd_job why;               /* P_FAIL's */
	char name[IMM_NAME_MAX];
	long photos;
	imm_album *alb;
	bool *tick;
	int nalb, top;
	immichd_show show;             /* chosen, and kept after P_BACKUP's answer */
	int fill_from;                 /* the list's fill, gliding from this y */
	unsigned fill_at;
	SDL_Texture *spr[SPR_N];
} pages;

static void go(pages *p, page_no to)
{
	p->page = to;
	p->sel = 0;
	p->at = anim_now();
	p->fill_from = -1;
}

/* A line in the largest of these faces it fits in, cut past the smallest */
static void line_fit(SDL_Renderer *r, const char *s, int x, int cy, int room, int size, int least, int align, SDL_Color c)
{
	TTF_Font *f = ui_face_at(size, false);
	char fit[256];

	while (size > least && ui_text_width(f, s) > room) f = ui_face_at(size -= 3, false);
	ui_fit_text(f, s, fit, sizeof fit, room);
	ui_text(r, f, fit, x, ui_cap_y(f, cy), align, c);
}

/* Three dots at most, one after another, while something is waited for */
static void waiting_text(const pages *p, const char *s, char *out, size_t n)
{
	int dots = shot_immich ? 3 : (int)((anim_now() - p->at) / 400 % 4);

	snprintf(out, n, "%s%.*s", s, dots, "...");
}

static void body_line(pages *p, const ds_page_frame *pf, int i, ui_glyph g, const char *s)
{
	SDL_Renderer *r = p->a->r;
	int d = DS_IMMICH_LINE_MARK, x = pf->x0 + 40, cy = DS_IMMICH_LINES_Y + i * DS_IMMICH_LINE_H;

	ui_glyph_draw(r, g, x + d / 2, cy, d, ui_col(theme()->accent_ink, 255));
	line_fit(r, s, x + d + 22, cy, pf->x1 - x - d - 22, 37, 28, -1, UI_TEXT_SOFT);
}

typedef struct { const char *name, *sub; int spr; } tile;

static void sprite_draw(pages *p, int which, const SDL_Rect *room)
{
	static const struct { const char *const *rows; int w, h; } S[SPR_N] = {
		[SPR_ALL] = { PIXEL_THINGS_IMMICH_PHOTOS_ALL, PIXEL_THINGS_IMMICH_PHOTOS_ALL_W, PIXEL_THINGS_IMMICH_PHOTOS_ALL_H },
		[SPR_SOME] = { PIXEL_THINGS_IMMICH_PHOTOS_SOME, PIXEL_THINGS_IMMICH_PHOTOS_SOME_W, PIXEL_THINGS_IMMICH_PHOTOS_SOME_H },
		[SPR_NONE] = { PIXEL_THINGS_IMMICH_PHOTOS_NONE, PIXEL_THINGS_IMMICH_PHOTOS_NONE_W, PIXEL_THINGS_IMMICH_PHOTOS_NONE_H },
		[SPR_SERVER] = { PIXEL_THINGS_IMMICH_SERVER, PIXEL_THINGS_IMMICH_SERVER_W, PIXEL_THINGS_IMMICH_SERVER_H },
		[SPR_ADDRESS] = { PIXEL_THINGS_IMMICH_ADDRESS, PIXEL_THINGS_IMMICH_ADDRESS_W, PIXEL_THINGS_IMMICH_ADDRESS_H },
		[SPR_SEND] = { PIXEL_THINGS_IMMICH_SEND, PIXEL_THINGS_IMMICH_SEND_W, PIXEL_THINGS_IMMICH_SEND_H },
		[SPR_KEEP] = { PIXEL_THINGS_IMMICH_KEEP, PIXEL_THINGS_IMMICH_KEEP_W, PIXEL_THINGS_IMMICH_KEEP_H },
	};

	if (!p->spr[which]) p->spr[which] = sprite_texture(p->a->r, S[which].rows, S[which].w, S[which].h);
	sprite_draw_in(p->a->r, p->spr[which], S[which].w, S[which].h, 5, room);
}

/* Tiles side by side from inset to inset, two or three, the one under the
 * cursor filled */
static void tiles_draw(pages *p, const ds_page_frame *pf, const tile *t, int n)
{
	SDL_Renderer *r = p->a->r;
	const ds_theme *th = theme();
	int gap = DS_IMMICH_TILE_GAP, w = (pf->x1 - pf->x0 - gap * (n - 1)) / n;

	for (int i = 0; i < n; i++) {
		SDL_Rect q = { pf->x0 + i * (w + gap), DS_IMMICH_TILES_Y, w, DS_IMMICH_TILE_H };
		SDL_Rect art = { q.x, q.y + 22, q.w, DS_IMMICH_ART_H };
		bool on = i == p->sel;

		if (on) {
			ui_round_rect(r, &q, DS_RADIUS_CARD, ui_col(th->accent, 255));
		} else {
			ui_round_rect(r, &q, DS_RADIUS_CARD, ui_col(th->edge, 255));
			ui_round_rect(r, &(SDL_Rect){ q.x + 3, q.y + 3, q.w - 6, q.h - 6 }, DS_RADIUS_CARD - 3, ui_col(th->surface, 255));
		}
		sprite_draw(p, t[i].spr, &art);
		line_fit(r, t[i].name, q.x + 24, q.y + 186, q.w - 48, 37, 25, -1, on ? ui_col(th->on_accent, 255) : UI_TEXT);
		line_fit(r, t[i].sub, q.x + 24, q.y + 230, q.w - 48, 28, 22, -1, on ? ui_col(th->on_accent, 255) : UI_TEXT_SOFT);
	}
}

/* The albums, each with its tick, and Done under them */
static int rows_seen(const ds_page_frame *pf)
{
	return (pf->line_y - pf->body_y + 20) / DS_IMMICH_ROW_H;
}

static void pick_draw(pages *p, const ds_page_frame *pf, unsigned now)
{
	SDL_Renderer *r = p->a->r;
	const ds_theme *th = theme();
	int h = DS_IMMICH_ROW_H, x0 = pf->x0 + 24, x1 = pf->x1 - 24, seen = rows_seen(pf), fy;
	float e = p->fill_from >= 0 && now - p->fill_at < DS_MS_QUICK ? ds_out((float)(now - p->fill_at) / DS_MS_QUICK) : 1;

	fy = pf->body_y + (p->sel - p->top) * h;
	if (e < 1) fy = p->fill_from + (int)((float)(fy - p->fill_from) * e);
	ui_round_rect(r, &(SDL_Rect){ x0, fy, x1 - x0, h }, DS_RADIUS_ROW, ui_col(th->accent, 255));
	for (int i = p->top; i <= p->nalb && i < p->top + seen; i++) {
		int cy = pf->body_y + (i - p->top) * h + h / 2;
		bool on = i == p->sel;
		SDL_Color c = on ? ui_col(th->on_accent, 255) : UI_TEXT_SOFT;

		line_fit(r, i < p->nalb ? p->alb[i].name : T(S_KEYBOARD_DONE), x0 + 24, cy, x1 - x0 - 110, 37, 31, -1, c);
		if (i < p->nalb) ds_switch(r, x1 - 44, cy, 32, UI_GLYPH_CHECK, p->tick[i]);
	}
}

static int ticked(const pages *p)
{
	int n = 0;

	for (int i = 0; i < p->nalb; i++) n += p->tick[i];
	return n;
}

static void account_line(pages *p, char *out, size_t n)
{
	char at[IMM_URL_MAX];

	if (p->photos >= 0) {
		int k = snprintf(out, n, "%s \xc2\xb7 ", p->name);

		snprintf(out + k, n - (size_t)k, TN(S_IMMICH_PHOTOS, (int)p->photos), (int)p->photos);
		return;
	}
	imm_url_short(p->url, at, sizeof at);
	snprintf(out, n, "%s \xc2\xb7 %s", p->name, at);
}

static void page_draw(pages *p)
{
	app *a = p->a;
	unsigned now = anim_now();
	ds_page_frame pf = page_top(a, p->page == P_FAIL ? 0.0f : 1.0f);
	const char *head = NAME, *sub = NULL, *line = NULL, *K[3] = { "B" }, *W[3] = { T(S_GAMES_BACK) };
	char words[512], at[3][IMM_URL_MAX], key[160], keyline[256], stat[160];
	int nk = 1;
	ui_glyph g;

	switch (p->page) {
	case P_INTRO:
		sub = T(S_IMMICH_INTRO_SUB);
		body_line(p, &pf, 0, UI_GLYPH_CLOUD_UP, T(S_IMMICH_INTRO_BACKUP));
		body_line(p, &pf, 1, UI_GLYPH_PICTURE, T(S_IMMICH_INTRO_PHOTOS));
		body_line(p, &pf, 2, UI_GLYPH_KEY, T(S_IMMICH_INTRO_ONCE));
		line = T(S_IMMICH_INTRO_OFF);
		K[nk] = "A", W[nk++] = T(S_KEYHINT_CONNECT);
		break;
	case P_FIND:
		if (p->looking) {
			waiting_text(p, T(S_IMMICH_LOOKING), words, sizeof words);
			sub = words;
			line = T(S_IMMICH_LOOKING_LINE);
		} else {
			tile t[4];
			int n = 0;

			sub = T(S_IMMICH_FOUND);
			for (int i = 0; i < p->nfound && i < 2; i++) {
				imm_url_short(p->found[i], at[i], sizeof at[i]);
				t[n++] = (tile){ at[i], T(S_IMMICH_FOUND_HERE), SPR_SERVER };
			}
			t[n++] = (tile){ T(S_IMMICH_ANOTHER), T(S_IMMICH_ANOTHER_SUB), SPR_ADDRESS };
			tiles_draw(p, &pf, t, n);
			line = T(S_IMMICH_GREETING);
			K[nk] = "A", W[nk++] = T(S_KEYHINT_CHOOSE);
		}
		break;
	case P_WAIT:
		waiting_text(p, T(S_PANEL_SIGNING_IN), words, sizeof words);
		sub = words;
		line = T(S_IMMICH_SIGNING_LINE);
		W[0] = T(S_KEYHINT_STOP);
		break;
	case P_ASK_ALBUMS:
		head = T(S_IMMICH_PICK);
		waiting_text(p, T(S_ALBUM_READING), words, sizeof words);
		sub = words;
		break;
	case P_SHOW: {
		const tile t[3] = { { T(S_IMMICH_ALL), T(S_IMMICH_ALL_SUB), SPR_ALL }, { T(S_IMMICH_SOME), T(S_IMMICH_SOME_SUB), SPR_SOME },
		                    { T(S_IMMICH_NONE), T(S_IMMICH_NONE_SUB), SPR_NONE } };

		head = T(S_IMMICH_SHOW);
		account_line(p, words, sizeof words);
		sub = words;
		tiles_draw(p, &pf, t, 3);
		line = T(S_IMMICH_SHOW_LINE);
		K[nk] = "A", W[nk++] = T(S_KEYHINT_CHOOSE);
		break;
	}
	case P_PICK:
		head = T(S_IMMICH_PICK);
		if (p->nalb) {
			snprintf(words, sizeof words, "%d / %d", ticked(p), p->nalb);
			sub = words;
			pick_draw(p, &pf, now);
			K[nk] = "A", W[nk++] = p->sel < p->nalb ? T(S_KEYHINT_CHOOSE) : T(S_KEYBOARD_DONE);
		} else {
			sub = T(S_IMMICH_PICK_NONE);
		}
		break;
	case P_BACKUP: {
		int files = immichd_to_send();
		const tile t[2] = { { T(S_IMMICH_SEND), files > 0 ? words : T(S_IMMICH_SEND_AFTER), SPR_SEND }, { T(S_IMMICH_NOT_NOW), T(S_IMMICH_NOT_NOW_SUB), SPR_KEEP } };

		head = T(S_IMMICH_BACK_UP);
		snprintf(words, sizeof words, T(S_IMMICH_SEND_NOW), files);
		sub = T(S_IMMICH_SEND_WHERE);
		tiles_draw(p, &pf, t, 2);
		line = T(S_IMMICH_SHOW_LINE);
		K[nk] = "A", W[nk++] = T(S_KEYHINT_CHOOSE);
		break;
	}
	case P_DONE:
		head = T(S_IMMICH_CONNECTED);
		imm_url_short(p->url, at[0], sizeof at[0]);
		snprintf(words, sizeof words, "%s \xc2\xb7 %s", p->name, at[0]);
		sub = words;
		immich_status_words(stat, sizeof stat, &g);
		body_line(p, &pf, 0, UI_GLYPH_CLOUD_UP, stat[0] ? stat : T(S_IMMICH_ST_OFF));
		body_line(p, &pf, 1, UI_GLYPH_PICTURE, T(immichd_shows() == IMMICHD_ALL ? S_IMMICH_SHOWS_ALL : immichd_shows() == IMMICHD_SOME ? S_IMMICH_SHOWS_SOME : S_IMMICH_SHOWS_NONE));
		immichd_key_name(key, sizeof key);
		snprintf(keyline, sizeof keyline, T(S_IMMICH_KEY_NAME), key);
		body_line(p, &pf, 2, UI_GLYPH_KEY, keyline);
		line = T(S_IMMICH_KEY_LINE);
		K[0] = "A", W[0] = T(S_KEYBOARD_DONE);
		break;
	case P_FAIL: {
		static const struct { immichd_job why; str_id head, todo; ui_glyph g; } F[] = {
			{ IMMICHD_J_NO_ANSWER, S_IMMICH_NO_ANSWER, S_IMMICH_NO_ANSWER_DO, UI_GLYPH_CLOUD_OFF },
			{ IMMICHD_J_WRONG, S_IMMICH_WRONG, S_IMMICH_WRONG_DO, UI_GLYPH_KEY },
			{ IMMICHD_J_OLD, S_IMMICH_OLD, S_IMMICH_OLD_DO, UI_GLYPH_CLOUD_OFF },
			{ IMMICHD_J_BAD_LOCK, S_IMMICH_LOCK, S_IMMICH_LOCK_DO, UI_GLYPH_KEY },
			{ IMMICHD_J_NOT_IMMICH, S_IMMICH_NOT_IMMICH, S_IMMICH_NO_ANSWER_DO, UI_GLYPH_CLOUD_OFF },
			{ IMMICHD_J_REFUSED, S_IMMICH_REFUSED, S_IMMICH_REFUSED_DO, UI_GLYPH_CLOUD_OFF },
		};
		size_t i = 0;

		while (i < sizeof F / sizeof *F - 1 && F[i].why != p->why) i++;
		head = T(F[i].head);
		imm_url_short(p->url, at[0], sizeof at[0]);
		sub = at[0];
		if (p->why == IMMICHD_J_OLD) {
			char v[24];

			immichd_server_version(v, sizeof v);
			snprintf(words, sizeof words, T(F[i].todo), v[0] ? v : "1");
		} else {
			snprintf(words, sizeof words, "%s", T(F[i].todo));
		}
		body_line(p, &pf, 0, F[i].g, words);
		line = T(S_IMMICH_NOTHING_CHANGED);
		K[nk] = "A", W[nk++] = T(S_UPDATE_TRY_AGAIN);
		break;
	}
	}
	ds_page_head(a->r, &pf, DS_HEAD_SUB, head, sub, UI_GLYPH_COUNT, now);
	if (line) line_fit(a->r, line, ZYPEROS_SCREEN_W / 2, pf.line_y, pf.x1 - pf.x0, 28, 24, 0, UI_TEXT_SOFT);
	ds_page_foot(a->r, &pf, K, W, nk, DS_PAGE_FOOT_GAP, DS_PAGE_FOOT_GAP_TIGHT);
	ds_pop_draw(a->r, plat_now_ms());
}

static void page_base(app *a, void *ctx)
{
	(void)a;
	page_draw(ctx);
}

/* ---- what a press does ------------------------------------------------------- */

static void wipe(char *s, size_t n)
{
	volatile char *v = s;

	while (n--) *v++ = 0;
}

/* The server's address typed: false when it was left */
static bool type_address(pages *p)
{
	app *a = p->a;

	for (;;) {
		kb_result k;

		kb_placeholder_next("photos.example.com");
		k = keyboard_prompt(a, T(S_IMMICH_ADDRESS), p->typed, (int)sizeof p->typed);
		if (k == KB_POWER) { power_off(a); return false; }
		if (k != KB_ACCEPT || !a->running) return false;
		if (imm_url(p->typed, p->url, sizeof p->url)) return true;
		uisound_play(DS_SOUND_DENY);
		result_message(a, NAME, T(S_IMMICH_ADDRESS_BAD));
		if (!a->running || g_menu_closing) return false;
	}
}

/* The email and the password, on one keyboard, and the sign-in begun: false
 * when they were left */
static bool type_account(pages *p)
{
	char pass[128] = "", wifi[IMMICHD_WIFI_MAX];
	kb_field f[2] = { { T(S_IMMICH_EMAIL), p->email, (int)sizeof p->email, NULL }, { T(S_PANEL_PASSWORD), pass, (int)sizeof pass, imm_url_plain(p->url) ? T(S_IMMICH_NO_LOCK) : NULL } };
	kb_result k;
	bool go_on;

	k = keyboard_prompt_fields(p->a, f, 2);
	go_on = k == KB_ACCEPT && p->a->running && p->email[0] && pass[0];
	if (go_on) immichd_sign_in(p->url, p->email, pass, wifi_name(wifi, sizeof wifi));
	wipe(pass, sizeof pass);
	if (k == KB_POWER) power_off(p->a);
	return go_on;
}

static void look_for_it(pages *p)
{
	go(p, P_FIND);
	p->looking = true;
	p->nfound = 0;
	immichd_find();
}

/* The keyboard, then the sign-in; left, back to what the search found */
static void ask_account(pages *p)
{
	char wifi[IMMICHD_WIFI_MAX];

	/* A server with no lock is used only on the Wi-Fi it is signed in on: on
	 * a network with no name it would connect, and never be used */
	if (imm_url_plain(p->url) && !wifi_name(wifi, sizeof wifi)[0]) {
		uisound_play(DS_SOUND_DENY);
		result_message(p->a, NAME, T(S_MENU_NEEDS_WIFI));
		go(p, p->nfound ? P_FIND : P_INTRO);
		return;
	}
	if (type_account(p)) go(p, P_WAIT);
	else if (p->nfound) go(p, P_FIND);
	else go(p, P_INTRO);
}

static void ask_address(pages *p)
{
	if (type_address(p)) ask_account(p);
	else if (p->nfound) go(p, P_FIND);
	else go(p, P_INTRO);
}

static bool albums_take(pages *p)
{
	if (!p->alb && (!(p->alb = calloc(PICK_MAX, sizeof *p->alb)) || !(p->tick = calloc(PICK_MAX, sizeof *p->tick)))) return false;
	p->nalb = immichd_albums(p->alb, PICK_MAX);
	if (p->nalb < 0) { p->nalb = 0; return false; }
	for (int i = 0; i < p->nalb; i++) p->tick[i] = p->was_on && immichd_chosen(p->alb[i].id);
	return true;
}

/* What shows is chosen, and with a new account whether its backup is on:
 * kept, and with a new account the account too */
static bool keep(pages *p, immichd_show s, bool backup)
{
	char (*id)[IMM_ID_MAX] = calloc(PICK_MAX, sizeof *id);
	int n = 0;

	if (!id) return false;
	for (int i = 0; s == IMMICHD_SOME && i < p->nalb; i++)
		if (p->tick[i]) memcpy(id[n++], p->alb[i].id, IMM_ID_MAX);
	if (p->was_on) immichd_set_shows(s, (const char (*)[IMM_ID_MAX])id, n);
	else immichd_connect(s, (const char (*)[IMM_ID_MAX])id, n, backup);
	free(id);
	return true;
}

/* What shows is chosen; false when that was all, and the pages close. An
 * account that is new here is asked about its backup first: nothing of the
 * card is sent before that answer. */
static bool chosen(pages *p, immichd_show s)
{
	if (!p->was_on && immichd_to_send() >= 0) {
		p->show = s;
		go(p, P_BACKUP);
		return true;
	}
	keep(p, s, false);
	if (p->was_on) return false;
	go(p, P_DONE);
	return true;
}

/* The tile beside it, of `n` */
static void tile_step(pages *p, int side, int n)
{
	in_state *in = &p->a->in;
	int to = p->sel + side;

	if (to < 0 || to >= n) {
		if (in->pressed[IN_LEFT] || in->pressed[IN_RIGHT]) uisound_play(DS_SOUND_EDGE);
		return;
	}
	step_sound(p->a, side < 0 ? IN_LEFT : IN_RIGHT, p->sel, to);
	p->sel = to;
}

static void pick_step(pages *p, in_button b)
{
	ds_page_frame pf = ds_page_frame_of(true);
	int to = list_step_heard(p->a, b, p->nalb + 1, p->sel), seen = rows_seen(&pf);

	if (to == p->sel) return;
	p->fill_from = pf.body_y + (p->sel - p->top) * DS_IMMICH_ROW_H;
	p->fill_at = anim_now();
	p->sel = to;
	if (to < p->top) p->top = to;
	if (to >= p->top + seen) p->top = to - seen + 1;
}

/* This pass's keys; false when the pages close */
static bool page_keys(pages *p)
{
	app *a = p->a;
	in_state *in = &a->in;
	bool ok = in->pressed[IN_ACCEPT], back = in->pressed[IN_BACK];
	int side = in_repeat(in, IN_LEFT) ? -1 : in_repeat(in, IN_RIGHT) ? 1 : 0;

	if (back && p->page != P_DONE) uisound_play(DS_SOUND_BACK);
	switch (p->page) {
	case P_INTRO:
		if (back) return false;
		if (!ok) return true;
		if (!online()) {
			uisound_play(DS_SOUND_DENY);
			result_message(a, NAME, T(S_PANEL_NEEDS_WIFI));
			return true;
		}
		uisound_play(DS_SOUND_ACCEPT);
		look_for_it(p);
		return true;
	case P_FIND: {
		int n = (p->nfound < 2 ? p->nfound : 2) + 1;

		if (back) { go(p, P_INTRO); return true; }
		if (p->looking) return true;
		if (side) {
			tile_step(p, side, n);
		} else if (ok) {
			uisound_play(DS_SOUND_ACCEPT);
			if (p->sel == n - 1) { ask_address(p); return true; }
			snprintf(p->url, sizeof p->url, "%s", p->found[p->sel]);
			ask_account(p);
		}
		return true;
	}
	case P_WAIT:
	case P_ASK_ALBUMS:
		if (back) immichd_job_stop();
		return true;
	case P_SHOW:
		if (back) {
			if (p->was_on) return false;
			/* Not wanted after all: the key it made goes again */
			immichd_forget();
			go(p, P_INTRO);
			return true;
		}
		if (side) {
			tile_step(p, side, 3);
		} else if (ok) {
			uisound_play(DS_SOUND_ACCEPT);
			if (p->sel == 1) {
				if (p->was_on && immichd_away()) { home_message(a); return true; }
				if (p->was_on) { immichd_albums_ask(); go(p, P_ASK_ALBUMS); }
				else { albums_take(p); go(p, P_PICK); }
				p->top = 0;
				return true;
			}
			return chosen(p, p->sel == 0 ? IMMICHD_ALL : IMMICHD_NONE);
		}
		return true;
	case P_PICK:
		if (back) { go(p, P_SHOW); p->sel = 1; return true; }
		if (in_repeat(in, IN_UP) || in_repeat(in, IN_DOWN)) {
			if (p->nalb) pick_step(p, in_repeat(in, IN_UP) ? IN_UP : IN_DOWN);
		} else if ((ok && p->sel == p->nalb) || in->pressed[IN_START]) {
			/* None ticked is None, which has a tile of its own */
			if (!ticked(p)) { uisound_play(DS_SOUND_DENY); return true; }
			uisound_play(DS_SOUND_ACCEPT);
			return chosen(p, IMMICHD_SOME);
		} else if (ok) {
			p->tick[p->sel] = !p->tick[p->sel];
			uisound_play(DS_SOUND_ACCEPT);
		}
		return true;
	case P_BACKUP:
		if (back) {
			/* To what was chosen, as it was left */
			go(p, p->show == IMMICHD_SOME ? P_PICK : P_SHOW);
			p->sel = p->show == IMMICHD_SOME ? p->nalb : (int)p->show;
		} else if (side) {
			tile_step(p, side, 2);
		} else if (ok) {
			uisound_play(DS_SOUND_ACCEPT);
			keep(p, p->show, p->sel == 0);
			go(p, P_DONE);
		}
		return true;
	case P_DONE:
		if (!ok && !back) return true;
		uisound_play(DS_SOUND_ACCEPT);
		return false;
	case P_FAIL:
		if (back) { go(p, P_INTRO); return true; }
		if (!ok) return true;
		uisound_play(DS_SOUND_ACCEPT);
		/* From where it went wrong, with what was typed */
		if (p->why == IMMICHD_J_WRONG || p->why == IMMICHD_J_REFUSED) ask_account(p);
		else if (p->typed[0]) ask_address(p);
		else look_for_it(p);
		return true;
	}
	return true;
}

/* What came by itself: the search's end, the sign-in's */
static void page_news(pages *p)
{
	if (p->page == P_FIND && p->looking) {
		p->nfound = immichd_found(p->found, 3, &p->looking);
		if (!p->looking && !p->nfound) ask_address(p);
	} else if (p->page == P_WAIT) {
		immichd_job j = immichd_job_now();

		if (j == IMMICHD_J_WORKING) return;
		if (j == IMMICHD_J_DONE) {
			immichd_signed(p->name, sizeof p->name, &p->photos);
			uisound_play(DS_SOUND_ACCEPT);
			go(p, P_SHOW);
			if (immichd_on()) p->sel = (int)immichd_shows();
		} else if (j == IMMICHD_J_STOPPED) {
			go(p, P_INTRO);
		} else {
			uisound_play(DS_SOUND_DENY);
			go(p, P_FAIL);
			p->why = j;
		}
	} else if (p->page == P_ASK_ALBUMS) {
		immichd_job j = immichd_job_now();

		if (j == IMMICHD_J_WORKING) return;
		if (j == IMMICHD_J_DONE && albums_take(p)) {
			go(p, P_PICK);
			return;
		}
		go(p, P_SHOW);
		p->sel = 1;
		if (j == IMMICHD_J_STOPPED) return;
		uisound_play(DS_SOUND_DENY);
		result_message(p->a, NAME, T(S_IMMICH_NO_ANSWER_DO));
	}
}

#ifdef ZYPEROS_DESK
static void page_note(const pages *p)
{
	static const char *const WORD[] = { "Immich", "Immich Find", "Immich Signing In", "Immich Show", "Immich Albums", "Immich Pick", "Immich Back Up", "Immich Connected", "Immich Failed" };
	static const char *const SHOW[] = { "all", "some", "none" };
	char at[IMM_URL_MAX] = "";

	if (p->page == P_FIND && !p->looking && p->sel < p->nfound) imm_url_short(p->found[p->sel], at, sizeof at);
	desk_note_focus(p->page == P_FIND && p->looking ? "Immich Looking" : WORD[p->page], p->sel,
	                p->page == P_SHOW ? SHOW[p->sel] : p->page == P_BACKUP ? p->sel ? "not now" : "back up" : p->page == P_PICK ? p->sel < p->nalb ? p->alb[p->sel].name : "Done"
	                : p->page == P_FIND ? at[0] ? at : p->looking ? "" : "another" : "");
}
#endif

/* The pages from `at` until they close */
static void pages_run(app *a, page_no at)
{
	pages *p = calloc(1, sizeof *p);
	void (*was_page)(app *, void *) = g_base_page;
	void *was_ctx = g_base_ctx;
	bool going = true;
	int base;

	if (!p) return;
	p->a = a;
	p->photos = -1;
	p->was_on = at == P_SHOW;
	if (immichd_on()) {
		immichd_url(p->url, sizeof p->url);
		immichd_name(p->name, sizeof p->name);
	}
	go(p, at);
	if (at == P_SHOW) p->sel = (int)immichd_shows();
	base = panel_base();
	g_base_page = page_base;
	g_base_ctx = p;
	/* Signed out by the server: the keyboard at once, for the same one */
	if (at == P_WAIT) going = type_account(p);
	while (going && !want_quit && a->running) {
		plat_input_poll(&a->in);
		wifi_look();
		mp4_poll();
		aout_apply(false);
		if (a->in.quit_requested) { a->running = false; break; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) { power_off(a); break; }
		levels_keys(&a->in, BOOST_HIDE);
		if (menu_leaving(a) && menu_closing()) break;
		if (!page_keys(p)) break;
		if (g_menu_closing || !a->running) break;
		page_news(p);
		if (g_menu_closing || !a->running) break;
		tick_tint(a);
		tick_theme(a);
		page_draw(p);
#ifdef ZYPEROS_DESK
		page_note(p);
#endif
		panel_leave_draw(a, 0);
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(16);
	}
	/* However it was left (B, MENU, POWER, a launcher that ends): a key made
	 * and not kept goes again. Nothing where there is none, as when these
	 * are the settings' pages of an account that is connected. */
	immichd_forget();
	mm_close(base, anim_now(), 0, g_menu_closing);
	g_base_page = was_page;
	g_base_ctx = was_ctx;
	for (int i = 0; i < SPR_N; i++)
		if (p->spr[i]) SDL_DestroyTexture(p->spr[i]);
	free(p->alb);
	free(p->tick);
	free(p);
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
}

/* ---- the settings --------------------------------------------------------------- */

enum { ROW_ACCOUNT, ROW_BACKUP, ROW_STATUS, ROW_NOW, ROW_SHOW, ROW_OFF, SET_ROWS };
typedef struct {
	unsigned char sound[SET_ROWS];
	char name[IMM_NAME_MAX], status[160];
} settings;

static bool signed_out(void)
{
	int done, total;

	return immichd_status(&done, &total) == IMMICHD_SIGN_IN;
}

static int set_build(void *ctx, menu_row *rows, int max, const char **heading)
{
	static const str_id SHOW[] = { S_IMMICH_ALL, S_IMMICH_SOME, S_IMMICH_NONE };
	settings *s = ctx;
	ui_glyph g;

	(void)max;
	*heading = NAME;
	/* Disconnect's end: nothing is left to set */
	if (!immichd_on()) return 0;
	immichd_name(s->name, sizeof s->name);
	immich_status_words(s->status, sizeof s->status, &g);
	memset(s->sound, 0, sizeof s->sound);
	s->sound[ROW_ACCOUNT] = signed_out() ? 0 : MENU_SND_NO_A;
	s->sound[ROW_BACKUP] = MENU_SND_RING;
	s->sound[ROW_STATUS] = 0;
	rows[ROW_ACCOUNT] = (menu_row){ T(S_SYSMENU_SS_ACCOUNT), signed_out() ? T(S_SYSMENU_SIGN_IN_AGAIN) : s->name, true };
	rows[ROW_BACKUP] = (menu_row){ T(S_IMMICH_BACK_UP), immichd_backup() ? T(S_MENU_ON_TITLE) : T(S_MENU_OFF_TITLE), true };
	rows[ROW_STATUS] = (menu_row){ T(S_SYSMENU_STATUS), s->status[0] ? s->status : T(S_MENU_OFF_TITLE), true };
	rows[ROW_NOW] = (menu_row){ T(S_IMMICH_BACK_UP_NOW), NULL, immichd_backup() };
	rows[ROW_SHOW] = (menu_row){ T(S_IMMICH_PHOTOS_HERE), T(SHOW[immichd_shows()]), true };
	rows[ROW_OFF] = (menu_row){ T(S_KEYHINT_DISCONNECT), NULL, true };
	return SET_ROWS;
}

/* The key taken off the server while the panel says so, then what came of it */
static void disconnect(app *a)
{
	char key[160], said[360];

	immichd_key_name(key, sizeof key);
	immichd_disconnect();
	while (immichd_job_now() == IMMICHD_J_WORKING && a->running && !want_quit) {
		wifi_look();
		wait_panel(a, NAME, T(S_IMMICH_DISCONNECTING));
		plat_input_poll(&a->in);
		ui_frame_rest(50);
	}
	if (immichd_job_now() == IMMICHD_J_NO_ANSWER) {
		snprintf(said, sizeof said, T(S_IMMICH_KEY_LEFT), key);
		result_message(a, NAME, said);
	} else {
		uisound_play(DS_SOUND_ACCEPT);
		ds_pop_say(-1, T(S_IMMICH_DISCONNECTED), plat_now_ms());
	}
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
}

/* On another network than an account with no lock is kept to: why nothing
 * goes, and where it does */
static void home_message(app *a)
{
	char home[IMMICHD_WIFI_MAX], said[360];

	immichd_home(home, sizeof home);
	snprintf(said, sizeof said, T(S_IMMICH_WHY_HOME), home[0] ? home : "-");
	result_message(a, NAME, said);
}

/* A on Status: what can be done about it, or why it is so */
static void status_open(app *a)
{
	char q[256], name[IMM_NAME_MAX];
	int d, t;

	switch (immichd_status(&d, &t)) {
	case IMMICHD_OTHER_CARD:
		immichd_name(name, sizeof name);
		cq_text(CQ_IMMICH_CARD, q, sizeof q, name);
		if (confirm_ask(a, CQ_IMMICH_CARD, q)) immichd_take_card();
		break;
	case IMMICHD_SIGN_IN: pages_run(a, P_WAIT); break;
	case IMMICHD_NOT_TAKEN: result_message(a, NAME, T(S_IMMICH_WHY_NOT_TAKEN)); break;
	case IMMICHD_AWAY: home_message(a); break;
	case IMMICHD_NO_SERVER: result_message(a, NAME, T(S_IMMICH_WHY_SERVER)); break;
	default: uisound_play(DS_SOUND_DENY); break;
	}
}

static menu_result set_key(app *a, void *ctx, in_button key, int sel)
{
	(void)ctx;
	if (sel == ROW_BACKUP && (key == IN_LEFT || key == IN_RIGHT || key == IN_ACCEPT)) {
		immichd_set_backup(!immichd_backup());
		return MENU_CHANGED;
	}
	if (key != IN_ACCEPT) return MENU_STAY;
	switch (sel) {
	case ROW_ACCOUNT:
		if (signed_out()) pages_run(a, P_WAIT);
		break;
	case ROW_STATUS: status_open(a); break;
	case ROW_NOW:
		if (!immichd_backup()) return MENU_STAY;
		if (!online()) { uisound_play(DS_SOUND_DENY); result_message(a, NAME, T(S_PANEL_NEEDS_WIFI)); break; }
		if (immichd_away()) { uisound_play(DS_SOUND_DENY); home_message(a); break; }
		immichd_now();
		break;
	case ROW_SHOW: pages_run(a, P_SHOW); break;
	case ROW_OFF: {
		char q[256];

		cq_text(CQ_IMMICH_DISCONNECT, q, sizeof q);
		if (!confirm_ask(a, CQ_IMMICH_DISCONNECT, q)) break;
		disconnect(a);
		return MENU_DONE;
	}
	default: break;
	}
	return MENU_CHANGED;
}

static void row_open(app *a)
{
	static settings s;

	if (!immich_row_live()) {
		uisound_play(DS_SOUND_DENY);
		result_message(a, NAME, T(S_PANEL_NEEDS_WIFI));
		return;
	}
	if (!immichd_on()) {
		pages_run(a, P_INTRO);
		if (!immichd_on() || g_menu_closing || !a->running) return;
	}
	memset(&s, 0, sizeof s);
	immichd_look();
	menu_run(a, &(menu_style){ .accent = MENU_ZYPEROS, .fixed_w = menu_std_width(a), .sound = s.sound }, set_build, set_key, &s);
}

void immich_row_open(app *a)
{
	bool was = immichd_on() && immichd_shows() != IMMICHD_NONE;

	row_open(a);
	/* Album comes to the home with the server's photos, and goes with them
	 * from a card that has no picture. Album's own page sees to it itself. */
	if (!g_base_page && a->running && was != (immichd_on() && immichd_shows() != IMMICHD_NONE)) refresh_shots_shelf(a);
}

/* ---- shots ------------------------------------------------------------------------ */

bool immich_shot(app *a, const char *k)
{
	static pages p;
	static const struct { const char *kind; page_no page; immichd_job why; } PAGE[] = {
		{ "intro", P_INTRO, 0 }, { "looking", P_FIND, 0 }, { "found", P_FIND, 0 }, { "keyboard", P_FIND, 0 }, { "signing", P_WAIT, 0 }, { "show", P_SHOW, 0 }, { "show-one", P_SHOW, 0 },
		{ "pick", P_PICK, 0 }, { "pick-none", P_PICK, 0 }, { "backup", P_BACKUP, 0 }, { "backup-none", P_BACKUP, 0 }, { "connected", P_DONE, 0 }, { "fail-no-answer", P_FAIL, IMMICHD_J_NO_ANSWER },
		{ "fail-wrong", P_FAIL, IMMICHD_J_WRONG }, { "fail-old", P_FAIL, IMMICHD_J_OLD }, { "fail-lock", P_FAIL, IMMICHD_J_BAD_LOCK },
		{ "fail-not-immich", P_FAIL, IMMICHD_J_NOT_IMMICH }, { "fail-refused", P_FAIL, IMMICHD_J_REFUSED },
	};

	if (!strncmp(k, "row-", 4) || !strncmp(k, "tab-", 4)) return false;
	/* What is said in a message, and in a pop-up */
	if (!strncmp(k, "said-", 5)) {
		static const struct { const char *kind; str_id id; bool pop; } S[] = {
			{ "address", S_IMMICH_ADDRESS_BAD, false }, { "not-taken", S_IMMICH_WHY_NOT_TAKEN, false }, { "no-server", S_IMMICH_WHY_SERVER, false },
			{ "home", S_IMMICH_WHY_HOME, false }, { "key-left", S_IMMICH_KEY_LEFT, false }, { "not-saved", S_IMMICH_NOT_SAVED, false }, { "disconnecting", S_IMMICH_DISCONNECTING, false },
			{ "disconnected", S_IMMICH_DISCONNECTED, true }, { "saved", S_IMMICH_SAVED, true }, { "video", S_IMMICH_VIDEO, true },
		};

		for (size_t i = 0; i < sizeof S / sizeof *S; i++) {
			char key[160], said[400];

			if (strcmp(k + 5, S[i].kind)) continue;
			if (S[i].id == S_IMMICH_WHY_HOME) immichd_home(key, sizeof key);
			else immichd_key_name(key, sizeof key);
			snprintf(said, sizeof said, T(S[i].id), key);
			draw_shelf(a);
			if (S[i].pop) {
				static bool once;

				if (!once) ds_pop_say(-1, said, plat_now_ms() - 600);
				once = true;
				ds_pop_draw(a->r, plat_now_ms());
			} else {
				ui_scrim(a->r, 0);
				result_preview(a, NAME, said);
			}
		}
		return true;
	}
	if (!strncmp(k, "settings", 8)) {
		static settings s;
		menu_row rows[SET_ROWS];
		const char *heading;
		int n = set_build(&s, rows, SET_ROWS, &heading);

		draw_shelf(a);
		ui_scrim(a->r, 0);
		menu_draw(a, heading, rows, n, ROW_STATUS, menu_std_width(a), MENU_ZYPEROS);
		return true;
	}
	for (size_t i = 0; i < sizeof PAGE / sizeof *PAGE; i++) {
		if (strcmp(k, PAGE[i].kind)) continue;
		if (!p.a) {
			p.a = a;
			go(&p, PAGE[i].page);
			p.why = PAGE[i].why;
			immichd_url(p.url, sizeof p.url);
			immichd_signed(p.name, sizeof p.name, &p.photos);
			p.nfound = immichd_found(p.found, 3, &p.looking);
			p.looking = !strcmp(k, "looking");
			albums_take(&p);
			if (!strcmp(k, "pick-none")) p.nalb = 0;
			for (int j = 0; j < p.nalb; j++) p.tick[j] = j < 2;
			p.sel = PAGE[i].page == P_PICK && p.nalb ? 1 : 0;
		}
		page_draw(&p);
		if (!strcmp(k, "keyboard")) {
			kb_placeholder_next(T(S_IMMICH_NO_LOCK));
			ui_scrim(a->r, 0);
			kb_preview(a->r, T(S_PANEL_PASSWORD), "", 0, 2, 4);
		}
		return true;
	}
	return false;
}
