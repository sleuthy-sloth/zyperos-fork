/* SPDX-License-Identifier: GPL-3.0-only */
/* See stickcal_screen.h. The measure's rules are src/stickcal.c's; this is
 * its panel, its keys and Try It. */
#include "stickcal_screen.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "aout_route.h"
#include "confirmq.h"
#include "ctltab.h"
#include "design.h"
#include "ds/layout.h"
#include "i18n.h"
#include "keyhints.h"
#include "platform.h"
#include "stickhero.h"
#include "theme.h"
#include "tourdevice.h"
#include "ui.h"
#include "uisound.h"
#include "zyperdraw.h"
#ifdef ZYPEROS_DESK
#include "device/desk.h"
#endif

int shot_sticks_kept = -1;
int shot_stickcal_push[3] = { -1, 0, 0 };
int shot_stickcal_egg;

/* ---- the row ------------------------------------------------------------------- */

bool stickcal_row_calibrated(void)
{
	if (shot_path && shot_sticks_kept >= 0) return shot_sticks_kept > 0;
	return stickcal_kept(db_dev());
}

const char *stickcal_row_value(void)
{
	return T(stickcal_row_calibrated() ? S_STICKS_CALIBRATED : S_CONTROLS_DEFAULT);
}

/* ---- the panel's parts ----------------------------------------------------------- */

/* The body under the two lines: the handheld at its Controls tab pose (the
 * R36S's 252 units tall) beside the gauge, so the panel stands within
 * MENU_AVAIL_H with its keys under it */
#define SC_BODY_H   256
/* Try It: the stand-in game's strip, and the run line, of a full push (the
 * lab's stand-in for an N64 game's: Super Mario 64 walks under it) */
#define SC_STRIP_H  150
#define SC_RUN      SH_RUN
#define SC_TRY_R    84
/* Under this share of full scale the hero stands still (the lab's) */
#define SC_STILL    SH_STILL

typedef enum { SC_MEASURE, SC_TRY } sc_mode;

/* What the panel shows, for its header (menu_style.header has no context) */
static struct {
	sc_mode      mode;
	stickcal_run run;
	int          raw[2][2];       /* the sticks' last reads, x and y */
	uint32_t     now;
	bool         kept;            /* a calibration kept: Y resets while they rest */
	/* the handheld: its lean toward the stick measured, and from where */
	float        yaw_from, yaw_to, pitch_from, pitch_to;
	uint32_t     lean_t0;
	int          lean_stick;
	td_keep      keep;
	/* Try It: the gains of before on, the stick read, the hero */
	bool         before;
	int          try_stick;
	sh_hero      hero;
} g_sc;

void stickcal_lines(const stickcal_run *r, const char **one, const char **two)
{
	switch (r->stage) {
	case SC_REST:
		*one = T(S_STICKS_REST);
		*two = T(S_STICKS_REST_NOTE);
		return;
	case SC_HOLD:
	case SC_DONE:
		*one = T(S_STICKS_HOLD);
		*two = T(r->stick == 0 ? S_STICKS_HOLD_NEXT : S_STICKS_HOLD_SAVE);
		return;
	default:
		*one = T(r->stick == 0 ? S_STICKS_SPIN_LEFT : S_STICKS_SPIN_RIGHT);
		*two = T(S_STICKS_SPIN_NOTE);
		return;
	}
}

void stickcal_gauge_of(const stickcal_run *r, int stick, const int raw[2], uint32_t now,
                       float cx, float cy, float R, ds_gauge *g)
{
	static bool steady[2][STICKCAL_WAYS];
	int w;

	for (w = 0; w < STICKCAL_WAYS; w++) steady[stick][w] = stickcal_way_steady(r, stick, w);
	memset(g, 0, sizeof *g);
	g->cx = cx;
	g->cy = cy;
	g->R = R;
	g->op = 1.0f;
	g->dot = true;
	stickcal_today(r, stick, raw, &g->px, &g->py);
	/* The outline and the marks once the rest is read; the rest's ring
	 * while it is, the hold's while it holds */
	if (r->stage != SC_REST) {
		g->bins = r->rec[stick].bins;
		g->nbins = STICKCAL_BINS;
		g->steady = steady[stick];
		g->marks = true;
	}
	if (r->stage == SC_REST) {
		g->wait = stickcal_rest_fill(r, now);
	} else if (r->stick == stick && (r->stage == SC_HOLD || r->stage == SC_DONE)) {
		g->wait = stickcal_hold_fill(r, now);
		g->wait_hold = true;
	}
}

/* The header's height: two lines, the grid's two steps, the body, and the
 * half pad the panel keeps under a header */
static int header_h(void)
{
	return 2 * ui_font_line(UI_F_META) + 2 * DS_GRID + SC_BODY_H + menu_pad() / 2;
}

/* The handheld beside the gauge, its stick lit, leaning toward it as the
 * Controls tab leans toward a row's keys (ct_lean), turned in **turn** */
