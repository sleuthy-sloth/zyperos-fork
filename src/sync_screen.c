/* SPDX-License-Identifier: GPL-3.0-only */
/* Sync's screens (src/sync_screen.h) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <SDL_image.h>

#include "app.h"
#include "aout_route.h"
#include "card2_shelf.h"
#include "confirmq.h"
#include "device/profile.h"
#include "dsbios.h"
#include "favorites.h"
#include "i18n.h"
#include "keyhints.h"
#include "link.h"
#include "linkpanel.h"
#include "loadstate.h"
#include "panel.h"
#include "platform.h"
#include "private.h"
#include "rafetch.h"
#include "shelfbuild.h"
#include "stats.h"
#include "sync_screen.h"
#include "syncd.h"
#include "syncpair.h"
#include "sysmenu_screen.h"
#include "theme.h"
#include "ui.h"
#include "uisound.h"
#include "wifi.h"
#include "zyperdraw.h"

static char g_value[96];
/* The radio and the network at the last pass (sync_tick), for the row */
static bool g_radio = true, g_network;
/* --sync KIND: a shot's made-up state, and the page it draws */
static const char *g_shot_kind;

void sync_shot_set(const char *kind)
{
	g_shot_kind = kind;
	/* A made-up network, but for the row with none */
	g_radio = g_network = strcmp(kind, "value-needs-wifi") != 0;
}

/* ---- the start and every pass ------------------------------------------- */

void sync_start(app *a)
{
	const char *names[96], *cores[96];
	char corebuf[96][96];
	int i, n = 0;

	for (i = 0; i < a->sys.count && n < 96; i++) {
		const system_cfg *s = &a->sys.systems[i];

		if (!s->folder[0] || !s->core[0]) continue;
		names[n] = s->folder;
		snprintf(corebuf[n], sizeof corebuf[n], "%s", s->cores[0] ? s->cores : s->core);
		cores[n] = corebuf[n];
		n++;
	}
	syncd_init(link_self_name(), plat_system_has("syncthing"), names, cores, n);
	syncd_set_model(plat_profile() ? plat_profile()->id : "");
	/* What Syncs' BIOS group judges Bios/'s files by (src/syncbios.h) */
	syncd_bios_sizes(a->sys.firmware, a->sys.nfirmware);
	if (g_shot_kind) syncd_shot(g_shot_kind);
}

/* What another handheld's files brought, shown now: the lists at once, the
 * look, the sounds, the language and the accounts as their own pages
 * would after a change there */
static void apply(app *a, unsigned changed)
{
	char v[32];

	if (changed & (1u << SG_LISTS)) {
		fav_load();
		refresh_recents_shelf(a);
	}
	if (changed & (1u << SG_LOOK)) {
		look_load();
		db_get_str(db_dev(), "appearance", v, sizeof v, "");
		theme_init(appearance_parse(v));
		boot_theme_changed();
		sort_load(a);
		view_load(a);
		saver_load();
		theme_changed(a);
	}
	if (changed & (1u << SG_SOUND)) {
		db_get_str(db_dev(), "uisounds", v, sizeof v, uisound_setting_id(DS_VOICE_DEFAULT));
		uisound_set(uisound_setting_parse(v));
	}
	if (changed & (1u << SG_LANG)) {
		db_get_str(db_dev(), "language", v, sizeof v, "en");
		if (lang_parse(v) != i18n_lang()) language_apply(a, lang_parse(v), false);
		db_get_str(db_dev(), "clock", v, sizeof v, "12h");
		g_clock24 = !strcmp(v, "24h");
	}
	if (changed & (1u << SG_PRIVATE)) ra_creds_load();
	redraw_now();
}

static void incoming_page(app *a);

void sync_tick(app *a, bool home)
{
	syncd_facts f;
	int pct = -1;
	bool charging = false;
	unsigned changed;

	if (!syncd_engine() || g_shot_kind) return;
	/* On the shelf's own pass no game runs, however the last one ended */
	if (home) syncd_game_over();
	battery_now(&pct, &charging);
	f.radio = g_radio = plat_has_wifi();
	f.network = g_network = net_internet(NULL) || menu_wifi(NULL, 0) == WIFI_CONNECTED;
	f.charging = charging;
	f.battery = pct;
	f.hot = g_heat.hot;
	if (syncd_tick(&f, plat_now_ms())) redraw_now();
	if ((changed = syncd_changed_take())) apply(a, changed);
	if (home && syncd_incoming(NULL, 0, NULL, 0)) incoming_page(a);
}

/* ---- MENU's row --------------------------------------------------------- */

bool sync_row_here(void)
{
	return syncd_engine();
}

/* No radio and no other network: the row stays and says it needs Wi-Fi,
 * on or off, and A says how (sync_row_open; my pick: Needs Wi-Fi) */
bool sync_row_live(void)
{
	return g_radio || g_network;
}

const char *sync_row_value(void)
{
	if (!sync_row_live()) return T(S_MENU_NEEDS_WIFI);
	syncd_value(g_value, sizeof g_value);
	return g_value;
}

/* ---- the pages' helpers ------------------------------------------------- */

static const str_id GROUP_NAME[SG_COUNT] = {
	[SG_SAVES] = S_SYNC_GROUP_SAVES, [SG_STATES] = S_SYNC_GROUP_STATES, [SG_LISTS] = S_SYNC_GROUP_LISTS,
	[SG_LOOK] = S_SYNC_GROUP_LOOK, [SG_SOUND] = S_SYNC_GROUP_SOUND, [SG_LANG] = S_SYNC_GROUP_LANG,
	[SG_GAMEOPTS] = S_SYNC_GROUP_GAMEOPTS, [SG_BIOS] = S_SYNC_GROUP_BIOS, [SG_PRIVATE] = S_SYNC_GROUP_PRIVATE,
};

/* A page that needs the engine: up, or starting (the page opens and says
 * Starting until Syncthing answers, never waiting on it); else it says why
 * not, and plays no */
static bool engine_up(app *a, const char *heading)
{
	if (syncd_ready() || syncd_starting()) return true;
	uisound_play(DS_SOUND_DENY);
	result_message(a, heading, !syncd_on() ? T(S_SYNC_TURN_ON_FIRST)
	                         : syncd_run() == SR_NO_NETWORK || syncd_run() == SR_NEEDS_WIFI
	                         ? T(S_PANEL_NEEDS_WIFI) : sync_row_value());
	return false;
}

/* ---- the pairing pages (the Link Cable's panel) ------------------------- */

typedef struct {
	const char *big, *lines[3], *code, *legend;
	bool dots;
	bool secret;            /* a device's ID in the lines (src/private.h) */
	const char *rows[LINKPANEL_HOSTS];
	int nrows, sel;
} page_view;

static void page_draw_at(app *a, const char *heading, const page_view *pv, float k, bool present)
{
	menu_row rows[6 + LINKPANEL_HOSTS + 1];
	int n = 0, i;

	rows[n++] = (menu_row){ pv->big, NULL, false };
	for (i = 0; i < 3; i++) rows[n++] = (menu_row){ pv->lines[i], NULL, false };
	rows[n++] = (menu_row){ pv->dots ? "..." : NULL, NULL, false };
	rows[n++] = (menu_row){ pv->code, NULL, pv->secret };
	for (i = 0; i < pv->nrows && i < LINKPANEL_HOSTS; i++) rows[n++] = (menu_row){ pv->rows[i], NULL, true };
	rows[n++] = MENU_NOTE(pv->legend ? pv->legend : "");
	tick_tint(a);
	draw_shelf(a);
	ui_scrim_k(a->r, 0, k);
	panel_show(a, PANEL_LINK, heading, rows, n, pv->sel, 0, a->tint, NULL, false, 0, NULL);
	if (!present) return;
	plat_draw_osd(a->r);
	plat_present();
}

static void page_draw(app *a, const char *heading, const page_view *pv, float k)
{
	page_draw_at(a, heading, pv, k, true);
}

static const char *legend2(const char *k1, str_id w1, const char *k2, str_id w2)
{
	key_hint h[2] = { { k1, T(w1) }, { k2, T(w2) } };

	return keyhints_legend(h, k2 ? 2 : 1);
}

/* One pass of a pairing page's input: what was pressed, heard by the
 * caller; MENU, POWER and the idle timer close it */
typedef enum { PK_NONE, PK_A, PK_B, PK_X, PK_UP, PK_DOWN, PK_GONE } page_key;

static page_key page_input(app *a)
{
	plat_input_poll(&a->in);
	ui_sounds_follow();
	if ((menu_leaving(a) && menu_closing()) || want_quit) return PK_GONE;
	if (a->in.pressed[IN_POWER] || idle_due(a)) {
		power_off(a);
		return PK_GONE;
	}
	if (a->in.pressed[IN_ACCEPT]) return PK_A;
	if (a->in.pressed[IN_BACK]) return PK_B;
	if (a->in.pressed[IN_X]) return PK_X;
	if (in_repeat(&a->in, IN_UP)) return PK_UP;
	if (in_repeat(&a->in, IN_DOWN)) return PK_DOWN;
	return PK_NONE;
}

static void page_flush(app *a)
{
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
}

/* The pairing's last word, paired or not, held until A or B */
static void page_end(app *a, int lv, const char *heading, const char *big, const char *line)
{
	page_view pv;
	float k;

	memset(&pv, 0, sizeof pv);
	pv.big = big;
	pv.lines[0] = line;
	pv.legend = legend2("A", S_KEYHINT_CLOSE, NULL, S_COUNT);
	for (;;) {
		page_key pk = page_input(a);

		if (pk == PK_GONE) break;
		if (pk == PK_A || pk == PK_B) {
			uisound_play(DS_SOUND_BACK);
			break;
		}
		if (!panel_frame(a, lv, &k)) continue;
		tick_theme(a);
		page_draw(a, heading, &pv, k);
		ui_frame_rest(8);
	}
}

