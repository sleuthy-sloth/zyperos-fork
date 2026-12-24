/* SPDX-License-Identifier: GPL-3.0-only */
#include "tour_screen.h"
#include "menukeys_screen.h"

#include "menubutton.h"
#include "aout_route.h"
#include "app.h"
#include "bgm.h"
#include "panel.h"
#include "shelf_draw.h"
#include "stickcal.h"
#include "stickcal_screen.h"
#include "tour.h"
#include "tourdraw.h"
#include "uisound.h"
#include "zyperdraw.h"
#include "zypermark.h"
#include "levels.h"
#include "saver_pick.h"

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

/* ---------- the tutorial -------------------------------------------------- */

/* DESIGN.md 11.10: the first thing a new handheld shows, and again from MENU >
 * Show Tutorial. The steps are src/tour.c's and the screens src/tourdraw.c's;
 * this is the loop that reads the buttons, plays the sounds, turns the real
 * volume and brightness, and lends the drawing Zyper. */

/* Zyper as the tutorial poses him, by the menu's draw_zyper_pose, and on
 * Beard his shadow first, where he stands, so a hop or a breath lifts him
 * off it; popping in, his cells a few at a time. */
void tour_zyper_draw(void *ctx, float cx, float cy, float h, const tour_zyper *z)
{
	app *a = ctx;

	SDL_SetRenderDrawBlendMode(a->r, SDL_BLENDMODE_BLEND);
	if (z->shadow > 0.0f)
		zyper_shadow_draw(a->r, cx, cy, h, z->pose.tilt, z->shadow * (1.0f - z->dim));
	if (z->scale != 1.0f)
		draw_zyper_scaled(a->r, cx, cy, h, &z->pose, z->scale, z->dim, z->alpha);
	else
		draw_zyper_pose(a->r, cx, cy, h, &z->pose, z->dim, z->alpha);
}

/* The power step's stage plays the power-off's own frames, small. */
void tour_poweroff_draw(void *ctx, unsigned t, float cx, float cy, float h,
                        float from_x, Uint8 alpha)
{
	poweroff_zyper((app *)ctx, t, cx, cy, h, from_x, alpha);
}

/* A sound the tutorial asks for (DESIGN.md 9): accept for the welcome's and
 * the finish's A, move or edge for the first move, reward for each lesson,
 * deny for a wrong press and back for START; TOUR_QUIET for none. */
static void tour_sound(int s)
{
	if (s != TOUR_QUIET) uisound_play((ds_sound)s);
}

/* ---- the sticks step ----------------------------------------------------------- *
 *
 * The calibration's measure (src/stickcal.h), run here while the step is
 * on, as Calibrate Sticks runs it (src/stickcal_screen.c): the gains in
 * force read first, every direction at 100, the sticks read as they are;
 * kept and applied once both are done, the step's reward; the gains put
 * back if the step is left before (START skips, POWER). Its gauge is the
 * stage's (tour_hooks' sticks). */
static struct {
	bool         on, saved;
	stickcal_run run;
	int          raw[2][2];
	int          before[STICKCAL_DIRS];
	bool         have_before;
} g_ts;

static void sticks_stage(void *ctx, SDL_Renderer *r, float x, float y, float w, float h, float op, uint32_t now)
{
	const int stick = g_ts.run.stage == SC_REST ? 0 : g_ts.run.stick;
	ds_gauge g;

	(void)ctx;
	/* Over the step's glyph, which stands on the stage's foot half in it */
	stickcal_gauge_of(&g_ts.run, stick, g_ts.raw[stick], now, x + w / 2, y + (h - TOUR_GLYPH_IN) / 2,
	                  (h - TOUR_GLYPH_IN) / 2 - DS_GAUGE_MARGIN, &g);
	g.op = op;
	ds_gauge_draw(r, &g);
}