static void handheld(app *a, float cx, float cy, int stick, uint32_t now)
{
	const td_model *m = plat_profile()->model;
	const unsigned keys = 1u << (stick ? TD_R3 : TD_L3);
	float yaw, pitch, k;
	td_pose p;

	if (!m) return;
	ct_lean(m, keys, &yaw, &pitch);
	if (g_sc.lean_stick != stick + 1) {
		/* There at once the first time; else from where it is */
		if (!g_sc.lean_stick) {
			g_sc.yaw_from = yaw;
			g_sc.pitch_from = pitch;
		} else {
			k = g_sc.lean_t0 && now - g_sc.lean_t0 < DS_MS_TURN ? ds_turn((float)(now - g_sc.lean_t0) / DS_MS_TURN) : 1.0f;
			g_sc.yaw_from += (g_sc.yaw_to - g_sc.yaw_from) * k;
			g_sc.pitch_from += (g_sc.pitch_to - g_sc.pitch_from) * k;
		}
		g_sc.yaw_to = yaw;
		g_sc.pitch_to = pitch;
		g_sc.lean_t0 = now;
		g_sc.lean_stick = stick + 1;
	}
	k = now - g_sc.lean_t0 < DS_MS_TURN ? ds_turn((float)(now - g_sc.lean_t0) / DS_MS_TURN) : 1.0f;
	if (k < 1.0f) redraw_now();
	memset(&p, 0, sizeof p);
	p.model = m;
	p.cx = cx;
	p.cy = cy;
	p.scale = m->tab.s;
	p.deg = m->tab.deg + g_sc.yaw_from + (g_sc.yaw_to - g_sc.yaw_from) * k;
	p.pitch = g_sc.pitch_from + (g_sc.pitch_to - g_sc.pitch_from) * k;
	p.op = 1.0f;
	p.on[stick ? TD_R3 : TD_L3] = 1.0f;
	g_sc.keep.box = (SDL_Rect){ (int)floorf(cx) - m->keep_tab.l, (int)cy - m->keep_tab.t,
	                            m->keep_tab.w, m->keep_tab.h };
	td_make(a->r, &g_sc.keep, &p);
	td_draw(a->r, &g_sc.keep, &p);
}

static void measure_header(app *a, const SDL_Rect *r)
{
	TTF_Font *f = ui_font(UI_F_META);
	const int line = ui_font_line(UI_F_META), mid = r->x + r->w / 2;
	const int body = r->y + 2 * line + 2 * DS_GRID;
	const int stick = g_sc.run.stage == SC_REST ? 0 : g_sc.run.stick;
	const float side = plat_profile()->model ? (float)DS_CTL_SIDE : 0.0f;
	const char *one, *two;
	ds_gauge g;

	stickcal_lines(&g_sc.run, &one, &two);
	ui_text(a->r, f, one, mid, ui_line_y(UI_F_META, r->y), 0, UI_TEXT);
	ui_text(a->r, f, two, mid, ui_line_y(UI_F_META, r->y + line), 0, UI_TEXT_SOFT);
	if (side > 0.0f) handheld(a, (float)r->x + side / 2, (float)body + SC_BODY_H / 2.0f, stick, g_sc.now);
	stickcal_gauge_of(&g_sc.run, stick, g_sc.raw[stick], g_sc.now,
	                  (float)r->x + side + ((float)r->w - side) / 2, (float)body + SC_BODY_H / 2.0f,
	                  SC_BODY_H / 2.0f - DS_GAUGE_MARGIN, &g);
	ds_gauge_draw(a->r, &g);
}

/* ---- Try It --------------------------------------------------------------------- */

/* The stand-in game's colors: content, not chrome, a sky, hills and a
 * ground of bricks; the hero is Zyper (src/stickhero.h) */
#define TRY_SKY     0x5C94FCu
#define TRY_HILL    0x3CB83Cu
#define TRY_HILL2   0x00A800u
#define TRY_BRICK   0xC84C0Cu
#define TRY_MORTAR  0xFC9838u
#define TRY_GRASS   0x3CB83Cu

static void fill(SDL_Renderer *r, float x, float y, float w, float h, unsigned rgb)
{
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
	SDL_SetRenderDrawColor(r, (Uint8)(rgb >> 16), (Uint8)(rgb >> 8), (Uint8)rgb, 255);
	SDL_RenderFillRectF(r, &(SDL_FRect){ x, y, w, h });
}

static void tri(SDL_Renderer *r, float x0, float y0, float x1, float y1, float x2, float y2, unsigned rgb)
{
	const SDL_Color c = { (Uint8)(rgb >> 16), (Uint8)(rgb >> 8), (Uint8)rgb, 255 };
	const SDL_Vertex v[3] = { { { x0, y0 }, c, { 0, 0 } }, { { x1, y1 }, c, { 0, 0 } }, { { x2, y2 }, c, { 0, 0 } } };

	SDL_RenderGeometry(r, NULL, v, 3, NULL, 0);
}