/* Add a Handheld: the handhelds with Sync on that answer on this Wi-Fi, the
 * one picked asked, both showing the code; A here and A there pair them */
static void handheld_page(app *a)
{
	const char *heading = T(S_SYNC_ADD_HANDHELD);
	syncd_device near[LINKPANEL_HOSTS];
	char big[128], line[160], name[SYNCD_NAME], code[SYNCPAIR_CODE_MAX];
	int lv, n = 0, sel = 0;
	bool done = false;
	float k;

	if (!engine_up(a, heading)) return;
	page_flush(a);
	lv = panel_open();
	while (!done) {
		syncd_pair_state ps = syncd_pair_now(name, sizeof name, code, sizeof code);
		page_key pk = page_input(a);
		page_view pv;
		int i;

		if (pk == PK_GONE) { syncd_pair_no(); break; }
		memset(&pv, 0, sizeof pv);
		if (ps == SYNCD_PAIR_NONE && !syncd_ready()) {
			/* Syncthing still starting: said, B leaves */
			pv.big = syncd_failed() ? T(S_SYNC_START_FAILED) : T(S_SYNC_STARTING);
			pv.dots = !syncd_failed();
			pv.legend = legend2("B", S_KEYHINT_STOP, NULL, S_COUNT);
			if (pk == PK_A) uisound_play(DS_SOUND_DENY);
			if (pk == PK_B) { uisound_play(DS_SOUND_BACK); done = true; }
		} else if (ps == SYNCD_PAIR_NONE) {
			n = syncd_near(near, LINKPANEL_HOSTS);
			if (sel >= n) sel = n ? n - 1 : 0;
			if (n && (pk == PK_UP || pk == PK_DOWN)) {
				moved_sound(a, pk == PK_UP ? IN_UP : IN_DOWN);
				sel = (sel + (pk == PK_UP ? -1 : 1) + n) % n;
			}
			if (pk == PK_A) {
				if (n && syncd_pair_pick(near[sel].id)) uisound_play(DS_SOUND_ACCEPT);
				else uisound_play(DS_SOUND_DENY);
			}
			if (pk == PK_B) { uisound_play(DS_SOUND_BACK); done = true; }
			if (n) {
				pv.big = T(S_SYNC_CHOOSE_HANDHELD);
				for (i = 0; i < n; i++) pv.rows[i] = near[i].name;
				pv.nrows = n;
				pv.sel = sel;
				pv.legend = legend2("A", S_KEYHINT_PAIR, "B", S_KEYHINT_STOP);
			} else {
				pv.big = T(S_SYNC_LOOKING_HANDHELDS);
				pv.lines[0] = T(S_SYNC_LOOKING_HANDHELDS_LINE);
				pv.dots = true;
				pv.legend = legend2("B", S_KEYHINT_STOP, NULL, S_COUNT);
			}
		} else if (ps == SYNCD_PAIR_ASKED) {
			pv.big = T(S_SYNC_COMPARE_BOTH);
			pv.code = code;
			snprintf(line, sizeof line, T(S_SYNC_COMPARE_ASK), name);
			pv.lines[0] = line;
			pv.legend = legend2("A", S_SYNC_HINT_SAME, "B", S_KEYHINT_STOP);
			if (pk == PK_A) { uisound_play(DS_SOUND_ACCEPT); syncd_pair_yes(); }
			if (pk == PK_B) { uisound_play(DS_SOUND_BACK); syncd_pair_no(); }
		} else if (ps == SYNCD_PAIR_WAITING) {
			snprintf(big, sizeof big, T(S_SYNC_WAITING_OTHER), name);
			pv.big = big;
			pv.code = code;
			pv.lines[0] = T(S_SYNC_WAITING_OTHER_LINE);
			pv.dots = true;
			pv.legend = legend2("B", S_KEYHINT_STOP, NULL, S_COUNT);
			if (pk == PK_B) { uisound_play(DS_SOUND_BACK); syncd_pair_no(); }
		} else if (ps == SYNCD_PAIR_DONE) {
			uisound_play(DS_SOUND_REWARD);
			snprintf(big, sizeof big, T(S_SYNC_PAIRED), name);
			page_end(a, lv, heading, big, T(S_SYNC_PAIRED_LINE));
			syncd_pair_no();
			break;
		} else {
			uisound_play(DS_SOUND_DENY);
			page_end(a, lv, heading, T(S_SYNC_NOT_PAIRED), NULL);
			syncd_pair_no();
			break;
		}
		if (pk != PK_NONE) page_flush(a);
		if (!panel_frame(a, lv, &k)) continue;
		tick_theme(a);
		page_draw(a, heading, &pv, k);
		ui_frame_rest(8);
	}
	panel_close(a, lv, false);
	page_flush(a);
}

/* Another handheld picked this one: the code, A here pairs (the other
 * says A too), B says no */
static void incoming_page(app *a)
{
	const char *heading = T(S_SYNC_ADD_HANDHELD);
	char name[SYNCD_NAME], code[SYNCPAIR_CODE_MAX], big[160], line[160];
	int lv;
	float k;

	if (!syncd_incoming(name, sizeof name, code, sizeof code)) return;
	uisound_play(DS_SOUND_ACCEPT);
	page_flush(a);
	lv = panel_open();
	for (;;) {
		char now_name[SYNCD_NAME], now_code[SYNCPAIR_CODE_MAX];
		syncd_pair_state ps = syncd_pair_now(now_name, sizeof now_name, now_code, sizeof now_code);
		page_key pk = page_input(a);
		page_view pv;

		if (pk == PK_GONE) { syncd_pair_no(); break; }
		memset(&pv, 0, sizeof pv);
		pv.code = code;
		if (ps == SYNCD_PAIR_NONE) {
			snprintf(big, sizeof big, T(S_SYNC_WANTS), name);
			pv.big = big;
			snprintf(line, sizeof line, T(S_SYNC_COMPARE_ASK), name);
			pv.lines[0] = T(S_SYNC_COMPARE_BOTH);
			pv.lines[1] = line;
			pv.legend = legend2("A", S_SYNC_HINT_SAME, "B", S_KEYHINT_STOP);
			if (pk == PK_A) { uisound_play(DS_SOUND_ACCEPT); syncd_pair_yes(); }
			if (pk == PK_B || !syncd_incoming(NULL, 0, NULL, 0)) {
				uisound_play(DS_SOUND_BACK);
				syncd_pair_no();
				break;
			}
		} else if (ps == SYNCD_PAIR_WAITING) {
			snprintf(big, sizeof big, T(S_SYNC_WAITING_OTHER), name);
			pv.big = big;
			pv.lines[0] = T(S_SYNC_WAITING_OTHER_LINE);
			pv.dots = true;
			pv.legend = legend2("B", S_KEYHINT_STOP, NULL, S_COUNT);
			if (pk == PK_B) { uisound_play(DS_SOUND_BACK); syncd_pair_no(); break; }
		} else if (ps == SYNCD_PAIR_DONE) {
			uisound_play(DS_SOUND_REWARD);
			snprintf(big, sizeof big, T(S_SYNC_PAIRED), name);
			page_end(a, lv, heading, big, T(S_SYNC_PAIRED_LINE));
			syncd_pair_no();
			break;
		} else {
			uisound_play(DS_SOUND_DENY);
			page_end(a, lv, heading, T(S_SYNC_NOT_PAIRED), NULL);
			syncd_pair_no();
			break;
		}
		if (pk != PK_NONE) page_flush(a);
		if (!panel_frame(a, lv, &k)) continue;
		tick_theme(a);
		page_draw(a, heading, &pv, k);
		ui_frame_rest(8);
	}
	panel_close(a, lv, false);
	page_flush(a);
}

static bool away_page(app *a);

/* A device's ID as its first two groups, "AIR6LPZ-7K4PTTV", for the player
 * to compare with its Syncthing page */
static void id_two_groups(const char *id, char *out, size_t n)
{
	char norm[SYNCPAIR_ID_LEN + 1];

	if (syncpair_id_norm(id, norm, sizeof norm)) snprintf(out, n, "%.7s-%.7s", norm, norm + 7);
	else snprintf(out, n, "%.15s", id);
}

/* After a pick: the player accepts this handheld on that device's
 * Syncthing page, by this one's name and the first seven of its ID, and
 * ticks Auto Accept there, which takes every folder at once. The dots go
 * round until it connects, and until it shares a folder back. True once it
 * does (linked). */