static void sticks_begin(uint32_t now)
{
	g_ts.have_before = stickcal_read(g_ts.before);
	stickcal_measure();
	plat_sticks_raw(true);
	stickcal_begin(&g_ts.run, g_ts.have_before ? g_ts.before : NULL, now);
	memset(g_ts.raw, 0, sizeof g_ts.raw);
	g_ts.on = true;
	g_ts.saved = false;
}

static void sticks_end(void)
{
	if (!g_ts.on) return;
	if (!g_ts.saved) {
		if (g_ts.have_before) stickcal_write(g_ts.before);
		else stickcal_apply(db_dev());
	}
	plat_sticks_raw(false);
	g_ts.on = false;
}

/* One frame of the measure: its sounds, and the step's reward once kept.
 * Y, from a stick's spin on, skips the stick being measured: the other
 * one's turn, the step's end with nothing kept when it was the last. */
static void sticks_frame(tour *t, const bool pressed[IN_COUNT], uint32_t now)
{
	sc_event e = SC_EV_NONE;
	int i;

	if (pressed[IN_Y] && g_ts.run.stage != SC_REST) {
		fprintf(stderr, "tour: the %s stick skipped\n", g_ts.run.stick ? "right" : "left");
		e = stickcal_skip(&g_ts.run, now);
	}
	for (i = 0; i < 2; i++)
		if (!plat_stick_at(i, &g_ts.raw[i][0], &g_ts.raw[i][1])) g_ts.raw[i][0] = g_ts.raw[i][1] = 0;
	if (e == SC_EV_NONE) e = stickcal_step(&g_ts.run, g_ts.raw[0], g_ts.raw[1], now);
	tour_sticks_at(t, g_ts.run.stage == SC_REST ? 0 : g_ts.run.stage == SC_GO ? 1 : 2, g_ts.run.stick);
	if (e == SC_EV_RESTED) uisound_play(DS_SOUND_MOVE);
	else if (e == SC_EV_WAY) uisound_cue((uis_cue){ DS_SOUND_MOVE, DS_SOUND_HELD_LEVEL });
	else if (e == SC_EV_NEXT) uisound_play(DS_SOUND_ACCEPT);
	else if (e == SC_EV_DONE) {
		const int n = stickcal_finish(&g_ts.run, db_dev(), g_ts.have_before ? g_ts.before : NULL);

		if (!n) {
			/* Both skipped: nothing kept, the step left as it is passed */
			fprintf(stderr, "tour: both sticks skipped, nothing kept\n");
			tour_sound(tour_sticks_skipped(t, now));
			return;
		}
		g_ts.saved = true;
		fprintf(stderr, "tour: the sticks calibrated and kept\n");
		tour_sound(tour_sticks_done(t, now));
	}
}

/* "Show Tutorial is in MENU." over the shelf, after a skip at the first
 * start: for hold-short, in in move and out in fade-out, as a one-line
 * message is (8.2, 11.8). Any press but the levels' puts it away at once,
 * from where it is, and is taken by it: nothing waits on a message. */
static void tour_skip_message(app *a)
{
	const char *s = T(S_TOURRUN_SKIP_MESSAGE);
	const uint32_t at = plat_now_ms();
	uint32_t out = at + DS_MS_HOLD_SHORT, now;

	while (a->running && !want_quit &&
	       (int32_t)((now = plat_now_ms()) - out) < DS_MS_FADE_OUT) {
		float op;
		int b;

		plat_input_poll(&a->in);
		/* As tour_run follows them, and menu_run_body */
		mp4_poll();
		aout_apply(false);
		if (a->in.quit_requested) { a->running = false; return; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) { power_off(a); return; }
		levels_keys(&a->in, BOOST_HIDE);
		for (b = 0; b < IN_COUNT; b++)
			if (a->in.pressed[b] && b != IN_VOLUP && b != IN_VOLDN &&
			    b != IN_BRIGHTUP && b != IN_BRIGHTDN && (int32_t)(now - out) < 0) {
				uisound_play(DS_SOUND_BACK);
				out = now;
			}
		op = tour_ease(TC_OUT, now, at, DS_MS_MOVE)
		   * (1.0f - fminf(1.0f, fmaxf(0.0f, (float)(int32_t)(now - out) / DS_MS_FADE_OUT)));
		tick_tint(a);
		tick_theme(a);
		draw_shelf(a);
		tour_message(a->r, s, op);
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(6);
	}
	redraw_now();
}