/* Zyper (src/stickhero.h), drawn by the Zyper module: his cells each a
 * whole number of the panel's pixels (2 of the R36S's) and on its grid, his
 * feet on `ground`, a shadow under him that a jump makes smaller and a
 * flight takes away; his cape the accent you chose, its lining that a
 * shade darker, toward his outline; his z's asleep. Away, he is not here. */
static void hero(SDL_Renderer *r, const sh_hero *h, float cx, float ground, uint32_t now)
{
	const zy_body_pose p = sh_body(h);
	const ds_rgb a = theme()->accent;
	const uint32_t edge = zy_rgb[ZY_OUT];
	zy_body_extra x;
	float shadow = 1.0f - 0.45f * h->jy / SH_JUMP;

	if (!sh_seen(h)) return;
	x.cape = (uint32_t)a.r << 16 | (uint32_t)a.g << 8 | a.b;
	x.cape_in = (uint32_t)((a.r * 11 + (edge >> 16 & 255u) * 9) / 20) << 16 |
	            (uint32_t)((a.g * 11 + (edge >> 8 & 255u) * 9) / 20) << 8 |
	            (uint32_t)((a.b * 11 + (edge & 255u) * 9) / 20);
	x.sx = (float)h->face * h->sx;
	x.lift = h->fy;
	x.zees = sh_zees(h, now);
	x.zees_t = h->zees_ms;
	if (h->fy > 0.0f) shadow *= h->fy >= SH_BACK_UP ? 0.0f : 1.0f - h->fy / SH_BACK_UP;
	draw_zyper_body(r, &p, h->face, cx, ground, shadow, now, &x);
}

static void strip(app *a, const SDL_Rect *q, const sh_hero *who, uint32_t now)
{
	SDL_Renderer *r = a->r;
	const float x = (float)q->x, y = (float)q->y, w = (float)q->w, h = (float)q->h;
	/* the ground a fifth of it: the sky has room for Zyper and a whole jump */
	const float ground_h = roundf(h * 0.2f), gy = y + h - ground_h, off = who->off;
	const float tile = 64.0f, shift = fmodf(fmodf(off, tile) + tile, tile);
	SDL_Rect clip;
	float t;
	int i;

	SDL_RenderGetClipRect(r, &clip);
	SDL_RenderSetClipRect(r, q);
	fill(r, x, y, w, h, TRY_SKY);
	for (i = -1;; i++) {
		bool swapped;
		const float hx = x + sh_hill_x(off, i, &swapped);

		if (hx >= x + w) break;
		tri(r, hx, gy, hx + 110, gy - h * 0.42f, hx + 220, gy, swapped ? TRY_HILL2 : TRY_HILL);
		tri(r, hx + 170, gy, hx + 250, gy - h * 0.26f, hx + 330, gy, swapped ? TRY_HILL : TRY_HILL2);
	}
	fill(r, x, gy, w, ground_h, TRY_MORTAR);
	for (t = -shift; t < w; t += tile) fill(r, x + t, gy, tile - 2, ground_h, TRY_BRICK);
	fill(r, x, gy, w, 6, TRY_GRASS);
	hero(r, who, x + w / 2, gy, now);
	SDL_RenderSetClipRect(r, clip.w > 0 ? &clip : NULL);
	/* its frame, the edge's 3 */
	{
		const SDL_Color e = ui_col(theme()->edge, 255);

		SDL_SetRenderDrawColor(r, e.r, e.g, e.b, 255);
		SDL_RenderFillRect(r, &(SDL_Rect){ q->x - 3, q->y - 3, q->w + 6, 3 });
		SDL_RenderFillRect(r, &(SDL_Rect){ q->x - 3, q->y + q->h, q->w + 6, 3 });
		SDL_RenderFillRect(r, &(SDL_Rect){ q->x - 3, q->y, 3, q->h });
		SDL_RenderFillRect(r, &(SDL_Rect){ q->x + q->w, q->y, 3, q->h });
	}
}

/* What a game gets from stick `stick` now: its push, of full scale */
static void game_push(int stick, float *x, float *y)
{
	float gx = (float)g_sc.raw[stick][0] / STICKCAL_FULL, gy = (float)g_sc.raw[stick][1] / STICKCAL_FULL;

	*x = gx < -1 ? -1 : gx > 1 ? 1 : gx;
	*y = gy < -1 ? -1 : gy > 1 ? 1 : gy;
}

/* The stick Try It shows: the one pushed further, kept while both rest */
static int try_stick(void)
{
	float x0, y0, x1, y1, m0, m1;

	game_push(0, &x0, &y0);
	game_push(1, &x1, &y1);
	m0 = sqrtf(x0 * x0 + y0 * y0);
	m1 = sqrtf(x1 * x1 + y1 * y1);
	if (m0 >= SC_STILL || m1 >= SC_STILL) g_sc.try_stick = m1 > m0 ? 1 : 0;
	return g_sc.try_stick;
}