static bool hub_wait_page(app *a, const syncd_found *f, syncd_job j)
{
	const char *heading = T(S_SYNC_ADD_COMPUTER);
	char big[160], idline[192], name[SYNCD_NAME], id[SYNCD_ID], two[24];
	char self_short[SYNCPAIR_SHORT_MAX] = "";
	syncd_job confirm = 0;
	bool linked = false;
	int lv;
	float k;

	syncpair_short(syncd_self_id(), self_short, sizeof self_short);
	page_flush(a);
	lv = panel_open();
	for (;;) {
		page_key pk = page_input(a);
		page_view pv;
		syncd_hub_kind hs = syncd_hub_state(name, sizeof name, id, sizeof id);
		const char *who = name[0] ? name : f->name[0] ? f->name : f->addr[0] ? f->addr : f->short_id;

		who = private_name(who);
		if (pk == PK_GONE) break;
		if (syncd_job_now(j) == SYNCD_JOB_FAILED || (confirm && syncd_job_now(confirm) == SYNCD_JOB_FAILED)) {
			uisound_play(DS_SOUND_DENY);
			page_end(a, lv, heading, T(S_SYNC_DID_NOT_ANSWER), NULL);
			break;
		}
		if (hs == SYNCD_HUB_LINKED) {
			uisound_play(DS_SOUND_REWARD);
			snprintf(big, sizeof big, T(S_SYNC_LINKED), who);
			page_end(a, lv, heading, big, T(S_SYNC_LINKED_LINE));
			linked = true;
			break;
		}
		memset(&pv, 0, sizeof pv);
		pv.legend = legend2("B", S_KEYHINT_STOP, NULL, S_COUNT);
		if (hs == SYNCD_HUB_CONNECTED) {
			/* Connected: its ID, for the player to compare with its page,
			 * before any folder goes to it (a device on the Wi-Fi can tell
			 * any name) */
			snprintf(big, sizeof big, T(S_SYNC_SERVER_CONNECTED), who);
			id_two_groups(id, two, sizeof two);
			snprintf(idline, sizeof idline, T(S_SYNC_SERVER_CHECK), two);
			pv.big = big;
			pv.lines[0] = idline;
			pv.secret = true;
			pv.legend = legend2("A", S_SYNC_HINT_SAME, "B", S_KEYHINT_STOP);
			if (pk == PK_A) {
				if ((confirm = syncd_hub_confirm())) uisound_play(DS_SOUND_ACCEPT);
				else uisound_play(DS_SOUND_DENY);
			}
		} else if (hs == SYNCD_HUB_SHARING) {
			/* Its folders offered: they come once it takes them */
			snprintf(big, sizeof big, T(S_SYNC_SERVER_CONNECTED), who);
			pv.big = big;
			pv.lines[0] = T(S_SYNC_SERVER_AUTO);
			pv.lines[1] = T(S_SYNC_SERVER_AUTO2);
			pv.dots = true;
			if (pk == PK_A) uisound_play(DS_SOUND_DENY);
		} else {
			snprintf(big, sizeof big, T(S_SYNC_SERVER_ADD), syncd_self_name());
			snprintf(idline, sizeof idline, T(S_SYNC_SERVER_ID), self_short);
			pv.big = big;
			pv.lines[0] = idline;
			pv.secret = true;
			pv.lines[1] = T(S_SYNC_SERVER_AUTO);
			pv.lines[2] = T(S_SYNC_SERVER_AUTO2);
			pv.dots = true;
			if (pk == PK_A) uisound_play(DS_SOUND_DENY);
		}
		if (pk == PK_B) { uisound_play(DS_SOUND_BACK); break; }
		if (pk != PK_NONE) page_flush(a);
		if (!panel_frame(a, lv, &k)) continue;
		tick_theme(a);
		page_draw(a, heading, &pv, k);
		ui_frame_rest(8);
	}
	/* Left before it was linked: no longer trusted, taken out again */
	syncd_hub_stop();
	panel_close(a, lv, false);
	page_flush(a);
	return linked;
}

/* Add a Phone or Computer: the devices running Syncthing this one finds,
 * each by its name (or where it was heard) and the first seven of its ID,
 * in the order found; Pair From Away under them. A picks one. */
typedef struct {
	syncd_found f[SYNCD_FOUND];
	int nf;
	/* the rows the last build made, by what each is: a device's ID, or
	 * "away"; and the cursor's row, as the runner last had it */
	char key[SYNCD_FOUND + 1][SYNCD_ID];
	int nkeys, cur;
	unsigned char sound[SYNCD_FOUND + 6];
	bool linked;
} found_page;

static int found_build(void *ctx, menu_row *rows, int max, const char **heading)
{
	found_page *pg = ctx;
	char was[SYNCD_ID] = "";
	sync_run r = syncd_run();
	bool net = r != SR_NO_NETWORK && r != SR_NEEDS_WIFI;
	int i, n = 0, at = -1;

	(void)max;
	*heading = T(S_SYNC_ADD_COMPUTER);
	if (pg->cur >= 0 && pg->cur < pg->nkeys) snprintf(was, sizeof was, "%s", pg->key[pg->cur]);
	pg->nf = net ? syncd_found_list(pg->f, SYNCD_FOUND) : 0;
	for (i = 0; i < pg->nf; i++) {
		const syncd_found *f = &pg->f[i];
		const char *label = f->name[0] ? f->name : f->addr[0] ? f->addr : f->short_id;

		pg->sound[n] = MENU_SND_OWN;   /* A's sound is the pick's (found_key) */
		rows[n] = (menu_row){ private_name(label), label == f->short_id ? NULL : private_name(f->short_id), true };
		snprintf(pg->key[n], SYNCD_ID, "%s", f->id);
		if (was[0] && !strcmp(was, f->id)) at = n;
		n++;
	}
	pg->sound[n] = 0;
	rows[n] = (menu_row){ T(S_SYNC_AWAY), NULL, true };
	snprintf(pg->key[n], SYNCD_ID, "away");
	if (!strcmp(was, "away")) at = n;
	n++;
	pg->nkeys = n;
	rows[n++] = MENU_RULE;
	/* What it is doing: looking (it keeps looking), Syncthing starting,
	 * or no Wi-Fi */
	rows[n++] = MENU_NOTE(!net ? T(S_MENU_NEEDS_WIFI) : syncd_failed() ? T(S_SYNC_START_FAILED)
	                      : syncd_starting() ? T(S_SYNC_STARTING) : T(S_SYNC_LOOKING_ST));
	/* The list changed under the cursor: it stays on the same row */
	if (at >= 0 && at != pg->cur) menu_cursor_to(at);
	return n;
}

static menu_result found_key(app *a, void *ctx, in_button key, int sel)
{
	found_page *pg = ctx;

	if (key != IN_ACCEPT || sel < 0 || sel >= pg->nkeys) return MENU_STAY;
	if (!strcmp(pg->key[sel], "away")) {
		page_flush(a);
		if (away_page(a)) { pg->linked = true; return MENU_DONE; }
		return MENU_CHANGED;
	}
	if (sel < pg->nf) {
		syncd_found f = pg->f[sel];
		syncd_job j;

		if (!syncd_ready() || !(j = syncd_hub_pick(&f))) {
			uisound_play(DS_SOUND_DENY);
			return MENU_STAY;
		}
		uisound_play(DS_SOUND_ACCEPT);
		if (hub_wait_page(a, &f, j)) { pg->linked = true; return MENU_DONE; }
	}
	return MENU_CHANGED;
}

/* Where the cursor is after each pass's keys: the row it is on, as the
 * build that follows finds it again */
static void found_at(app *a, void *ctx, int sel)
{
	(void)a;
	((found_page *)ctx)->cur = sel;
}

static void computer_page(app *a)
{
	static found_page pg;

	if (!engine_up(a, T(S_SYNC_ADD_COMPUTER))) return;
	memset(&pg, 0, sizeof pg);
	pg.cur = -1;
	syncd_look(true);
	/* As wide as a panel gets: a computer's name and its ID side by side */
	menu_run(a, &(menu_style){ .accent = MENU_ZYPEROS, .fixed_w = menu_most_w(), .sound = pg.sound,
	                           .at = found_at },
	         found_build, found_key, &pg);
	syncd_look(false);
}

/* Pair From Away: this handheld's device ID as a QR code, the only place
 * it is ever shown (X: as text, in its eight groups, for typing); a device
 * that added it asks here once it reaches this one, over any network */