/* The tutorial, from its welcome until it is finished or skipped, or POWER
 * turns the handheld off in the middle of it, which leaves it to run again
 * at the next start. `first`: the first start's, which after a skip says
 * where to find it again; from the menu, the player knows. */
/* The tutorial's choices (DESIGN.md 11.10): the settings as they are, as
 * tour_choice_name's indexes, for its steps to start on. */
void tour_settings(const app *a, int at[TOUR_CHOICES])
{
	at[0] = theme_index() == DS_DARK ? 1 : 0;
	at[1] = (int)a->home_layout;          /* Spotlight, Gallery, Grid: home_layout's order */
	at[2] = (int)g_saver_shows;
	at[3] = uisound_setting();
	at[4] = bgm_on() ? 0 : 1;
}

/* Choice `c`'s `v` applied, to be seen and heard as it is looked at, and
 * with `save` written to the key MENU's row writes, as it is kept. The home
 * screen's layout is only previewed until it is kept. */
static void tour_apply(app *a, int c, int v, bool save)
{
	if (c == 0) {
		const appearance k = v ? APPEAR_DARK : APPEAR_LIGHT;
		const int was = theme_index();

		theme_init(k);
		if (save) {
			db_set_str(db_dev(), "appearance", appearance_id(k));
			boot_theme_changed();
		}
		if (theme_index() != was) theme_changed(a);
	} else if (c == 1 && save) {
		a->home_layout = v == 2 ? HOME_GRID : v ? HOME_GALLERY : HOME_SPOTLIGHT;
		db_set_str(db_dev(), "home", home_id(a->home_layout));
		home_reset(&a->home, a->sys_cursor, a->sys.count, plat_now_ms());
	} else if (c == 2 && save) {
		saver_shows_set((saver_shows)v);
	} else if (c == 3) {
		uisound_set(v);
		if (save) db_set_str(db_dev(), "uisounds", uisound_setting_id(v));
	} else if (c == 4) {
		/* Heard while On is looked at: at the first start the music waits
		 * for the shelf, which comes after the tutorial, so it is let go */
		bgm_set_on(v == 0);
		if (v == 0) bgm_hold(BGM_HOLD_START, false);
		if (save) db_set_str(db_dev(), "bgm", bgm_on_id(v == 0));
	}
}

/* Settings' other buttons, for a unit that may not have the MENU key its
 * profile prints (tour_set_other): while MENU is that key and no other */
void tour_other_from(tour *t)
{
	const device_profile *p = plat_profile();
	const mb_choice st = mb_stick(p);

	tour_set_other(t, mb_offered(p, MB_OWN) && mk_menu_button() == MB_OWN, st != MB_COUNT ? mb_stand_in(st) : IN_NONE);
}