/* The push's words: its way and share ("Left 100%") */
static void readout(float x, float y, char *pct, size_t n, float *m)
{
	const float ax = fabsf(x), ay = fabsf(y);
	const int share = (int)lroundf((ax > ay ? ax : ay) * 100.0f);
	str_id way;

	*m = sqrtf(x * x + y * y);
	if (*m > 1.0f) *m = 1.0f;
	if (*m < SC_STILL) {
		snprintf(pct, n, "%d%%", share);
		return;
	}
	way = ax >= ay ? (x < 0 ? S_STICKS_LEFT_PCT : S_STICKS_RIGHT_PCT) : (y < 0 ? S_STICKS_UP_PCT : S_STICKS_DOWN_PCT);
	snprintf(pct, n, T(way), share);
}

/* The hero, `dt` ms of him at what the stick gives: a way of the stick's
 * counted is the measure's own sound for one, all four **reward**; asleep,
 * his snore once a breath in, and his whoosh as he flies off, softer as he
 * comes back */
static void try_walk(unsigned dt)
{
	const int stick = try_stick();
	unsigned ev;
	float x, y;

	game_push(stick, &x, &y);
	ev = sh_step(&g_sc.hero, stick, x, y, dt, g_sc.now);
	if (ev & SH_EV_GLAD) uisound_play(DS_SOUND_REWARD);
	else if (ev & SH_EV_WAY) uisound_cue((uis_cue){ DS_SOUND_MOVE, DS_SOUND_HELD_LEVEL });
	if (ev & SH_EV_SNORE) uisound_play(DS_SOUND_SNORE);
	if (ev & SH_EV_OFF) uisound_play(DS_SOUND_WHOOSH);
	if (ev & SH_EV_BACK) uisound_cue((uis_cue){ DS_SOUND_WHOOSH, 0.6f });
}

static void try_header(app *a, const SDL_Rect *r)
{
	const int stick = g_sc.try_stick;
	const int body = r->y + SC_STRIP_H + 2 * DS_GRID;
	const float R = SC_TRY_R, gcx = (float)r->x + DS_GAUGE_MARGIN + R;
	const float gcy = (float)body + ((float)(r->y + r->h) - (float)body) / 2.0f;
	const int tx = (int)(gcx + R + DS_GAUGE_MARGIN + 2 * DS_GRID);
	TTF_Font *meta = ui_font(UI_F_META), *big = ui_font(UI_F_TITLE), *word = ui_font(UI_F_MENU);
	const int l1 = ui_font_line(UI_F_META), l2 = ui_font_line(UI_F_TITLE), l3 = ui_font_line(UI_F_MENU);
	const int top = (int)gcy - (l1 + l2 + l3) / 2;
	char cap[96], pct[48];
	float x, y, m;
	/* the gauge's ways go round from the right; the hero's are his own */
	const bool *got = g_sc.hero.got[stick];
	const bool ways[8] = { got[SH_RIGHT], false, got[SH_DOWN], false, got[SH_LEFT], false, got[SH_UP], false };
	/* what Zyper does at this push, in a word; past the run line in accent-ink */
	static const str_id WORD[SH_DOS] = {
		[SH_DO_STILL] = S_STICKS_STILL, [SH_DO_WALK] = S_STICKS_WALK, [SH_DO_RUN] = S_STICKS_RUN,
		[SH_DO_LOOK_UP] = S_STICKS_LOOK_UP, [SH_DO_LOOK_DOWN] = S_STICKS_LOOK_DOWN,
		[SH_DO_JUMP] = S_STICKS_JUMP, [SH_DO_LIE] = S_STICKS_LIE_DOWN, [SH_DO_CRAWL] = S_STICKS_CRAWL,
	};
	const sh_do doing = g_sc.hero.doing;
	ds_gauge g;
	int gx;

	strip(a, &(SDL_Rect){ r->x, r->y, r->w, SC_STRIP_H }, &g_sc.hero, g_sc.now);
	game_push(stick, &x, &y);
	memset(&g, 0, sizeof g);
	g.marks = g.four = true;
	g.steady = ways;
	g.cx = gcx;
	g.cy = gcy;
	g.R = R;
	g.run = SC_RUN;
	g.px = x;
	g.py = y;
	g.dot = true;
	g.op = 1.0f;
	ds_gauge_draw(a->r, &g);
	readout(x, y, pct, sizeof pct, &m);
	snprintf(cap, sizeof cap, T(g_sc.before ? S_STICKS_TRY_BEFORE : S_STICKS_TRY_CALIBRATED),
	         (int)lroundf(SC_RUN * 100.0f));
	ui_text(a->r, meta, cap, tx, ui_line_y(UI_F_META, top), -1, UI_TEXT_SOFT);
	/* The stick read, as the handheld prints its click (L3, R3), then its
	 * push in words */
	gx = tx;
	if (plat_profile()->input.stick[DEV_STICK_R].present) {
		const char *name = stick ? "R3" : "L3";
		const int size = DS_TYPE_META + DS_GRID;

		ui_button(a->r, name, gx + ui_button_width(name, size) / 2, top + l1 + l2 / 2, size, UI_BUTTON_PLAIN);
		gx += ui_button_width(name, size) + 2 * DS_GRID;
	}
	ui_text_tabular(a->r, big, pct, gx, ui_line_y(UI_F_TITLE, top + l1), -1, UI_TEXT);
	ui_fit_drawn(pct);   /* drawn in runs, its digits in cells, so said whole to the host's check */
	ui_text(a->r, word, T(WORD[doing]), tx, ui_line_y(UI_F_MENU, top + l1 + l2), -1,
	        doing == SH_DO_RUN || doing == SH_DO_JUMP || doing == SH_DO_LIE || doing == SH_DO_CRAWL
	        ? ui_col(theme()->accent_ink, 255) : UI_TEXT_SOFT);
}