static bool away_page(app *a)
{
	const char *heading = T(S_SYNC_AWAY);
	char qr[80], groups[2][40], id[SYNCD_ID], name[SYNCD_NAME], big[160], idline[192];
	bool text = false, asking = false, linked = false;
	syncd_job adding = 0;
	int lv;
	float k;

	if (!engine_up(a, heading)) return false;
	page_flush(a);
	lv = panel_open();
	for (;;) {
		page_key pk = page_input(a);
		page_view pv;

		if (pk == PK_GONE) break;
		memset(&pv, 0, sizeof pv);
		/* Its ID, once Syncthing answered with it */
		snprintf(qr, sizeof qr, "%s%s", LINKPANEL_QR_MARK, syncd_self_id());
		snprintf(groups[0], sizeof groups[0], "%.31s", syncd_self_id());
		snprintf(groups[1], sizeof groups[1], "%s", strlen(syncd_self_id()) > 32 ? syncd_self_id() + 32 : "");
		if (!asking && syncd_ready()) asking = syncd_away_pending(id, sizeof id, name, sizeof name);
		if (adding) {
			/* Accepted: added, and the folders shared with it, the dots
			 * going round meanwhile */
			syncd_job_state js = syncd_job_now(adding);

			if (js == SYNCD_JOB_DONE) {
				uisound_play(DS_SOUND_REWARD);
				snprintf(big, sizeof big, T(S_SYNC_LINKED), private_name(name));
				page_end(a, lv, heading, big, T(S_SYNC_LINKED_LINE));
				linked = true;
				break;
			}
			if (js == SYNCD_JOB_FAILED) {
				uisound_play(DS_SOUND_DENY);
				page_end(a, lv, heading, T(S_SYNC_DID_NOT_ANSWER), NULL);
				break;
			}
			snprintf(big, sizeof big, T(S_SYNC_LINKING), private_name(name));
			pv.big = big;
			pv.dots = true;
			pv.legend = legend2("B", S_KEYHINT_CLOSE, NULL, S_COUNT);
			if (pk == PK_A) uisound_play(DS_SOUND_DENY);
			if (pk == PK_B) { uisound_play(DS_SOUND_BACK); break; }
		} else if (!syncd_ready()) {
			pv.big = syncd_failed() ? T(S_SYNC_START_FAILED) : T(S_SYNC_STARTING);
			pv.dots = !syncd_failed();
			pv.legend = legend2("B", S_KEYHINT_CLOSE, NULL, S_COUNT);
			if (pk == PK_A) uisound_play(DS_SOUND_DENY);
			if (pk == PK_B) { uisound_play(DS_SOUND_BACK); break; }
		} else if (asking) {
			char two[24];

			snprintf(big, sizeof big, T(S_SYNC_ASKS), private_name(name));
			pv.big = big;
			/* Its ID, to compare with its page: a name is anyone's to tell */
			id_two_groups(id, two, sizeof two);
			snprintf(idline, sizeof idline, T(S_SYNC_SERVER_CHECK), two);
			pv.lines[0] = idline;
			pv.secret = true;
			pv.legend = legend2("A", S_SYNC_HINT_ACCEPT, "B", S_KEYHINT_STOP);
			if (pk == PK_A) {
				if ((adding = syncd_away_accept(id, name))) uisound_play(DS_SOUND_ACCEPT);
				else uisound_play(DS_SOUND_DENY);
			}
			if (pk == PK_B) { uisound_play(DS_SOUND_BACK); syncd_away_dismiss(id); asking = false; }
		} else {
			if (text) {
				pv.lines[0] = groups[0];
				pv.secret = true;
				pv.lines[1] = groups[1];
				pv.lines[2] = T(S_SYNC_AWAY_WAIT);
			} else {
				/* The code and what to do with it: the wait is said with
				 * the code as text, where there is room */
				pv.code = qr;
				pv.lines[0] = T(S_SYNC_AWAY_LINE);
			}
			pv.legend = legend2("X", text ? S_SYNC_HINT_HIDE_CODE : S_SYNC_HINT_SHOW_CODE, "B", S_KEYHINT_CLOSE);
			if (pk == PK_X) { uisound_play(text ? DS_SOUND_BACK : DS_SOUND_ACCEPT); text = !text; }
			if (pk == PK_A) uisound_play(DS_SOUND_DENY);
			if (pk == PK_B) { uisound_play(DS_SOUND_BACK); break; }
		}
		if (pk != PK_NONE) page_flush(a);
		if (!panel_frame(a, lv, &k)) continue;
		tick_theme(a);
		page_draw(a, heading, &pv, k);
		ui_frame_rest(8);
	}
	panel_close(a, lv, false);
	page_flush(a);
	return linked;
}

/* ---- What Syncs --------------------------------------------------------- */

typedef struct {
	unsigned char sound[SG_COUNT + 2];
} what_page;

static int what_build(void *ctx, menu_row *rows, int max, const char **heading)
{
	what_page *pg = ctx;
	unsigned m = syncd_groups();
	int g, n = 0;

	(void)max;
	*heading = T(S_SYNC_WHAT);
	for (g = 0; g < SG_COUNT; g++) {
		rows[n] = (menu_row){ T(GROUP_NAME[g]), m & (1u << g) ? T(S_MENU_ON_TITLE) : T(S_MENU_OFF_TITLE), true };
		pg->sound[n++] = MENU_SND_RING;
	}
	rows[n++] = MENU_RULE;
	rows[n++] = MENU_NOTE(T(S_SYNC_WHAT_NOTE));
	rows[n++] = MENU_NOTE(T(S_SYNC_WHAT_MODEL_NOTE));
	return n;
}

static menu_result what_key(app *a, void *ctx, in_button key, int sel)
{
	(void)a; (void)ctx;
	if (key != IN_LEFT && key != IN_RIGHT && key != IN_ACCEPT) return MENU_STAY;
	if (sel < 0 || sel >= SG_COUNT) return MENU_STAY;
	syncd_set_group((sync_group)sel, !(syncd_groups() & (1u << sel)));
	return MENU_STAY;
}

static void what_screen(app *a)
{
	what_page pg;

	memset(&pg, 0, sizeof pg);
	/* Its notes (what never syncs, game options by model) kept in view
	 * under the switches, which scroll above them */
	menu_run(a, &(menu_style){ .accent = MENU_ZYPEROS, .fixed_w = menu_std_width(a), .sound = pg.sound,
	                           .pin_foot = true },
	         what_build, what_key, &pg);
}

/* ---- Devices ------------------------------------------------------------ */

typedef struct {
	syncd_device dev[SYNCD_DEVICES];
	int ndev;
	char via[SYNCD_DEVICES][SYNCD_NAME + 32];
	unsigned char sound[SYNCD_DEVICES + 4];
	/* the one being taken out (Stop Syncing), until Syncthing has it */
	char removing[SYNCD_ID];
	syncd_job remove_job;
} devices_page;

/* A device's row value: Removing while it is taken out; connected, what
 * Syncthing says is left (Scanning, files to send or to get, Up to Date);
 * else when this one last saw it (Syncthing's lastSeen: Seen 3 h ago), or
 * the computer it came through */
static const char *device_value(devices_page *pg, int i)
{
	const syncd_device *d = &pg->dev[i];

	if (pg->removing[0] && !strcmp(pg->removing, d->id)) return T(S_SYNC_REMOVING);
	if (d->connected) {
		if (syncd_scanning()) return T(S_SYNC_SCANNING);
		if (!d->known) return T(S_SYNC_CONNECTED);
		if (d->to_send > 0) snprintf(pg->via[i], sizeof pg->via[i], TN(S_SYNC_TO_SEND, d->to_send), d->to_send);
		else if (d->to_get > 0) snprintf(pg->via[i], sizeof pg->via[i], TN(S_SYNC_TO_GET, d->to_get), d->to_get);
		else return T(S_SYNC_UP_TO_DATE);
		return pg->via[i];
	}
	if (d->seen > 0) {
		syncstat_seen(d->seen, (long long)time(NULL), pg->via[i], sizeof pg->via[i]);
		return pg->via[i];
	}
	if (d->via[0]) {
		snprintf(pg->via[i], sizeof pg->via[i], T(S_SYNC_THROUGH), d->via);
		return pg->via[i];
	}
	return T(S_MENU_NOT_CONNECTED);
}

static int devices_build(void *ctx, menu_row *rows, int max, const char **heading)
{
	devices_page *pg = ctx;
	int i, n = 0;

	(void)max;
	*heading = T(S_SYNC_DEVICES);
	/* Taken out, or Syncthing did not take it: the row goes, or says what
	 * it said before */
	if (pg->remove_job && syncd_job_now(pg->remove_job) != SYNCD_JOB_RUNNING) {
		pg->remove_job = 0;
		pg->removing[0] = '\0';
	}
	pg->ndev = syncd_devices(pg->dev, SYNCD_DEVICES);
	for (i = 0; i < pg->ndev; i++) {
		pg->sound[n] = 0;
		rows[n++] = (menu_row){ private_name(pg->dev[i].name), device_value(pg, i), true };
	}
	if (n) rows[n++] = MENU_RULE;
	pg->sound[n] = 0;
	rows[n++] = (menu_row){ T(S_SYNC_ADD_HANDHELD), NULL, true };
	pg->sound[n] = 0;
	rows[n++] = (menu_row){ T(S_SYNC_ADD_COMPUTER), NULL, true };
	return n;
}

static menu_result devices_key(app *a, void *ctx, in_button key, int sel)
{
	devices_page *pg = ctx;
	int add = pg->ndev ? pg->ndev + 1 : 0;

	if (key != IN_ACCEPT) return MENU_STAY;
	if (sel >= 0 && sel < pg->ndev) {
		char q[256];

		if (pg->remove_job) return MENU_STAY;
		cq_text(CQ_SYNC_STOP, q, sizeof q, private_name(pg->dev[sel].name));
		if (confirm_ask(a, CQ_SYNC_STOP, q) && (pg->remove_job = syncd_device_remove(pg->dev[sel].id)))
			snprintf(pg->removing, sizeof pg->removing, "%s", pg->dev[sel].id);
		return MENU_CHANGED;
	}
	if (sel == add) handheld_page(a);
	else if (sel == add + 1) computer_page(a);
	return MENU_CHANGED;
}

static void devices_screen(app *a)
{
	static devices_page pg;

	memset(&pg, 0, sizeof pg);
	syncd_watch(true);
	menu_run(a, &(menu_style){ .accent = MENU_ZYPEROS, .fixed_w = menu_std_width(a), .sound = pg.sound },
	         devices_build, devices_key, &pg);
	syncd_watch(false);
}

/* ---- the Sync page ------------------------------------------------------- */

enum { SP_ON, SP_STATUS, SP_NOW, SP_DEVICES, SP_WHAT, SP_ROWS };

typedef struct {
	unsigned char sound[SP_ROWS + 4];
	char status[96], devices[64], what[32], trouble[160];
} sync_page;

/* Why a folder will not sync, in plain words: what A on Status says while
 * the row says Card Almost Full or Folder Error (the page's notes are
 * under its rows, out of view on a 4:3 screen). False with no trouble. */