void tour_run(app *a, bool first)
{
	const tour_hooks hk = { tour_zyper_draw, tour_poweroff_draw, a, P_ROOT, sticks_stage, saver_pick_draw };
	tour t;
	bool saved = false, shown = false, kept[TOUR_CHOICES] = { false };
	int snd[IN_COUNT], n, i, at[TOUR_CHOICES], looked[TOUR_CHOICES];
	tour_step was_step = TOUR_WELCOME;
	tour_step said_step = TOUR_STEPS;
	/* What Appearance was, Auto too, for a theme looked at and not kept */
	const appearance look_was = theme_appearance();

	bool lang_kept = false;
	/* Settings' other buttons (tour_set_other): the offer up, so SELECT
	 * held is MENU; its answer kept; the own key's presses so far */
	bool other_up = false, other_kept = false;
	unsigned owns;

	/* MENU's chords as MENU > System > Hotkeys has them, for its lesson
	 * and the lock's, and how long SELECT and START open the lock. The
	 * lock's chord is the tutorial's while it runs: its lesson locks a
	 * stand-in on the stage, never the handheld (mk_tour). */
	unsigned locks = mk_tour_locks(), shots = mk_tour_shots();
	{
		const mk_table *m = mk_now();
		char shot[16], lock[16];

		mk_chord(m, MK_SHOT, shot, sizeof shot);
		mk_chord(m, MK_LOCK, lock, sizeof lock);
		tour_menu_keys(mk_in_of(m->key[MK_SHOT]), mk_in_of(m->key[MK_LOCK]), shot, lock);
		tour_lock_hold(m->hold_ms);
	}
	tour_menu_word(mk_menu_word());
	tour_menu_held(mk_menu_held());
	mk_tour(true);
	tour_start(&t, plat_now_ms(), &plat_profile()->chords,
	           dev_tutorial_model(plat_profile(), &plat_profile()->chords));
	tour_lang_from(&t, (int)i18n_lang());
	/* The sticks step where the sticks can be calibrated (the R36S's) */
	tour_set_sticks(&t, plat_stick_tuning_here());
	tour_other_from(&t);
	owns = mk_own_menus();
	tour_settings(a, at);
	tour_choices_from(&t, at);
	memcpy(looked, at, sizeof looked);
	while (!t.over && a->running && !want_quit) {
		uint32_t now;

		plat_input_poll(&a->in);
		/* Where the sound goes, and MP4's answers, as menu_run_body follows
		 * them: a cable or a headset during the tour is heard at once - its
		 * sounds' route is set here before its first press, at boot too -
		 * and an album playing under MENU > Show Tutorial goes on to its
		 * next track (#45). */
		mp4_poll();
		aout_apply(false);
		if (a->in.quit_requested) { a->running = false; break; }
		now = plat_now_ms();
		if (idle_due(a)) { power_off(a); break; }
		/* POWER is the tutorial's in its own step, so it can be tried, and
		 * anywhere else turns the handheld off as on every screen. */
		if (a->in.pressed[IN_POWER]) {
			if (!tour_takes_power(&t)) { power_off(a); break; }
			tour_sound(tour_press(&t, TK_POWER, now));
		}
		/* The levels' keys work in every step, as on every screen, and
		 * answer their own. */
		levels_keys(&a->in, BOOST_HIDE);
		/* The handheld's own MENU key, before its press is read: it has
		 * one, so Settings offers no other */
		if (mk_own_menus() != owns) {
			owns = mk_own_menus();
			tour_own_menu(&t);
		}
		/* MENU and its button during that poll: the lock lesson's press
		 * (and nothing in any other step), the launcher's lock left out;
		 * the screenshot, taken, Settings' MENU (and nothing elsewhere) */
		if (mk_tour_locks() != locks) {
			locks = mk_tour_locks();
			tour_sound(tour_press(&t, TK_LOCK, now));
		}
		if (mk_tour_shots() != shots) {
			shots = mk_tour_shots();
			tour_sound(tour_press(&t, TK_SHOT, now));
		}
		/* SELECT and START held together: the unlock lesson's hold */
		tour_sound(tour_hold(&t, a->in.down[IN_SELECT], a->in.down[IN_START], now));
		tour_set_music(&t, bgm_count() > 0);
		tour_set_empty(&t, no_games(a));
		n = tour_buttons(&t, a->in.pressed, a->in.order, a->in.presses, now, snd);
		/* A choice looked at is applied before its press is heard, so the
		 * sounds' step plays in the voice it lands on; a kept one is saved */
		{
			const int c = tour_choice_of(t.step);

			/* The menu music plays from the moment its step comes on, on
			 * the On it starts on (My note: the menu music plays in that
			 * step while it is on) */
			if (t.step != was_step && t.step == TOUR_MUSIC) tour_apply(a, c, t.pick[c], false);
			was_step = t.step;
			if (c >= 0 && t.pick[c] != looked[c]) {
				tour_apply(a, c, t.pick[c], false);
				looked[c] = t.pick[c];
			}
			if (c >= 0 && t.done && !kept[c]) {
				tour_apply(a, c, t.kept[c], true);
				kept[c] = true;
			}
			/* Skipped with one looked at and not kept: what was saved */
			if (c >= 0 && t.over && !t.done && looked[c] != t.kept[c]) {
				if (c == 0) {
					const int was = theme_index();

					theme_init(look_was);
					if (theme_index() != was) theme_changed(a);
				} else {
					tour_apply(a, c, t.kept[c], false);
				}
				looked[c] = t.kept[c];
			}
		}
		for (i = 0; i < n; i++) tour_sound(snd[i]);
		/* The glyphs light from what the hand holds, the same engine's
		 * as the presses the answers read (src/inengine.h) */
		tour_hands(&t, a->in.held, now);
		tour_tick(&t, now);
		/* Answered with another button: this unit has no MENU key, and
		 * that one is its MENU Button, so the words, the glyphs and the
		 * drawing name it from this frame on */
		if (tour_other(&t) != IN_NONE && !other_kept) {
			mk_no_menu_key(tour_other(&t) == IN_SELECT ? MB_SELECT : tour_other(&t) == IN_L3 ? MB_L3 : MB_R3);
			other_kept = true;
		}
		/* While they are offered SELECT held is MENU, with its pill; the
		 * MENU Button as it is once they are not */
		if (tour_other_up(&t, now) != other_up) {
			other_up = !other_up;
			if (other_up) fprintf(stderr, "tour: another button offered for MENU\n");
			plat_menu_as(mb_stand_in(other_up ? MB_SELECT : mk_menu_button()));
		}
		/* The sticks step's measure, from the frame it comes on until it
		 * is left */
		if (t.step == TOUR_STICKS && !t.over && !g_ts.on) sticks_begin(now);
		if (g_ts.on && (t.step != TOUR_STICKS || t.over)) sticks_end();
		if (g_ts.on && !t.done) sticks_frame(&t, a->in.pressed, now);
		/* Each step as it comes on, for the checks that press through it
		 * (check-menukeys) */
		if (t.step != said_step) {
			said_step = t.step;
			fprintf(stderr, "tour: the %s step\n", TOUR_STEP_NAMES[t.step]);
		}
		/* The language step (DESIGN.md 11.30): the screen in the language
		 * under the cursor from the frame the player moves it there, and
		 * the one kept saved once A leaves the step or START skips the
		 * rest */
		if (t.step == TOUR_LANG && !t.over) {
			const lang f = (lang)tour_lang_focus(&t);

			if (f != i18n_lang()) language_apply(a, f, false);
		} else if (!lang_kept) {
			language_apply(a, (lang)tour_lang_kept(&t), true);
			lang_kept = true;
		}
		tick_theme(a);
		/* Seen once past the power step's press, so the second POWER in
		 * its reward, which turns the handheld off, leaves it seen */
		if (!saved && tour_seen(&t)) {
			tour_save(db_dev(), &t);
			saved = true;
		}
		if (t.over) break;
		/* A whole frame, which the menu it was opened from is not on: that
		 * panel is gone, not left for the shelf to draw leaving */
		g_frame_no++;
		tour_draw(a->r, &t, now, &hk);
		plat_draw_osd(a->r);
		plat_present();
		/* Said once it is on the screen, which check-tour-shots waits for */
		if (!shown) fprintf(stderr, "tour: %s, on the screen\n", first ? "the first start's" : "again");
		shown = true;
		ui_frame_rest(6);
	}
	sticks_end();
	if (other_up) plat_menu_as(mb_stand_in(mk_menu_button()));
	mk_tour(false);
	tour_draw_free();
	if (!saved) tour_save(db_dev(), &t);
	if (t.over && t.skipped && first) tour_skip_message(a);
	redraw_now();
}