/* ---- the panel ------------------------------------------------------------------ */

typedef struct {
	app              *a;
	const menu_style *over;
	void             *over_ctx;
	menu_style        st;
	int               before[STICKCAL_DIRS];
	bool              have_before;
	bool              shot;      /* a shot's: what is under it is drawn already */
} sc_page;

static void backdrop(app *a, void *ctx, float k)
{
	sc_page *p = ctx;

	if (p->over && p->over->backdrop) {
		p->over->backdrop(a, p->over_ctx, k);
		return;
	}
	draw_shelf(a);
	ui_scrim_k(a->r, 0, k);
}

static menu_result power(app *a, void *ctx)
{
	sc_page *p = ctx;

	if (p->over && p->over->on_power) return p->over->on_power(a, p->over_ctx);
	power_off(a);
	return MENU_DONE;
}

/* As wide as the panel it opens from: a game's tab's, or MENU's */
static void style_of(app *a, sc_page *p, const menu_style *over, void *ctx)
{
	memset(&p->st, 0, sizeof p->st);
	p->over = over;
	p->over_ctx = ctx;
	p->st.fixed_w = over && over->fixed_w > 0 ? over->fixed_w : menu_std_width(a);
	p->st.accent = over ? over->accent : MENU_ZYPEROS;
	p->st.follow_tint = over && over->follow_tint;
	p->st.backdrop = backdrop;
	p->st.on_power = power;
	p->st.header_h = header_h();
}

/* The keys at the foot: Y, the page's one second action (DESIGN.md 11.4):
 * Reset while the sticks rest and a calibration is kept, Skip Stick from a
 * stick's spin on. B Cancel; Try It's A Done and Y the other gains */
static const char *legend(void)
{
	key_hint h[3];
	int n = 0;

	if (g_sc.mode == SC_TRY) {
		h[n++] = (key_hint){ "A", T(S_STICKS_KEY_DONE) };
		h[n++] = (key_hint){ "Y", T(g_sc.before ? S_STICKS_CALIBRATED : S_STICKS_KEY_BEFORE) };
	} else {
		if (g_sc.run.stage == SC_REST && g_sc.kept) h[n++] = (key_hint){ "Y", T(S_STICKS_RESET) };
		/* Y gives up the stick being measured, from its spin on */
		if (g_sc.run.stage != SC_REST) h[n++] = (key_hint){ "Y", T(S_STICKS_KEY_SKIP) };
		h[n++] = (key_hint){ "B", T(S_PANEL_CANCEL) };
	}
	return keyhints_legend(h, n);
}

static void draw(app *a, sc_page *p, float k)
{
	menu_row row = MENU_NOTE(legend());
	menu_style st = p->st;

	st.header = g_sc.mode == SC_TRY ? try_header : measure_header;
	if (!p->shot) backdrop(a, p, k);
	menu_draw_styled(a, &st, T(g_sc.mode == SC_TRY ? S_STICKS_TRY_HEADING : S_STICKS_HEADING), &row, 1, -1);
}

static void read_sticks(void)
{
	int i;

	for (i = 0; i < 2; i++)
		if (!plat_stick_at(i, &g_sc.raw[i][0], &g_sc.raw[i][1])) g_sc.raw[i][0] = g_sc.raw[i][1] = 0;
}

/* The gains that were there, back: a cancel, power, or a quit */
static void put_back(const sc_page *p)
{
	if (p->have_before) stickcal_write(p->before);
	else stickcal_apply(db_dev());
}

/* Reset's question; true when it reset */
static bool reset_ask(app *a, sc_page *p)
{
	char q[256];

	cq_text(CQ_STICKS_RESET, q, sizeof q);
	if (!confirm_ask_over(a, CQ_STICKS_RESET, q, &p->st, p)) return false;
	stickcal_reset(db_dev());
	g_sc.kept = false;
	fprintf(stderr, "stickcal: reset, nothing kept\n");
	return true;
}