static bool trouble_text(char *out, size_t n)
{
	long free_mb, need_mb;
	syncd_trouble_kind tk = syncd_trouble(&free_mb, &need_mb);

	if (tk == SYNCD_TROUBLE_SPACE) {
		if (free_mb >= 0) snprintf(out, n, T(S_SYNC_CARD_FULL_NOTE), free_mb, need_mb);
		else snprintf(out, n, T(S_SYNC_CARD_FULL_FREE_NOTE), need_mb);
	} else if (tk == SYNCD_TROUBLE_FOLDER)
		snprintf(out, n, "%s", T(S_SYNC_FOLDER_ERROR_NOTE));
	return tk != SYNCD_TROUBLE_NONE;
}

static int page_build(void *ctx, menu_row *rows, int max, const char **heading)
{
	sync_page *pg = ctx;
	syncd_device d[SYNCD_DEVICES];
	unsigned m = syncd_groups();
	int nd = syncd_on() ? syncd_devices(d, SYNCD_DEVICES) : 0, on = 0, g, n = 0;

	(void)max;
	*heading = T(S_SYNC_ROW);
	syncd_value(pg->status, sizeof pg->status);
	if (nd == 1) snprintf(pg->devices, sizeof pg->devices, "%s", private_name(d[0].name));
	else if (nd) snprintf(pg->devices, sizeof pg->devices, TN(S_SYNC_DEVICES_COUNT, nd), nd);
	else snprintf(pg->devices, sizeof pg->devices, "%s", T(S_SYNC_DEVICES_NONE));
	for (g = 0; g < SG_COUNT; g++) on += (m >> g) & 1;
	snprintf(pg->what, sizeof pg->what, T(S_SYNC_WHAT_COUNT), on, SG_COUNT);
	pg->sound[n] = MENU_SND_RING;
	rows[n++] = (menu_row){ T(S_SYNC_ROW), syncd_on() ? T(S_MENU_ON_TITLE) : T(S_MENU_OFF_TITLE), true };
	/* A on Status says why, while a folder will not sync */
	pg->sound[n] = trouble_text(pg->trouble, sizeof pg->trouble) ? 0 : MENU_SND_NO_A;
	rows[n++] = (menu_row){ T(S_SYSMENU_STATUS), pg->status, true };
	/* Sync Now: Checking... from A until its job is done, then no value
	 * again, Status above saying what came of it */
	pg->sound[n] = 0;
	rows[n++] = (menu_row){ T(S_SYNC_SYNC_NOW), syncd_sync_now_running() ? T(S_SYNC_NOW_RUNNING) : NULL, true };
	pg->sound[n] = 0;
	rows[n++] = (menu_row){ T(S_SYNC_DEVICES), pg->devices, true };
	pg->sound[n] = 0;
	rows[n++] = (menu_row){ T(S_SYNC_WHAT), pg->what, true };
	rows[n++] = MENU_RULE;
	rows[n++] = MENU_NOTE(T(S_SYNC_NOTE_EDGES));
	rows[n++] = MENU_NOTE(T(S_SYNC_NOTE_START));
	rows[n++] = MENU_NOTE(T(S_SYNC_NOTE_GAME));
	return n;
}

static menu_result page_key_fn(app *a, void *ctx, in_button key, int sel)
{
	(void)ctx;
	if (sel == SP_ON && (key == IN_LEFT || key == IN_RIGHT || key == IN_ACCEPT)) {
		syncd_set_on(!syncd_on());
		return MENU_CHANGED;
	}
	if (key != IN_ACCEPT) return MENU_STAY;
	switch (sel) {
	case SP_STATUS: {
		char why[192];

		if (trouble_text(why, sizeof why)) result_message(a, T(S_SYNC_ROW), why);
		break;
	}
	case SP_NOW:
		/* Syncthing running or starting: asked (A while it runs is the same
		 * job); else why not, as a page that needs it says */
		if (engine_up(a, T(S_SYNC_SYNC_NOW)) && !syncd_sync_now()) uisound_play(DS_SOUND_DENY);
		break;
	case SP_DEVICES: if (!syncd_on()) { engine_up(a, T(S_SYNC_DEVICES)); break; } devices_screen(a); break;
	case SP_WHAT:    what_screen(a); break;
	default: break;
	}
	return MENU_CHANGED;
}

void sync_row_open(app *a)
{
	static sync_page pg;

	/* No radio and no other network: what it needs, and that any network
	 * will do (my pick: Needs Wi-Fi) */
	if (!sync_row_live()) {
		uisound_play(DS_SOUND_DENY);
		result_message(a, T(S_SYNC_ROW), T(S_SYNC_NEEDS_NET_WHY));
		return;
	}
	memset(&pg, 0, sizeof pg);
	syncd_watch(true);
	menu_run(a, &(menu_style){ .accent = MENU_ZYPEROS, .fixed_w = menu_std_width(a), .sound = pg.sound },
	         page_build, page_key_fn, &pg);
	syncd_watch(false);
}

/* ---- a game's start ----------------------------------------------------- */

/* The game's stem (its file less its extension) and its states' base */
static bool game_names(app *a, int sys, int cursor, const system_cfg **s, const game_entry **ge, char *stem,
                       size_t sn, char *rel_state, size_t rn)
{
	sysview *v = &a->view[sys];
	char st[1024];
	const char *base, *dot, *folder;
	int o;

	if (cursor < 0 || cursor >= v->list.count) return false;
	o = shelf_owner(a, sys, cursor);
	*s = &a->sys.systems[o];
	*ge = &v->list.items[cursor];
	base = strrchr((*ge)->file, '/');
	base = base ? base + 1 : (*ge)->file;
	dot = strrchr(base, '.');
	snprintf(stem, sn, "%.*s", (int)(dot && dot != base ? dot - base : (long)strlen(base)), base);
	/* The auto state's path under the states' folder (.zyperos/) */
	state_path(a, o, *ge, st, sizeof st);
	folder = strstr(st, "/.zyperos/");
	snprintf(rel_state, rn, "%s", folder ? folder + 10 : "");
	return true;
}

void sync_save_dir(app *a, int sys, int cursor, char *out, size_t n)
{
	const system_cfg *s;
	const game_entry *ge;
	char stem[512], rel[1024];

	if (!game_names(a, sys, cursor, &s, &ge, stem, sizeof stem, rel, sizeof rel)) {
		snprintf(out, n, "%s/Saves", P_CARD);
		return;
	}
	syncd_save_dir(game_folder(s, ge), stem, out, n);
}

/* Two Saves (DESIGN.md 11.83): each version by the handheld that played
 * it, when it was left, and what it holds, its picture above the rows (the
 * cursor's lifted) and what A on it does under them */
typedef struct {
	syncd_conflict c[2];
	char label[2][SYNCD_NAME + 8], when[2][64], heading[256];
	unsigned char sound[6];
	SDL_Texture *pic[2];
	int pick, sel;
	time_t now;
} conflict_page;

static conflict_page *g_cp;

/* "Saved 5 min ago": when that version was left, on this handheld's clock */
static void saved_ago(time_t then, time_t now, char *out, size_t n)
{
	long d = (long)(now - then);

	if (d < 60) snprintf(out, n, "%s", T(S_SYNC_CONFLICT_SAVED_NOW));
	else if (d < 3600) snprintf(out, n, T(S_SYNC_CONFLICT_SAVED_MIN), (int)(d / 60));
	else if (d < 86400) snprintf(out, n, T(S_SYNC_CONFLICT_SAVED_HOURS), (int)(d / 3600));
	else snprintf(out, n, T(S_SYNC_CONFLICT_SAVED_DAYS), (int)(d / 86400));
}

/* The two pictures side by side over the rows, the cursor's lifted: a
 * version with no state is the frame with "Save only" in it, so the two
 * never change shape as the cursor moves */
static void conflict_header(app *a, const SDL_Rect *q)
{
	const ds_theme *t = theme();
	const int bw = UI_PANEL_BORDER, gap = DS_GRID * 3;
	const int cw = (q->w - gap) / 2;
	int i;

	if (!g_cp) return;
	for (i = 0; i < 2; i++) {
		SDL_Rect area = { q->x + i * (cw + gap) + bw, q->y + bw, cw - 2 * bw, q->h - 2 * bw }, img = area, frame;
		int tw = 4, th = 3;

		if (g_cp->pic[i]) SDL_QueryTexture(g_cp->pic[i], NULL, NULL, &tw, &th);
		if (tw <= 0 || th <= 0) tw = 4, th = 3;
		if (area.w * th <= area.h * tw) img.h = area.w * th / tw;
		else img.w = area.h * tw / th;
		/* A version with no picture: the frame as wide as its words need */
		if (!g_cp->pic[i]) {
			int need = ui_text_width(ui_font(UI_F_META), T(S_SYNC_CONFLICT_SAVE_ONLY)) + 6 * DS_GRID;

			if (img.w < need) img.w = need < area.w ? need : area.w;
		}
		img.x = area.x + (area.w - img.w) / 2;
		img.y = area.y + (area.h - img.h) / 2;
		frame = (SDL_Rect){ img.x - bw, img.y - bw, img.w + 2 * bw, img.h + 2 * bw };
		if (i == g_cp->sel) ui_lift(a->r, &frame, a->tint, UI_LIFT_FOCUS_SMALL);
		ui_round_rect(a->r, &frame, bw, ui_col(i == g_cp->sel ? t->accent_ink : t->edge, 255));
		if (g_cp->pic[i]) {
			SDL_SetTextureAlphaMod(g_cp->pic[i], i == g_cp->sel ? 255 : 150);
			SDL_RenderCopy(a->r, g_cp->pic[i], NULL, &img);
		} else {
			TTF_Font *fm = ui_font(UI_F_META);
			const char *w = T(S_SYNC_CONFLICT_SAVE_ONLY), *sp = NULL, *c;
			int line = ui_font_line(UI_F_META), cx = img.x + img.w / 2, cy = img.y + img.h / 2;

			SDL_SetRenderDrawBlendMode(a->r, SDL_BLENDMODE_BLEND);
			SDL_SetRenderDrawColor(a->r, t->ground.r, t->ground.g, t->ground.b, 255);
			SDL_RenderFillRect(a->r, &img);
			/* Two lines at the space nearest its middle where one is wider
			 * than the frame ("Nur / Spielstand") */
			if (ui_text_width(fm, w) > img.w - 4 * DS_GRID)
				for (c = w; *c; c++)
					if (*c == ' ' && (!sp || abs((int)(c - w) * 2 - (int)strlen(w)) <
					                         abs((int)(sp - w) * 2 - (int)strlen(w))))
						sp = c;
			if (sp) {
				char one[96];

				snprintf(one, sizeof one, "%.*s", (int)(sp - w), w);
				ui_text(a->r, fm, one, cx, ui_cap_y(fm, cy - line / 2), 0, UI_TEXT_DIM);
				ui_text(a->r, fm, sp + 1, cx, ui_cap_y(fm, cy + line / 2), 0, UI_TEXT_DIM);
			} else
				ui_text(a->r, fm, w, cx, ui_cap_y(fm, cy), 0, UI_TEXT_DIM);
		}
	}
}

