/* SPDX-License-Identifier: GPL-3.0-only */
/* Album's Shortcuts page. See src/albumkeys_screen.h. */
#include "albumkeys_screen.h"

#include "confirmq.h"
#include "db.h"
#include "home.h"
#include "i18n.h"
#include "menu.h"
#include "panel.h"
#include "ui.h"
#include "uisound.h"
#include "aout_route.h"
#include "zyperdraw.h"

#include <stdio.h>
#include <string.h>

#define KEYS_KEY "album.keys"
/* The button waited for, as large as the Hotkeys list's */
#define WAIT_GLYPH 112
#define WAIT_H (WAIT_GLYPH + DS_GRID * 8)

static const str_id ACT[ABK_ACTS] = { S_ALBUM_ZOOM_OUT, S_ALBUM_ZOOM_IN, S_ALBUM_KEY_PREV, S_ALBUM_KEY_NEXT };

typedef struct {
	abk_keys *k;
	char val[ABK_ACTS][16];
	unsigned vcol[ABK_ACTS + 2];
	menu_style st;
} keys_page;

void album_keys_load(abk_keys *k)
{
	char s[64];

	db_get_str(db_dev(), KEYS_KEY, s, sizeof s, "");
	abk_read(k, s);
}

static void keep(const abk_keys *k)
{
	char s[64];

	abk_text(k, s, sizeof s);
	db_set_str(db_dev(), KEYS_KEY, s);
	fprintf(stderr, "album: shortcuts %s\n", s);
}

static int build(void *ctx, menu_row *rows, int max, const char **heading)
{
	keys_page *p = ctx;
	abk_keys ships;

	(void)max;
	abk_default(&ships);
	*heading = T(S_ALBUM_SHORTCUTS);
	for (int i = 0; i < ABK_ACTS; i++) {
		snprintf(p->val[i], sizeof p->val[i], "%s%s", MENU_KEYS_MARK, abk_name(p->k->key[i]));
		rows[i] = (menu_row){ T(ACT[i]), p->val[i], true };
		p->vcol[i] = p->k->key[i] != ships.key[i] ? 1u : 0u;
	}
	rows[ABK_ACTS] = MENU_RULE;
	rows[ABK_ACTS + 1] = (menu_row){ T(S_ALBUM_KEYS_RESET), "", true };
	return ABK_ACTS + 2;
}

static void wait_header(app *a, const SDL_Rect *r)
{
	TTF_Font *f = ui_font(UI_F_LABEL);

	ui_text(a->r, f, T(S_ALBUM_KEY_WAIT), r->x + r->w / 2, ui_cap_y(f, r->y + r->h / 2), 0, UI_TEXT_DIM);
}

static void wait_draw(app *a, const char *heading, float k)
{
	menu_row rows[2] = { MENU_NOTE(T(S_ALBUM_KEY_WHICH)), MENU_NOTE(T(S_ALBUM_KEY_BACK)) };
	menu_style st = { .accent = MENU_ZYPEROS, .fixed_w = menu_most_w(), .header = wait_header, .header_h = WAIT_H };

	draw_shelf(a);
	ui_scrim_k(a->r, 0, k);
	menu_draw_styled(a, &st, heading, rows, 2, -1);
}

/* The button pressed for `act`, or IN_NONE: B, MENU or POWER */
static in_button wait_key(app *a, abk_act act)
{
	in_button got = IN_NONE;
	int lv = panel_open();
	bool done = false;
	float k;

	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	while (!done && !want_quit && a->running) {
		plat_input_poll(&a->in);
		ui_sounds_follow();
		if (a->in.quit_requested) { a->running = false; break; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) { power_off(a); break; }
		if (a->in.pressed[IN_BACK] || a->in.pressed[IN_MENU]) {
			uisound_play(DS_SOUND_BACK);
			break;
		}
		for (int b = 0; b < IN_COUNT && !done; b++) {
			if (!a->in.pressed[b]) continue;
			if (abk_can((in_button)b)) {
				got = (in_button)b;
				done = true;
				uisound_play(DS_SOUND_ACCEPT);
			} else {
				uisound_play(DS_SOUND_DENY);
			}
		}
		if (!panel_frame(a, lv, &k)) continue;
		tick_theme(a);
		wait_draw(a, T(ACT[act]), k);
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(8);
	}
	panel_close(a, lv, !a->running);
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	return got;
}

static menu_result key(app *a, void *ctx, in_button b, int sel)
{
	keys_page *p = ctx;
	in_button got;
	int other;

	if (b != IN_ACCEPT) return MENU_STAY;
	if (sel == ABK_ACTS + 1) {
		abk_default(p->k);
		keep(p->k);
		return MENU_CHANGED;
	}
	if (sel < 0 || sel >= ABK_ACTS) return MENU_STAY;
	got = wait_key(a, (abk_act)sel);
	if (got == IN_NONE || got == p->k->key[sel]) return MENU_STAY;
	if ((other = abk_of(p->k, got)) >= 0) {
		char q[320];

		cq_text(CQ_ALBUM_SWAP, q, sizeof q, abk_name(got), T(ACT[sel]), T(ACT[other]), abk_name(p->k->key[sel]));
		if (!confirm_ask(a, CQ_ALBUM_SWAP, q)) return MENU_STAY;
	}
	abk_give(p->k, (abk_act)sel, got);
	keep(p->k);
	return MENU_CHANGED;
}

static void page_init(keys_page *p, abk_keys *k)
{
	memset(p, 0, sizeof *p);
	p->k = k;
	p->st.accent = MENU_ZYPEROS;
	p->st.fixed_w = menu_most_w();
	p->st.vcolors = p->vcol;
}

void album_keys_screen(app *a, abk_keys *k)
{
	keys_page p;

	page_init(&p, k);
	menu_run(a, &p.st, build, key, &p);
}

void album_keys_shot(app *a, bool waiting)
{
	static keys_page p;
	static abk_keys k;
	menu_row rows[ABK_ACTS + 2];
	const char *heading;
	int n;

	abk_default(&k);
	/* Two traded, for the changed values' color */
	abk_give(&k, ABK_NEXT, IN_START);
	page_init(&p, &k);
	n = build(&p, rows, ABK_ACTS + 2, &heading);
	ui_scrim(a->r, 0);
	ui_fit_frame();   /* the panel covers the page's words (the host's fit check) */
	if (waiting) menu_draw_styled(a, &(menu_style){ .accent = MENU_ZYPEROS, .fixed_w = menu_most_w(), .header = wait_header,
		                      .header_h = WAIT_H }, T(ACT[ABK_IN]),
		                      (menu_row[]){ MENU_NOTE(T(S_ALBUM_KEY_WHICH)), MENU_NOTE(T(S_ALBUM_KEY_BACK)) }, 2, -1);
	else menu_draw_styled(a, &p.st, heading, rows, n, 1);
}