/* The measure's panel: true when a stick was measured and kept (the other
 * may have been skipped), false for a cancel or both skipped */
static bool measure(app *a, sc_page *p)
{
	int lv = panel_open();
	bool saved = false;
	float k;

	g_sc.mode = SC_MEASURE;
	g_sc.kept = stickcal_kept(db_dev());
	g_sc.lean_stick = 0;
	p->have_before = stickcal_read(p->before);
	/* Read for the measure each way, so no clamp hides an end */
	stickcal_measure();
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	g_sc.now = plat_now_ms();
	stickcal_begin(&g_sc.run, p->have_before ? p->before : NULL, g_sc.now);
	while (!want_quit && a->running) {
		sc_event e;
		int b;

		plat_input_poll(&a->in);
		ui_sounds_follow();
		g_sc.now = plat_now_ms();
		if (a->in.quit_requested) { a->running = false; put_back(p); break; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) { put_back(p); power(a, p); break; }
		if (menu_leaving(a)) { put_back(p); break; }
		if (a->in.pressed[IN_Y] && g_sc.run.stage == SC_REST && g_sc.kept) {
			uisound_play(DS_SOUND_ACCEPT);
			if (reset_ask(a, p)) break;
			if (!a->running || menu_closing()) { put_back(p); break; }
			/* Back to the measure: its waits start again */
			g_sc.now = plat_now_ms();
			g_sc.run.rest_on = false;
			g_sc.run.hold_t0 = g_sc.now;
			continue;
		}
		/* Y gives up the stick being measured (a broken one never ends its
		 * spin): the other one's turn, or the end */
		if (a->in.pressed[IN_Y] && g_sc.run.stage != SC_REST) {
			fprintf(stderr, "stickcal: the %s stick skipped\n", g_sc.run.stick ? "right" : "left");
			e = stickcal_skip(&g_sc.run, g_sc.now);
			a->in.pressed[IN_Y] = false;
		} else {
			e = SC_EV_NONE;
		}
		for (b = 0; b < IN_COUNT; b++)
			if (a->in.pressed[b] && b != IN_POWER) {
				uisound_play(DS_SOUND_DENY);
				break;
			}
		read_sticks();
		if (e == SC_EV_NONE) e = stickcal_step(&g_sc.run, g_sc.raw[0], g_sc.raw[1], g_sc.now);
		if (e == SC_EV_RESTED) {
			/* For the checks: Y is Skip Stick from here on, no longer Reset */
			fprintf(stderr, "stickcal: the sticks are at rest, the spin is next\n");
			uisound_play(DS_SOUND_MOVE);
		}
		else if (e == SC_EV_WAY) uisound_cue((uis_cue){ DS_SOUND_MOVE, DS_SOUND_HELD_LEVEL });
		else if (e == SC_EV_NEXT) uisound_play(DS_SOUND_ACCEPT);
		else if (e == SC_EV_DONE) {
			const int n = stickcal_finish(&g_sc.run, db_dev(), p->have_before ? p->before : NULL);

			if (!n) {
				/* Both skipped: nothing changes, as with B */
				fprintf(stderr, "stickcal: both sticks skipped, nothing kept\n");
				uisound_play(DS_SOUND_BACK);
				break;
			}
			fprintf(stderr, "stickcal: kept %s%s%s (at gain 100)\n",
			        stickcal_skipped(&g_sc.run, 0) ? "" : "left", n == 2 ? " and " : "",
			        stickcal_skipped(&g_sc.run, 1) ? "" : "right");
			uisound_play(DS_SOUND_REWARD);
			saved = true;
			break;
		}
		if (!panel_frame(a, lv, &k)) continue;
		tick_theme(a);
		draw(a, p, k);
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(8);
	}
	/* Saved: Try It opens in its place, so this one goes with no leaving */
	panel_close(a, lv, saved || !a->running);
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	return saved;
}