/* The header's height: two pictures 11 grid steps tall, so the rows and
 * both notes under them stay in view on a 4:3 screen (the Pixel 2's) */
static int conflict_header_h(app *a)
{
	(void)a;
	return DS_GRID * 11 + menu_pad() / 2;
}

static int conflict_build(void *ctx, menu_row *rows, int max, const char **heading)
{
	conflict_page *pg = ctx;
	int i, n = 0;

	(void)max;
	*heading = pg->heading;
	g_cp = pg;
	/* In the pictures' order: each version by the handheld that played it
	 * (this one's name for this one's, said plainly when not known), and
	 * when it was left */
	for (i = 0; i < 2; i++) {
		snprintf(pg->label[i], sizeof pg->label[i], "%s",
		         pg->c[i].where[0] ? pg->c[i].where : T(S_SYNC_CONFLICT_UNKNOWN));
		saved_ago(pg->c[i].f.mtime, pg->now, pg->when[i], sizeof pg->when[i]);
		pg->sound[n] = 0;
		rows[n++] = (menu_row){ pg->label[i], pg->when[i], true };
	}
	rows[n++] = MENU_RULE;
	/* What A on the cursor's does: goes on where it was left, or starts
	 * from that save */
	rows[n++] = MENU_NOTE(pg->c[pg->sel == 1].resumes ? T(S_SYNC_CONFLICT_RESUMES) : T(S_SYNC_CONFLICT_FROM_SAVE));
	rows[n++] = MENU_NOTE(T(S_SYNC_CONFLICT_NOTE));
	return n;
}

static void conflict_at(app *a, void *ctx, int sel)
{
	conflict_page *pg = ctx;

	(void)a;
	if (sel == 0 || sel == 1) pg->sel = sel;
}

static menu_result conflict_key(app *a, void *ctx, in_button key, int sel)
{
	conflict_page *pg = ctx;

	(void)a;
	if (key != IN_ACCEPT || sel < 0 || sel > 1) return MENU_STAY;
	pg->pick = sel;
	return MENU_DONE;
}

static menu_style conflict_style(app *a, conflict_page *pg)
{
	return (menu_style){ .accent = MENU_ZYPEROS, .fixed_w = menu_std_width(a), .sound = pg->sound,
	                     .header = conflict_header, .header_h = conflict_header_h(a), .at = conflict_at,
	                     .pin_foot = true };
}

static void conflict_free(conflict_page *pg)
{
	int i;

	for (i = 0; i < 2; i++)
		if (pg->pic[i]) SDL_DestroyTexture(pg->pic[i]);
	pg->pic[0] = pg->pic[1] = NULL;
	g_cp = NULL;
}

/* The BIOS files a game's system reads, for the start's wait: its firmware
 * (config/systems.cfg's names), and a DS shelf's dumps (src/dsbios.h) */
static void game_bios(const system_cfg *s, char *out, size_t n)
{
	snprintf(out, n, "%s%s%s", s->disc_bios, s->disc_bios[0] && s->type_bios[0] ? "," : "", s->type_bios);
	if (!strcmp(s->core, "dsperate"))
		snprintf(out + strlen(out), n - strlen(out), "%s%s", out[0] ? "," : "", DSB_NAMES);
}

bool sync_state_from(app *a, int sys, int cursor, char *name, size_t n)
{
	const system_cfg *s;
	const game_entry *ge;
	char stem[512], rel[1024];
	int r;

	name[0] = '\0';
	if (!syncd_on() || !game_names(a, sys, cursor, &s, &ge, stem, sizeof stem, rel, sizeof rel)) return false;
	/* Asked of Sync's thread: a few ms, the keys read, B gives up on it */
	while ((r = syncd_state_by(rel, name, n)) < 0) {
		plat_input_poll(&a->in);
		if (a->in.pressed[IN_BACK] || want_quit) break;
		ui_frame_rest(16);
	}
	if (r != 1) name[0] = '\0';
	return r == 1;
}

/* The supplicant on its way back to a network after a drop (wifi_rejoining),
 * asked at most twice a second: each answer is three wpa_cli forks out of
 * the launcher */
static bool rejoin_now(void)
{
	static unsigned at;
	static bool was;
	unsigned now = plat_now_ms();

	if (!at || now - at >= 500) {
		was = wifi_rejoining();
		at = now;
	}
	return was;
}

bool sync_before_game(app *a, int sys, int cursor)
{
	const system_cfg *s;
	const game_entry *ge;
	char stem[512], rel[1024], base[1024], from[SYNCD_NAME], line[256], tag[16], bios[512];
	const char *folder, *slash;
	unsigned t0 = plat_now_ms();
	int pct;

	if (!syncd_on() || !game_names(a, sys, cursor, &s, &ge, stem, sizeof stem, rel, sizeof rel)) return true;
	folder = game_folder(s, ge);
	game_bios(s, bios, sizeof bios);
	slash = strrchr(rel, '/');
	snprintf(base, sizeof base, "%s", slash ? slash + 1 : rel);
	if (strlen(base) > 11 && !strcmp(base + strlen(base) - 11, ".auto.state")) base[strlen(base) - 11] = '\0';
	/* A newer save on its way: the loading picture says from where, and B
	 * plays with the one this handheld has. The Wi-Fi joining after a wake
	 * is waited for the same way, and so is the supplicant on its way back
	 * after a drop, while its own state says it is (wifi_rejoining): a drop
	 * of a few seconds stops Syncthing, and a start in it would read
	 * nothing on its way and start the older save (an R36S, 2026-12-18:
	 * its link lost 4 s, a start in the middle, the Pixel 2's newer save
	 * already announced). */
	for (;;) {
		bool joining;
		int coming = 0;

		sync_tick(a, false);
		joining = plat_has_wifi() && (menu_wifi(NULL, 0) == WIFI_CONNECTING || (!g_network && rejoin_now()));
		if (!joining) coming = syncd_fetching(folder, stem, base, bios, from, sizeof from, &pct);
		if (!joining && !coming) break;
		plat_input_poll(&a->in);
		if (a->in.pressed[IN_BACK] || want_quit) {
			uisound_play(DS_SOUND_ACCEPT);
			page_flush(a);
			break;
		}
		/* Asked of Sync's thread and not answered yet: a few ms, the
		 * shelf as it is, the keys read */
		if (!joining && coming < 0) {
			ui_frame_rest(16);
			continue;
		}
		if (joining) snprintf(line, sizeof line, "%s", T(S_SYNC_LOADING_WIFI));
		else if (coming == 2) snprintf(line, sizeof line, T(S_SYNC_LOADING_CHECKING), from);
		else if (coming == 3) snprintf(line, sizeof line, T(S_SYNC_LOADING_BIOS), from);
		else snprintf(line, sizeof line, T(S_SYNC_LOADING_GETTING), from);
		loadstate_draw_waiting(a, line, pct >= 0 ? (float)pct / 100.0f : -1.0f,
		                       legend2("B", S_SYNC_HINT_PLAY_WITHOUT, NULL, S_COUNT), plat_now_ms() - t0);
		plat_present();
		ui_frame_rest(16);
	}
	/* What the start waited for Sync, for a log read after the fact: 0 ms
	 * when the events already said nothing is on its way. Every start says
	 * it, with Sync's state, so a start that did not wait says why */
	fprintf(stderr, "sync: the start waited %u ms (%s%s%s)\n", plat_now_ms() - t0, syncrule_run_name(syncd_run()),
	        syncd_ready() ? "" : ", not ready", g_network ? "" : ", no network");
	/* Two saves of it met: both, newer first; A plays the one picked */
	snprintf(tag, sizeof tag, "%s", s->tag);
	{
		static conflict_page pg;
		int i;

		memset(&pg, 0, sizeof pg);
		pg.pick = -1;
		if (!syncd_conflict_find(folder, stem, base, tag, ge->file, pg.c)) {
			syncd_fetch_done();
			return true;
		}
		syncd_fetch_done();
		snprintf(pg.heading, sizeof pg.heading, "%s", T(S_SYNC_CONFLICT_HEADING));
		pg.now = time(NULL);
		/* Each version's picture, as Continue's card shows it */
		for (i = 0; i < 2; i++) {
			char pic[1600];

			syncd_conflict_picture(folder, &pg.c[i], pic, sizeof pic);
			if (pg.c[i].state[0] && pic[0]) pg.pic[i] = IMG_LoadTexture(a->r, pic);
		}
		for (i = 0; i < 2; i++)
			fprintf(stderr, "sync: two saves of %s: %s by %s (%s), %ld s old, %s\n", stem,
			        pg.c[i].state[0] ? pg.c[i].state : pg.c[i].save, pg.c[i].by[0] ? pg.c[i].by : "not known",
			        pg.c[i].where[0] ? pg.c[i].where : "-", (long)(pg.now - pg.c[i].f.mtime),
			        pg.c[i].resumes ? "goes on from its state" : "starts from its save");
		uisound_play(DS_SOUND_ACCEPT);
		{
			menu_style st = conflict_style(a, &pg);

			menu_run(a, &st, conflict_build, conflict_key, &pg);
		}
		conflict_free(&pg);
		if (pg.pick < 0) {
			fprintf(stderr, "sync: two saves of %s: none picked\n", stem);
			return false;
		}
		fprintf(stderr, "sync: two saves of %s: picked %s\n", stem,
		        pg.c[pg.pick].state[0] ? pg.c[pg.pick].state : pg.c[pg.pick].save);
		/* Its save and its auto state together: Continue goes on from
		 * where that device left it */
		if (!syncd_conflict_pick(folder, stem, base, &pg.c[pg.pick]))
			fprintf(stderr, "sync: could not put %s's pick in place\n", stem);
		/* The pick goes on to the others as this game ends */
	}
	return true;
}