/* Try It: the calibrated gains on, Y the ones of before, A or B leaves */
static void try_it(app *a, sc_page *p)
{
	int lv = panel_open();
	uint32_t was = plat_now_ms();
	float k;

	g_sc.mode = SC_TRY;
	g_sc.before = false;
	sh_begin(&g_sc.hero);
	g_sc.try_stick = 0;
	while (!want_quit && a->running) {
		int b;

		plat_input_poll(&a->in);
		ui_sounds_follow();
		g_sc.now = plat_now_ms();
		if (a->in.quit_requested) { a->running = false; break; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) { power(a, p); break; }
		if (a->in.pressed[IN_ACCEPT]) { uisound_play(DS_SOUND_ACCEPT); break; }
		if (menu_leaving(a)) break;
		if (a->in.pressed[IN_Y]) {
			/* The gains of before on the reader, or the calibration's
			 * back: what a game gets either way */
			g_sc.before = !g_sc.before;
			if (g_sc.before && p->have_before) stickcal_write(p->before);
			else stickcal_apply(db_dev());
			/* ...and its ways are counted again, on these gains */
			sh_recount(&g_sc.hero);
			uisound_play(DS_SOUND_MOVE);
		} else {
			for (b = 0; b < IN_COUNT; b++)
				if (a->in.pressed[b] && b != IN_POWER) {
					uisound_play(DS_SOUND_DENY);
					break;
				}
		}
		read_sticks();
		try_walk(g_sc.now - was);
		was = g_sc.now;
#ifdef ZYPEROS_DESK
		/* for a desk walk: Try It up, the cursor what the hero is doing
		 * (his sh_mode), with no words for it */
		desk_note_focus(T(S_STICKS_TRY_HEADING), (int)g_sc.hero.mode, "");
#endif
		if (!panel_frame(a, lv, &k)) continue;
		tick_theme(a);
		draw(a, p, k);
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(8);
	}
	/* Whatever was tried, the calibration is what stays */
	if (g_sc.before) stickcal_apply(db_dev());
	panel_close(a, lv, !a->running);
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
}

void stickcal_screen(app *a, const menu_style *over, void *ctx)
{
	sc_page p;

	memset(&p, 0, sizeof p);
	p.a = a;
	style_of(a, &p, over, ctx);
	/* The sticks read as they are while this is up: no push of theirs is
	 * the d-pad (the R36S's left stick moves the cursor elsewhere) */
	plat_sticks_raw(true);
	if (measure(a, &p) && a->running && !menu_closing()) try_it(a, &p);
	plat_sticks_raw(false);
	td_keep_free(&g_sc.keep);
}

/* ---- the shots ------------------------------------------------------------------ */

/* My R36S-V21's sticks at gain 100 (#558's ends at the board's 200,
 * halved; a side that met 1800 there 10% past it, as the lab models it) */
static const int SHOT_ENDS[2][2][2] = {
	{ { -652, 995 }, { -831, 707 } },
	{ { -995, 615 }, { -817, 788 } },
};

static void shot_model(int stick, float px, float py, int out[2])
{
	const float p[2] = { px, py };
	int k;

	for (k = 0; k < 2; k++)
		out[k] = (int)lroundf(p[k] >= 0 ? p[k] * (float)SHOT_ENDS[stick][k][1]
		                                 : -p[k] * (float)SHOT_ENDS[stick][k][0]);
}

uint32_t stickcal_shot_run(stickcal_run *r, int stage, int left[2], int right[2])
{
	static const int board[STICKCAL_DIRS] = { 200, 200, 200, 200, 200, 200, 200, 200 };
	uint32_t t = 0, go = 0;

	memset(left, 0, 2 * sizeof *left);
	memset(right, 0, 2 * sizeof *right);
	stickcal_begin(r, board, 0);
	/* The rest: 60% of its ring */
	for (t = 0; t <= (stage == SCS_REST ? STICKCAL_REST_MS * 6 / 10 : STICKCAL_REST_MS + 16); t += 16)
		if (stickcal_step(r, left, right, t) == SC_EV_RESTED) break;
	if (stage == SCS_REST) return t;
	go = t;
	/* Spun round a turn in 1.1 s, the stick asked for, until the stage */
	for (t = go + 16; t < go + 20000; t += 16) {
		const float a = (float)(t - go) / 1100.0f * 6.2831853f;
		const int stick = r->stick;
		int *raw = stick ? right : left;
		sc_event e;

		shot_model(stick, cosf(a), sinf(a), raw);
		(stick ? left : right)[0] = (stick ? left : right)[1] = 0;
		e = stickcal_step(r, left, right, t);
		if (e == SC_EV_NEXT) go = t;
		if (stage == SCS_LEFT && r->stick == 0 && t - go >= 1500) break;
		if (stage == SCS_LEFT_HOLD && r->stage == SC_HOLD && t - r->hold_t0 >= STICKCAL_HOLD_MS * 55 / 100) break;
		if (stage == SCS_RIGHT && r->stick == 1 && t - go >= 1300) break;
		if (stage >= SCS_RIGHT_HOLD && r->stick == 1 && r->stage == SC_HOLD &&
		    t - r->hold_t0 >= STICKCAL_HOLD_MS * 55 / 100)
			break;
	}
	return t;
}

/* The left stick held at (x, y), 16 ms a step from `t`, until the hero is
 * in `mode` `at` ms (or `ms` have gone, when `mode` is SH_PLAY); the stick
 * stays there for the shot's readout. The clock it ends at. */
static uint32_t egg_push(float x, float y, sh_mode mode, unsigned at, unsigned ms, uint32_t t)
{
	const uint32_t end = t + ms;

	g_sc.raw[0][0] = (int)lroundf(x * STICKCAL_FULL);
	g_sc.raw[0][1] = (int)lroundf(y * STICKCAL_FULL);
	while (t < end || mode != SH_PLAY) {
		sh_step(&g_sc.hero, 0, x, y, 16, t += 16);
		if (mode != SH_PLAY && g_sc.hero.mode == mode && g_sc.hero.mode_ms >= at) break;
		if (t > end + 60000u) break;   /* never: a script that misses its mode */
	}
	return t;
}

/* Try It's hero partway through his secret (shot_stickcal_egg), the left
 * stick as the script leaves it: the clock the shot is at */
static uint32_t egg_shot(int pose)
{
	uint32_t t = 0;

	sh_begin(&g_sc.hero);
	g_sc.try_stick = 0;
	g_sc.raw[1][0] = g_sc.raw[1][1] = 0;
	if (pose <= 3) {
		/* down until he is curled up asleep, let go: his z's and breath */
		t = egg_push(0.0f, 1.0f, SH_SLEEP, DS_MS_ZYPER_DOZE, 0, t);
		t = egg_push(0.0f, 0.0f, SH_PLAY, 0, 1700, t);
		/* right wakes him: in the bow with his yawn, then his hind legs */
		if (pose == 2) t = egg_push(1.0f, 0.0f, SH_WAKE, DS_MS_ZYPER_STRETCH * 30 / 100, 0, t);
		if (pose == 3) t = egg_push(1.0f, 0.0f, SH_WAKE, DS_MS_ZYPER_STRETCH * 70 / 100, 0, t);
		return t;
	}
	/* up until he stands in his cape, flies, is away */
	t = egg_push(0.0f, -1.0f, SH_CAPE, DS_MS_MOVE + DS_MS_HOLD_CAPE / 2, 0, t);
	if (pose == 5) t = egg_push(0.0f, -1.0f, SH_FLY, DS_MS_ZYPER_FLY * 3 / 10, 0, t);
	if (pose >= 6) {
		t = egg_push(0.0f, -1.0f, SH_AWAY, 0, 0, t);
		t = egg_push(0.0f, 0.0f, SH_BACK, DS_MS_ZYPER_RETURN * 6 / 10, 0, t);
	}
	return t;
}

void stickcal_shot(app *a, const menu_style *over, int stage, bool kept)
{
	sc_page p;

	memset(&p, 0, sizeof p);
	style_of(a, &p, over, NULL);
	p.shot = true;
	g_sc.kept = kept;
	g_sc.lean_stick = 0;
	if (stage >= SCS_TRY && stage != SCS_ASK) {
		/* The left stick fully left: calibrated, a full push (98% of the
		 * furthest kept, at its gain, is full scale); before, the 72% of
		 * #558's log */
		g_sc.mode = SC_TRY;
		g_sc.before = stage == SCS_TRY_BEFORE;
		g_sc.raw[0][0] = g_sc.before ? -1304 : -STICKCAL_FULL;
		g_sc.raw[0][1] = 0;
		g_sc.raw[1][0] = g_sc.raw[1][1] = 0;
		g_sc.try_stick = 0;
		/* --stickcal-push: one stick at a push of its own, the other let go */
		if (shot_stickcal_push[0] >= 0) {
			const int s = shot_stickcal_push[0] ? 1 : 0;

			g_sc.raw[0][0] = g_sc.raw[0][1] = g_sc.raw[1][0] = g_sc.raw[1][1] = 0;
			g_sc.raw[s][0] = shot_stickcal_push[1] * STICKCAL_FULL / 100;
			g_sc.raw[s][1] = shot_stickcal_push[2] * STICKCAL_FULL / 100;
			g_sc.try_stick = s;
		}
		/* The hero as that push has him: at a jump's top, or 0.6 s in */
		if (shot_stickcal_egg > 0) {
			g_sc.now = egg_shot(shot_stickcal_egg);
		} else {
			const int s = g_sc.try_stick;
			float x, y;
			uint32_t t;

			game_push(s, &x, &y);
			sh_begin(&g_sc.hero);
			for (t = 16; t <= (y <= -SH_RUN ? DS_MS_ZYPER_HOP / 2 : 600u); t += 16) sh_step(&g_sc.hero, s, x, y, 16, t);
			g_sc.now = t;
		}
		draw(a, &p, 1.0f);
		return;
	}
	/* Reset's question, over what the measure is over, as
	 * confirm_ask_over draws it */
	if (stage == SCS_ASK) {
		char q[256];

		cq_text(CQ_STICKS_RESET, q, sizeof q);
		confirm_preview(a, CQ_STICKS_RESET, q);
		return;
	}
	g_sc.mode = SC_MEASURE;
	g_sc.now = stickcal_shot_run(&g_sc.run, stage, g_sc.raw[0], g_sc.raw[1]);
	draw(a, &p, 1.0f);
}