/* ---- shots --------------------------------------------------------------- */

static void shot_menu_w(app *a, int (*build)(void *, menu_row *, int, const char **), void *ctx, int sel, int w)
{
	menu_row rows[48];
	const char *heading = "";
	int n = build(ctx, rows, 48, &heading);

	draw_shelf(a);
	ui_scrim(a->r, 0);
	menu_draw(a, heading, rows, n, sel, w, MENU_ZYPEROS);
}

static void shot_menu(app *a, int (*build)(void *, menu_row *, int, const char **), void *ctx, int sel)
{
	shot_menu_w(a, build, ctx, sel, menu_std_width(a));
}

/* A made-up picture for the shots, no game's: a road into hills, and a
 * title's plain ground */
static SDL_Texture *shot_picture(app *a, int which)
{
	SDL_Surface *sf = SDL_CreateRGBSurfaceWithFormat(0, 256, 192, 32, SDL_PIXELFORMAT_RGBA32);
	SDL_Texture *t;
	int x, y;

	if (!sf) return NULL;
	for (y = 0; y < 192; y++)
		for (x = 0; x < 256; x++) {
			Uint8 r, g, b;

			if (which == 0) {
				bool road = y > 96 && abs(x - 128) < (y - 96) * 4 / 3;

				if (y < 70) r = 120, g = 180, b = 240;
				else if (y < 96) r = 70, g = 150, b = 90;
				else if (road) r = 90, g = 90, b = 100;
				else r = 60, g = 130, b = 70;
			} else {
				r = 30, g = 40, b = (Uint8)(90 + y / 4);
				if (y > 80 && y < 112 && x > 48 && x < 208) r = 230, g = 200, b = 60;
			}
			((Uint32 *)sf->pixels)[y * (sf->pitch / 4) + x] = SDL_MapRGBA(sf->format, r, g, b, 255);
		}
	t = SDL_CreateTextureFromSurface(a->r, sf);
	SDL_FreeSurface(sf);
	return t;
}

bool sync_shot(app *a, const char *k)
{
	char big[160], line[160], name[SYNCD_NAME], code[SYNCPAIR_CODE_MAX], qr[80], g0[40], g1[40];
	char idline[192], self_short[SYNCPAIR_SHORT_MAX] = "";
	syncd_device near[LINKPANEL_HOSTS];
	page_view pv;
	int i, n;

	if (!k) return false;
	memset(&pv, 0, sizeof pv);
	syncd_pair_now(name, sizeof name, code, sizeof code);
	if (!strcmp(k, "page") || !strcmp(k, "off") || !strcmp(k, "page-starting") || !strcmp(k, "page-failed") ||
	    !strcmp(k, "page-card-full") || !strcmp(k, "page-folder-error") || !strcmp(k, "page-up-to-date") ||
	    !strcmp(k, "page-now") || !strcmp(k, "page-away")) {
		static sync_page pg;

		memset(&pg, 0, sizeof pg);
		/* Sync Now's: the cursor on it, as after A */
		shot_menu(a, page_build, &pg, !strcmp(k, "page-now") ? SP_NOW : 0);
		return true;
	}
	if (!strcmp(k, "devices") || !strcmp(k, "devices-up-to-date") || !strcmp(k, "devices-one") ||
	    !strcmp(k, "devices-busy") || !strcmp(k, "devices-away") || !strcmp(k, "devices-seen-now")) {
		static devices_page pg;

		memset(&pg, 0, sizeof pg);
		/* Den PC being taken out (Stop Syncing) */
		if (!strcmp(k, "devices-busy")) {
			syncd_device d[SYNCD_DEVICES];

			if (syncd_devices(d, SYNCD_DEVICES) > 1) snprintf(pg.removing, sizeof pg.removing, "%s", d[1].id);
		}
		shot_menu(a, devices_build, &pg, 0);
		return true;
	}
	if (!strcmp(k, "what") || !strcmp(k, "what-bios")) {
		static what_page pg;

		memset(&pg, 0, sizeof pg);
		draw_shelf(a);
		ui_scrim(a->r, 0);
		{
			menu_row rows[48];
			const char *heading = "";
			int n = what_build(&pg, rows, 48, &heading);

			/* and with the cursor on BIOS, the switches scrolled to it */
			menu_draw_styled(a, &(menu_style){ .accent = MENU_ZYPEROS, .fixed_w = menu_std_width(a), .sound = pg.sound,
			                                   .pin_foot = true }, heading, rows, n,
			                 !strcmp(k, "what-bios") ? SG_BIOS : 0);
		}
		return true;
	}
	/* A on Status while a folder will not sync: why */
	if (!strcmp(k, "status-card-full") || !strcmp(k, "status-card-full-unknown") || !strcmp(k, "status-folder-error")) {
		char why[192] = "";

		trouble_text(why, sizeof why);
		draw_shelf(a);
		ui_scrim(a->r, 0);
		result_preview(a, T(S_SYNC_ROW), why);
		return true;
	}
	/* A change Syncthing did not take, after a pick */
	if (!strcmp(k, "computer-failed")) {
		pv.big = T(S_SYNC_DID_NOT_ANSWER);
		pv.legend = legend2("A", S_KEYHINT_CLOSE, NULL, S_COUNT);
		page_draw_at(a, T(S_SYNC_ADD_COMPUTER), &pv, 1.0f, false);
		return true;
	}
	if (!strcmp(k, "conflict") || !strcmp(k, "conflict-save-only") || !strcmp(k, "conflict-unknown")) {
		static conflict_page pg;

		memset(&pg, 0, sizeof pg);
		snprintf(pg.heading, sizeof pg.heading, "%s", T(S_SYNC_CONFLICT_HEADING));
		pg.now = time(NULL);
		/* A race left on the other handheld 3 min ago, this one's at the
		 * menu 24 min ago; or one just now and a save alone 3 days old,
		 * the cursor on the save; or a maker not known, 2 h ago */
		pg.c[0].f.mtime = pg.now - (!strcmp(k, "conflict-save-only") ? 30 : !strcmp(k, "conflict-unknown") ? 7200 : 180);
		snprintf(pg.c[0].where, sizeof pg.c[0].where, "Pixel 2 7F2A");
		snprintf(pg.c[0].state, sizeof pg.c[0].state, "x");
		pg.c[0].resumes = true;
		pg.c[1].f.mtime = pg.now - (!strcmp(k, "conflict-save-only") ? 3 * 86400 : 1440);
		pg.sel = !strcmp(k, "conflict-save-only");
		if (strcmp(k, "conflict-unknown")) {
			snprintf(pg.c[1].where, sizeof pg.c[1].where, "R36S 1A2B");
			pg.c[1].mine = true;
		}
		if (strcmp(k, "conflict-save-only")) {
			snprintf(pg.c[1].state, sizeof pg.c[1].state, "x");
			pg.c[1].resumes = true;
		}
		pg.pic[0] = shot_picture(a, 0);
		if (pg.c[1].state[0]) pg.pic[1] = shot_picture(a, 1);
		{
			menu_style st = conflict_style(a, &pg);
			menu_row rows[48];
			const char *heading = "";
			int n;

			n = conflict_build(&pg, rows, 48, &heading);
			draw_shelf(a);
			ui_scrim(a->r, 0);
			menu_draw_styled(a, &st, heading, rows, n, pg.sel);
		}
		conflict_free(&pg);
		return true;
	}
	if (!strcmp(k, "loading-getting") || !strcmp(k, "loading-wifi") || !strcmp(k, "loading-getting-zima") ||
	    !strcmp(k, "loading-getting-long") || !strcmp(k, "loading-checking") || !strcmp(k, "loading-bios")) {
		/* A handheld's name, a server's, and one of 30 characters */
		if (!strcmp(k, "loading-wifi")) snprintf(line, sizeof line, "%s", T(S_SYNC_LOADING_WIFI));
		else if (!strcmp(k, "loading-bios")) snprintf(line, sizeof line, T(S_SYNC_LOADING_BIOS), "Pixel 2 3B90");
		else if (!strcmp(k, "loading-checking")) snprintf(line, sizeof line, T(S_SYNC_LOADING_CHECKING), "Pixel 2 3B90");
		else snprintf(line, sizeof line, T(S_SYNC_LOADING_GETTING), !strcmp(k, "loading-getting-zima") ? "zimaboard-sync"
		              : !strcmp(k, "loading-getting-long") ? "Living Room Media Server Lab 2" : "Brick 0C11");
		loadstate_draw_waiting(a, line, !strcmp(k, "loading-wifi") ? -1.0f : 0.4f,
		                       legend2("B", S_SYNC_HINT_PLAY_WITHOUT, NULL, S_COUNT), 0);
		return true;
	}
	if (!strcmp(k, "needs-net") || !strcmp(k, "turn-on")) {
		draw_shelf(a);
		ui_scrim(a->r, 0);
		result_preview(a, T(S_SYNC_ROW), !strcmp(k, "needs-net") ? T(S_SYNC_NEEDS_NET_WHY) : T(S_SYNC_TURN_ON_FIRST));
		return true;
	}
	if (!strcmp(k, "handheld-looking") || !strcmp(k, "handheld-list")) {
		n = syncd_near(near, LINKPANEL_HOSTS);
		if (n) {
			pv.big = T(S_SYNC_CHOOSE_HANDHELD);
			for (i = 0; i < n; i++) pv.rows[i] = near[i].name;
			pv.nrows = n;
			pv.legend = legend2("A", S_KEYHINT_PAIR, "B", S_KEYHINT_STOP);
		} else {
			pv.big = T(S_SYNC_LOOKING_HANDHELDS);
			pv.lines[0] = T(S_SYNC_LOOKING_HANDHELDS_LINE);
			pv.dots = true;
			pv.legend = legend2("B", S_KEYHINT_STOP, NULL, S_COUNT);
		}
		page_draw_at(a, T(S_SYNC_ADD_HANDHELD), &pv, 1.0f, false);
		return true;
	}
	if (!strcmp(k, "handheld-code") || !strcmp(k, "incoming")) {
		pv.code = code;
		if (!strcmp(k, "incoming")) {
			syncd_incoming(name, sizeof name, code, sizeof code);
			snprintf(big, sizeof big, T(S_SYNC_WANTS), name);
			pv.big = big;
			pv.lines[0] = T(S_SYNC_COMPARE_BOTH);
			snprintf(line, sizeof line, T(S_SYNC_COMPARE_ASK), name);
			pv.lines[1] = line;
		} else {
			pv.big = T(S_SYNC_COMPARE_BOTH);
			snprintf(line, sizeof line, T(S_SYNC_COMPARE_ASK), name);
			pv.lines[0] = line;
		}
		pv.legend = legend2("A", S_SYNC_HINT_SAME, "B", S_KEYHINT_STOP);
		page_draw_at(a, T(S_SYNC_ADD_HANDHELD), &pv, 1.0f, false);
		return true;
	}
	if (!strcmp(k, "handheld-waiting") || !strcmp(k, "incoming-waiting")) {
		snprintf(big, sizeof big, T(S_SYNC_WAITING_OTHER), name);
		pv.big = big;
		pv.code = !strcmp(k, "handheld-waiting") ? code : NULL;
		pv.lines[0] = T(S_SYNC_WAITING_OTHER_LINE);
		pv.dots = true;
		pv.legend = legend2("B", S_KEYHINT_STOP, NULL, S_COUNT);
		page_draw_at(a, T(S_SYNC_ADD_HANDHELD), &pv, 1.0f, false);
		return true;
	}
	if (!strcmp(k, "handheld-paired") || !strcmp(k, "handheld-no")) {
		if (!strcmp(k, "handheld-paired")) {
			snprintf(big, sizeof big, T(S_SYNC_PAIRED), name);
			pv.big = big;
			pv.lines[0] = T(S_SYNC_PAIRED_LINE);
		} else pv.big = T(S_SYNC_NOT_PAIRED);
		pv.legend = legend2("A", S_KEYHINT_CLOSE, NULL, S_COUNT);
		page_draw_at(a, T(S_SYNC_ADD_HANDHELD), &pv, 1.0f, false);
		return true;
	}
	if (!strcmp(k, "computer-looking") || !strcmp(k, "computer-list") || !strcmp(k, "computer-wifi-off") ||
	    !strcmp(k, "computer-starting") || !strcmp(k, "computer-long")) {
		static found_page pg;

		memset(&pg, 0, sizeof pg);
		pg.cur = -1;
		shot_menu_w(a, found_build, &pg, !strcmp(k, "computer-long") ? 2 : 0, menu_most_w());
		return true;
	}
	if (!strcmp(k, "computer-on") || !strcmp(k, "computer-connected") || !strcmp(k, "computer-sharing")) {
		char id[SYNCD_ID], two[24];

		syncpair_short(syncd_self_id(), self_short, sizeof self_short);
		pv.legend = legend2("B", S_KEYHINT_STOP, NULL, S_COUNT);
		pv.dots = true;
		if (!strcmp(k, "computer-connected")) {
			syncd_hub_state(NULL, 0, id, sizeof id);
			snprintf(big, sizeof big, T(S_SYNC_SERVER_CONNECTED), "Den PC");
			id_two_groups(id, two, sizeof two);
			snprintf(idline, sizeof idline, T(S_SYNC_SERVER_CHECK), two);
			pv.big = big;
			pv.lines[0] = idline;
			pv.secret = true;
			pv.dots = false;
			pv.legend = legend2("A", S_SYNC_HINT_SAME, "B", S_KEYHINT_STOP);
		} else if (!strcmp(k, "computer-sharing")) {
			snprintf(big, sizeof big, T(S_SYNC_SERVER_CONNECTED), "Den PC");
			pv.big = big;
			pv.lines[0] = T(S_SYNC_SERVER_AUTO);
			pv.lines[1] = T(S_SYNC_SERVER_AUTO2);
		} else {
			snprintf(big, sizeof big, T(S_SYNC_SERVER_ADD), syncd_self_name());
			snprintf(idline, sizeof idline, T(S_SYNC_SERVER_ID), self_short);
			pv.big = big;
			pv.lines[0] = idline;
			pv.secret = true;
			pv.lines[1] = T(S_SYNC_SERVER_AUTO);
			pv.lines[2] = T(S_SYNC_SERVER_AUTO2);
		}
		page_draw_at(a, T(S_SYNC_ADD_COMPUTER), &pv, 1.0f, false);
		return true;
	}
	if (!strcmp(k, "computer-linked")) {
		snprintf(big, sizeof big, T(S_SYNC_LINKED), "Den PC");
		pv.big = big;
		pv.lines[0] = T(S_SYNC_LINKED_LINE);
		pv.legend = legend2("A", S_KEYHINT_CLOSE, NULL, S_COUNT);
		page_draw_at(a, T(S_SYNC_ADD_COMPUTER), &pv, 1.0f, false);
		return true;
	}
	if (!strcmp(k, "away-adding")) {
		snprintf(big, sizeof big, T(S_SYNC_LINKING), "Den PC");
		pv.big = big;
		pv.dots = true;
		pv.legend = legend2("B", S_KEYHINT_CLOSE, NULL, S_COUNT);
		page_draw_at(a, T(S_SYNC_AWAY), &pv, 1.0f, false);
		return true;
	}
	if (!strcmp(k, "handheld-starting")) {
		pv.big = T(S_SYNC_STARTING);
		pv.dots = true;
		pv.legend = legend2("B", S_KEYHINT_STOP, NULL, S_COUNT);
		page_draw_at(a, T(S_SYNC_ADD_HANDHELD), &pv, 1.0f, false);
		return true;
	}
	if (!strcmp(k, "away-qr") || !strcmp(k, "away-text")) {
		snprintf(qr, sizeof qr, "%s%s", LINKPANEL_QR_MARK, syncd_self_id());
		snprintf(g0, sizeof g0, "%.31s", syncd_self_id());
		snprintf(g1, sizeof g1, "%s", syncd_self_id() + 32);
		if (!strcmp(k, "away-text")) {
			pv.lines[0] = g0;
			pv.secret = true;
			pv.lines[1] = g1;
			pv.lines[2] = T(S_SYNC_AWAY_WAIT);
		} else {
			pv.code = qr;
			pv.lines[0] = T(S_SYNC_AWAY_LINE);
		}
		pv.legend = legend2("X", !strcmp(k, "away-text") ? S_SYNC_HINT_HIDE_CODE : S_SYNC_HINT_SHOW_CODE,
		                    "B", S_KEYHINT_CLOSE);
		page_draw_at(a, T(S_SYNC_AWAY), &pv, 1.0f, false);
		return true;
	}
	if (!strcmp(k, "away-asks")) {
		char id[SYNCD_ID], two[24];

		syncd_away_pending(id, sizeof id, name, sizeof name);
		snprintf(big, sizeof big, T(S_SYNC_ASKS), private_name(name));
		pv.big = big;
		id_two_groups("AIR6LPZ-7K4PTTV-UXQSMUU-CPQ5YWH-OEDFIIQ-JUG777G-2YQXXR5-YD6AWQR", two, sizeof two);
		snprintf(idline, sizeof idline, T(S_SYNC_SERVER_CHECK), two);
		pv.lines[0] = idline;
		pv.secret = true;
		pv.legend = legend2("A", S_SYNC_HINT_ACCEPT, "B", S_KEYHINT_STOP);
		page_draw_at(a, T(S_SYNC_AWAY), &pv, 1.0f, false);
		return true;
	}
	/* value-*: MENU's row draws them (--menu Sync) */
	return false;
}
