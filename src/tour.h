/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_TOUR_H
#define ZYPEROS_TOUR_H

/* The tutorial, DESIGN.md 11.10: the first thing ZyperOS shows on a handheld
 * whose device database has `tour.done` at 0 (seeded so: tour_wanted), and
 * again from MENU > Show Tutorial. Zyper says hello, and then each button the handheld has is a step
 * of its own: a small loop on the stage shows what the button does, the step
 * waits for the player to press it, and the press is rewarded - Zyper comes
 * up from the bottom edge, hops and cheers, a lime check pops, the progress
 * strip fills, the reward sound plays - and the next step comes on by itself.
 * START skips the rest at any point.
 *
 * Thirteen steps, one per thing to learn, in the order a player needs them:
 * move, open (A), back (B), details (X), favorite (Y, on the details since
 * 2026-11-08, when Y on the shelf became "from the start"), settings (MENU),
 * leaving a game (MENU, then X), locking the screen (MENU and L2; the Pixel 2
 * test of 1.1.1-test.2) and opening it again (SELECT and START held; its
 * test of 1.1.1-test.3: the lesson locked the real launcher, and taught no
 * unlock of its own), music (SELECT), volume, brightness and power. Each is a press, not a reading, so
 * the minute it takes is spent with a thumb on the button rather than on a
 * page of text; MENU > Controls stays the list to look things up in. The
 * shoulders ride on two of them as a note, with no step of their own: L1/R1
 * jump Move Around's little shelf, counting as no move, as Move Around takes
 * LEFT and RIGHT alone; L2/R2 change the song in Music, a wrong press there
 * as anywhere.
 *
 * On a handheld whose sticks can be calibrated (the R36S), the sticks step
 * comes after them, before the choices (my picks in the stick calibration
 * lab, 2026-12-01): the calibration's measure on the stage (src/stickcal.h,
 * the caller's to run), both sticks let go and then each spun round its
 * edge, ending by itself; a press of any button is a wrong one, but Y once a
 * stick's spin has begun: it skips that stick, which keeps what it had (a
 * broken stick never ends its spin), and with both skipped the step is left
 * with nothing kept. START skips, and a skip leaves the sticks as they were.
 *
 * Then five choices make the handheld the player's (2026-11-06, and
 * my picks in the onboarding lab): the theme, the home screen's layout, the
 * screensaver (2026-12-22), the UI sounds and the menu music, each the choices of a MENU row side by side.
 * LEFT and RIGHT look at them, the caller applying the focused one at once
 * so it is seen and heard, and A keeps it, which the caller saves to MENU's
 * own setting. The menu music's step is left out on a card with no tracks.
 *
 * This file is the steps and their clocks: what each button is to the
 * tutorial and which part of a glyph the player's hand holds, what each step
 * waits for, what a press plays, when the next comes on, where a
 * demonstration loop is at any moment, how far each part of the button glyph
 * is pressed, and where Zyper is - his moves from src/zyperrig.c's rig, the
 * menu's, driven by the tutorial's events. No SDL, so tools/tour-check.c
 * drives it. src/tourdraw.c draws it, a pure function of this state and the
 * clock; src/main.c reads the buttons, plays the sounds and changes the real
 * volume and brightness.
 *
 * As I picked it in the tutorial lab (2026-11-04): the welcome and the
 * finish are Zyper's own words in his bubble; during a step Zyper is there
 * only for the reward; and a press of the wrong button gets the deny sound,
 * Zyper's head cocked, the right glyph pulsing twice and his bubble saying
 * which button that was and which to try.
 *
 * Times are milliseconds on any clock that only goes forward (plat_now_ms,
 * or a shot's chosen moment). Every comparison is of a difference, so the
 * clock may wrap. */

#include <stdbool.h>
#include <stdint.h>

#include "db.h"
#include "device/profile.h"   /* dev_chords: the device's MENU, brightness */
#include "i18n_ids.h"   /* LANG_COUNT: the languages the first step offers */
#include "inbutton.h"   /* the launcher's buttons, with no SDL */
#include "zyperrig.h"   /* Zyper's moves, one copy for the menu and here */

typedef enum {
	TOUR_LANG,
	TOUR_WELCOME,
	TOUR_MOVE, TOUR_A, TOUR_B, TOUR_X, TOUR_Y,
	TOUR_MENU, TOUR_QUIT, TOUR_SHOT, TOUR_LOCK, TOUR_UNLOCK,
	TOUR_SELECT, TOUR_VOL, TOUR_BRIGHT, TOUR_POWER,
	TOUR_STICKS,
	TOUR_THEME, TOUR_HOME, TOUR_SAVER, TOUR_SOUNDS, TOUR_MUSIC,
	TOUR_FINISH,
	TOUR_STEPS
} tour_step;

/* The first step asks for the language (DESIGN.md 11.30; my picks in
 * the languages lab, 2026-11-07): Zyper as on the welcome, his bubble saying
 * hello in the language under the cursor, the languages beside him, each in
 * its own words. The cursor starts on the language that was on and moves
 * only when the player moves it (2026-12-09: it used to step to the next
 * language every second until a press, and a press meant for one language
 * could land on the next): UP and DOWN (LEFT and RIGHT too) move it, A
 * keeps it and goes on to the welcome, in it. START skips the rest, keeping
 * the one under the cursor. The caller draws each language as the cursor
 * reaches it (tour_lang_focus) and saves tour_lang_kept. */
#define TOUR_LANGS LANG_COUNT

/* The fourteen steps that teach a button, or two pressed one after the
 * other (Leave a Game, MENU then X), together (Take a Screenshot, MENU and
 * L1; Lock the Screen, MENU and L2) or held together (Unlock the Screen, SELECT and START). */
#define TOUR_FIRST_LESSON TOUR_MOVE
#define TOUR_LESSONS      (TOUR_POWER - TOUR_MOVE + 1)

/* The five that ask, after them, and the sticks step between where the
 * handheld has it. The progress strip counts them all: 19, or 18 on a card
 * with no menu music, and one more with the sticks step. */
#define TOUR_FIRST_CHOICE TOUR_THEME
#define TOUR_CHOICES      (TOUR_MUSIC - TOUR_THEME + 1)
#define TOUR_CHOICE_MAX   4    /* the most any of them offers: the sounds' */

/* Which choice a step is, 0 to TOUR_CHOICES - 1, or -1 for a step that is
 * not one. */
int tour_choice_of(tour_step s);
/* How many choices a choice step offers, 0 for another; and each one's name
 * as it is drawn under it, which is MENU's row value: the theme 0 Light, 1
 * Dark; the home screen 0 Spotlight, 1 Gallery, 2 Grid; the screensaver 0 Clock, 1
 * Game Videos, 2 Album (src/panel.h's saver_shows); the sounds 0 Wood, 1 Glass,
 * 2 Bubble, 3 Off (uisound's setting order); the music 0 On, 1 Off. */
int         tour_choice_count(tour_step s);
const char *tour_choice_name(tour_step s, int i);

/* A press, as the launcher reads it: one call of tour_press each. VOL and
 * BRIGHT are either direction, whatever the device calls them (the Pixel 2's
 * MENU+VOL, the Brick's F1 and F2). */
typedef enum {
	TK_UP, TK_DOWN, TK_LEFT, TK_RIGHT,
	TK_A, TK_B, TK_X, TK_Y, TK_L1, TK_R1, TK_L2, TK_R2,
	TK_START, TK_SELECT, TK_MENU,
	TK_VOL, TK_BRIGHT, TK_POWER,
	/* The sticks' clicks, a wrong press in every step (the R36S's) */
	TK_L3, TK_R3,
	/* The right stick pushed, a direction each, in IN_RS_*'s order (the
	 * R36S's, the Smart Pro's): a wrong press in every step, Move Around's
	 * too, as no screen moves with it, and Zyper names it with its way, as
	 * the left stick's are named, which are the d-pad's four (the R36S test
	 * of 1.1.1-r36s-test.5: the left stick said Left or Up, the right one
	 * only "the right stick"). */
	TK_RS_LEFT, TK_RS_RIGHT, TK_RS_UP, TK_RS_DOWN,
	/* The lock's chord (MENU and its button, src/menukeys.h), which the
	 * tutorial takes in place of the launcher's lock (mk_tour): the lock
	 * lesson's press, and nothing in any other step. The lesson locks a
	 * stand-in on its stage, never the handheld. */
	TK_LOCK,
	/* The screenshot's chord (MENU and its button), which the launcher
	 * takes as on any screen: MENU pressed too, so Settings' press, whose
	 * note names it, and nothing in any other step (the Brick test of
	 * 1.1.1-rc.3: the shot was taken and Settings went on waiting, as a
	 * chord leaves no MENU press of its own). */
	TK_SHOT,
	/* HOME (the Brick Pro's), which goes Home through zyhome, outside the
	 * launcher: nothing in every step, never a wrong press */
	TK_HOME,
	TK_KEYS
} tour_key;

/* What a launcher button is to the tutorial: the d-pad's four, the faces,
 * the shoulders (L1/R1 and L2/R2, a wrong press in every step but L1/R1's jump in Move Around), START, SELECT, MENU,
 * both volume keys as TK_VOL, both brightness keys as TK_BRIGHT, POWER,
 * the sticks' clicks, the right stick's four as TK_RS_*, and HOME. Every button
 * is one (tools/inmodel-check.c); TK_KEYS for IN_NONE or anything out of
 * range. */
tour_key tour_key_of(in_button b);
/* The button's own name, as "That's X." says it in English: Up, A, L1,
 * START... English whatever language is on, for the command line's
 * --tour-wrong; the answer itself says it in the language that is on. */
const char *tour_key_name(tour_key k);

/* The parts of the glyphs that can be seen pressed, by the demonstration or
 * by the player's own hand. The shoulders have no glyph: the handheld's are
 * what shows them pressed (src/tourdevice.h), lit in the lessons whose notes
 * name them - L1/R1 in Move Around, L2/R2 in Music. */
typedef enum {
	TP_UP, TP_DOWN, TP_LEFT, TP_RIGHT,
	TP_A, TP_B, TP_X, TP_Y,
	TP_START, TP_SELECT, TP_MENU,
	TP_VOLDN, TP_VOLUP, TP_F1, TP_F2,
	TP_POWER,
	TP_L1, TP_R1, TP_L2, TP_R2,
	TP_PARTS
} tour_part;

/* What a step's button is drawn as (DESIGN.md 11.9): a face, a pill, the
 * d-pad, the volume rocker, POWER, or the brightness chord, which is the
 * MENU pill, a plus and the rocker on the Pixel 2 and the F1 and F2 pills on
 * the Brick; or two keys by name, "MENU, X" one after the other and
 * "MENU+L2" together, each the handheld's own glyph with the sign between
 * (TG_KEYS, the label). */
/* TG_STICK: the sticks step's, the stick measured as the handheld prints
 * its click (L3, R3). */
typedef enum { TG_FACE, TG_PILL, TG_DPAD, TG_ROCKER, TG_CHORD, TG_POWER, TG_KEYS, TG_STICK } tour_glyph;

typedef enum { TC_OUT, TC_IN, TC_TURN, TC_FADE } tour_curve;

/* A step's demonstration: one press of its button `press_at` ms into the
 * loop and let go at `release_at`; what the press does (the loop's `a`, 0 to
 * 1) starting at `act` and taking `dur` on `curve`; held until `hold`, then
 * undone in `back_ms`, either run backward on `back_curve` (`reverse`) or
 * faded out over the start; and round again every `period`. */
typedef struct {
	tour_part  part;
	int        press_at, release_at;
	int        act, dur;
	tour_curve curve;
	int        hold;
	bool       reverse;
	int        back_ms;
	tour_curve back_curve;
	int        period;
} tour_loop;

/* A step's words in the language that is on (src/i18n.h); a glyph's letter
 * or word and the buttons it names are as printed, in every language. */
typedef struct {
	const char *title;
	const char *line;          /* under the title, meta text-soft; the welcome's
	                            * and the finish's are two lines, "\n" between */
	const char *line_fn;       /* the same where brightness is MENU+VOL, or NULL */
	const char *note;          /* a second line, meta text-dim, or NULL */
	const char *note_done;     /* the second line once the press landed, or NULL */
	tour_glyph  glyph;
	const char *label;         /* a face's letter or a pill's word */
	const char *want;          /* "Try %s." in a wrong press's answer */
	const char *want_fn;
	const tour_loop *loop;     /* NULL for a step with a loop of its own */
} tour_info;

const tour_info *tour_step_info(tour_step s);

/* Leave a Game's loop, ms into it: the game plays, MENU presses at
 * TOUR_QUIT_MENU_AT and the in-game menu opens over it, X presses at
 * TOUR_QUIT_X_AT and the menu closes as the game goes back into its card,
 * held there until TOUR_QUIT_BACK_AT, when the game fades in again. */
#define TOUR_QUIT_LOOP_MS  4200
#define TOUR_QUIT_MENU_AT   600
#define TOUR_QUIT_X_AT     1900
#define TOUR_QUIT_BACK_AT  3700
/* Leave a Game waits this long for X after the player's MENU: then the menu
 * closes and the lesson starts over, MENU first (the Pixel 2 test of
 * 1.1.1-test.3) */
#define TOUR_QUIT_WAIT_MS  3000
/* Take a Screenshot's: a game plays, MENU down at TOUR_SHOT_MENU_AT, its
 * button at TOUR_SHOT_KEY_AT and the pop-up of a saved picture at the
 * stage's foot, gone at TOUR_SHOT_GONE_AT. */
#define TOUR_SHOT_LOOP_MS  3400
#define TOUR_SHOT_MENU_AT   450
#define TOUR_SHOT_KEY_AT    700
#define TOUR_SHOT_GONE_AT  2600
/* Lock the Screen's: MENU down at TOUR_LOCK_MENU_AT, its button at
 * TOUR_LOCK_KEY_AT and the stage goes dark; the lock's panel shows at
 * TOUR_LOCK_SHOW_AT, and the stage comes back at TOUR_LOCK_BACK_AT. */
#define TOUR_LOCK_LOOP_MS  4000
#define TOUR_LOCK_MENU_AT   450
#define TOUR_LOCK_KEY_AT    700
#define TOUR_LOCK_SHOW_AT  1300
#define TOUR_LOCK_BACK_AT  3300
/* Unlock the Screen's, on the stage the lock left dark with its panel:
 * SELECT and START held from TOUR_UNLOCK_HOLD_AT fill the bar until
 * TOUR_UNLOCK_OPEN_AT, the stage comes back, and goes dark again at
 * TOUR_UNLOCK_DARK_AT. The player's own hold fills it in Hold to Unlock's
 * time (tour_unlock_fill). */
#define TOUR_UNLOCK_LOOP_MS  4000
#define TOUR_UNLOCK_HOLD_AT   600
#define TOUR_UNLOCK_OPEN_AT  2100
#define TOUR_UNLOCK_DARK_AT  3400

/* The glyph part a launcher button presses (TP_PARTS for none: the sticks',
 * which have no glyph of the tutorial's) */
tour_part tour_part_of(in_button b);

/* MENU's chords on every screen (src/menukeys.h): the screenshot's and the
 * lock's buttons with MENU, IN_L1 and IN_L2 until the caller says others
 * (MENU > System > Hotkeys), and their names as printed ("MENU+L1"). Each
 * is its own lesson's; the screenshot's lands the MENU lesson too, as MENU
 * alone does. */
void tour_menu_keys(in_button shot, in_button lock, const char *shot_said, const char *lock_said);
in_button tour_menu_key(int i);
/* How long SELECT and START are held to unlock (MENU > System > Hotkeys'
 * Hold to Unlock), for the unlock lesson's line and its hold; 2000 until
 * the caller says */
void tour_lock_hold(unsigned ms);

/* Settings on a unit with no MENU key (2026-12-22). An R36S clone may have no
 * FN though the R36S prints one, and nothing it sends says so: its player had
 * no way on from this lesson but START, and no way to open MENU after it. So
 * where the profile prints a MENU key and MENU is that key, the lesson offers
 * another button once it has waited this long with no MENU pressed: its note
 * asks for the stick's press, where the handheld has one, or SELECT held.
 * Either lands the lesson, and is the unit's MENU Button from then on
 * (src/menubutton.h's mb_no_key, the caller's to keep). Until the offer both
 * are wrong presses, as in any lesson, so a player whose key is there is not
 * led off it; and a wrong press brings the offer at once, as it is what a
 * player with no such key does. */
#define TOUR_OTHER_MS 5000

/* The little shelf on the stage: five systems by their systems.cfg names
 * and accents, the third (SNES) the one in focus, which opens. Content, not
 * chrome, so each is that system's own color; tools/tour-check.c holds the
 * accents to the shipped config/systems.cfg. */
typedef struct { const char *name; unsigned rgb; } tour_little;
#define TOUR_LITTLE_N     5
#define TOUR_LITTLE_FOCUS 2
extern const tour_little TOUR_LITTLE[TOUR_LITTLE_N];

/* How far the corner Zyper is under the bottom edge: 0 up, 1 gone, and on
 * its way from `from` to `to` since t0, in `ms` on `curve`. A new window
 * starts it from where it is, so one window replacing another never snaps
 * him (DESIGN.md 8.2). */
typedef struct {
	float      from, to;
	uint32_t   t0;
	int        ms;
	tour_curve curve;
} tour_rise;

/* The cheer Zyper says for lesson `i` (0 to TOUR_LESSONS - 1). */
const char *tour_cheer(int i);

/* What the step model keeps. Read by the drawing; written only here. */
typedef struct {
	tour_step step;
	uint32_t  step_at;       /* when this step came on */
	uint32_t  prev_at;       /* when the step before it did, 0 if none:
	                          * where a handheld spinning for it was */
	bool      done;          /* its press landed */
	uint32_t  done_at;
	float     a0;            /* where its loop was when the press landed */
	int       moves;         /* the move step: presses so far */
	bool      jumped;        /* the move step: an L1/R1 jump of the player's,
	                          * which is no move but ends the demonstration */
	int       pos;           /* where its little shelf is going, -2 to 2 */
	float     pos_from;      /* and where it was coming from */
	uint32_t  moved_at;
	/* The reward of the step before this one, still going as this comes on. */
	bool      had_reward;
	tour_step last_step;
	uint32_t  last_at;
	/* A press of the wrong button, and Zyper's answer to it. */
	bool      wrong;
	uint32_t  wrong_at;
	char      hint[128];     /* room for the longest language's */
	/* Zyper: the rig his moves come from, the corner's rise, whether this
	 * reward's hop and pant were started, and the hello's moment */
	zr_rig    zy;
	tour_rise rise;
	bool      cheered;
	uint32_t  hello_at;
	uint32_t  next_hop;      /* the finish: his next hop */
	bool      over;          /* finished or skipped */
	bool      skipped;
	uint32_t  end_at;
	/* The device's chords and drawing (src/device/profile.h), from
	 * tour_start: brightness on its own keys or MENU+VOL, MENU seen at its
	 * release, and the handheld beside the lessons (NULL for none) */
	dev_bright bright;
	bool      menu_release;
	const td_model *model;
	/* The choices: the one each step has focused, and the one saved, which
	 * a step starts on and a skip goes back to (tour_choices_from). In a
	 * choice step `pos`, `pos_from` and `moved_at` are its focus moving, as
	 * they are the move step's little shelf. */
	int       pick[TOUR_CHOICES];
	int       kept[TOUR_CHOICES];
	bool      music;         /* the card has menu music: tour_set_music */
	bool      empty;         /* the card has no games: tour_set_empty */
	/* The language step (TOUR_LANG): the one under the cursor and the one
	 * kept; whether the welcome came from it */
	int       lang_pick, lang_kept;
	bool      from_lang;
	/* When the welcome's words come in: his hello's moment, or the moment
	 * the language step handed over to it, Zyper already there */
	uint32_t  say_at;
	struct { bool ever, held; uint32_t down_at, up_at; } hand[TP_PARTS];
	/* The unlock lesson: since when SELECT and START have been held
	 * together, 0 while they are not (tour_hold) */
	uint32_t  unlock_from;
	/* The sticks step: whether it comes (tour_set_sticks), and where its
	 * measure is (tour_sticks_at): 0 the rest, 1 a stick spun, 2 its hold;
	 * the stick measured, 0 the left */
	bool      sticks;
	int       sticks_stage, sticks_stick;
	/* Settings with no MENU key: whether another button is offered
	 * (tour_set_other), the stick's press among them (TK_KEYS for none),
	 * and the one the player answered with (IN_NONE until then) */
	bool      other;
	tour_key  other_stick;
	in_button other_took;
	/* A wrong press brought the offer before its time, and when */
	bool      other_early;
	uint32_t  other_at;
} tour;

/* The language that was on when the tutorial started, which the cursor
 * starts on and a skip goes back to (anything out of range: the first) */
void tour_lang_from(tour *t, int lang);
/* The language under the cursor, 0 to TOUR_LANGS - 1 */
int  tour_lang_focus(const tour *t);
/* The language to keep, once the step is left or the tutorial skipped */
int  tour_lang_kept(const tour *t);

/* From the welcome, at `now`, for a device with chords `c` (its profile's)
 * and its drawing `model` beside the lessons, NULL for none
 * (dev_tutorial_model) */
void tour_start(tour *t, uint32_t now, const dev_chords *c, const td_model *model);
/* The MENU key's word as the handheld prints it (dev_menu_word: "FN" on the
 * R36S), for the tutorial's words that name the key; MENU until set */
void tour_menu_word(const char *w);
/* MENU is opened by holding that key (the MENU Button's Hold SELECT,
 * src/menubutton.h): the lines that say to press it say to hold it */
void tour_menu_held(bool held);

/* Whether Settings offers another button than MENU's own key after
 * TOUR_OTHER_MS, for a unit that may not have it: `stick`, the stick's press
 * it offers with SELECT held, IN_NONE for a handheld with none. Said once as
 * the tutorial starts; off until then */
void tour_set_other(tour *t, bool offers, in_button stick);
/* The handheld's own MENU key was pressed: it has one, and nothing else is
 * offered from here on */
void tour_own_menu(tour *t);
/* Whether the offer is up: the caller makes SELECT held MENU while it is
 * (plat_menu_as), so its hold, its pill and its press are the real ones, and
 * a MENU that comes is SELECT's */
bool tour_other_up(const tour *t, uint32_t now);
/* When the offer came up, or will: TOUR_OTHER_MS into the step, or at the
 * first wrong press before it */
uint32_t tour_other_at(const tour *t);
/* The button the player answered it with, the stick's press or IN_SELECT:
 * the unit's MENU Button from now on, the caller's to keep. IN_NONE until
 * then */
in_button tour_other(const tour *t);
/* The step's note as it is now: the offer while it is up, else the step's
 * own (tour_info), or the one it has once its press landed */
const char *tour_note(const tour *t, uint32_t now);
/* The line under its title as it is now: Settings answered with another
 * button says that button opens settings from now on, its note where that is
 * changed, and holds both longer than a reward (tour-told, not
 * tour-reward), as nothing else in the tutorial says it */
const char *tour_line(const tour *t);
int tour_reward_ms(const tour *t);

/* One press. Returns the sound it plays (a ds_sound, src/design.h), or
 * TOUR_QUIET for none. VOL and BRIGHT are the levels' keys, which the caller
 * has already turned up or down: they answer their own steps, a VOL in the
 * brightness step is a wrong press, and anywhere else they are not the
 * tour's. POWER is the tour's only while tour_takes_power says so. */
#define TOUR_QUIET (-1)
int tour_press(tour *t, tour_key k, uint32_t now);

/* This frame's presses (in_state's `pressed`), every button but POWER, each
 * to tour_press in the order they came (in_state's `order`, `n_order` of
 * them; NULL and 0 for none known, then in the buttons' order), until the
 * tour is over. POWER is the caller's: tour_takes_power says whether it is
 * the tour's, for tour_press with TK_POWER. The sounds they play go into
 * `sounds`; returns how many. */
int tour_buttons(tour *t, const bool pressed[IN_COUNT], const in_button *order, int n_order, uint32_t now,
                 int sounds[IN_COUNT]);

/* Once a frame: a reward that has held its time moves to the next step,
 * and Leave a Game's menu, open TOUR_QUIT_WAIT_MS with no X, closes. */
void tour_tick(tour *t, uint32_t now);

/* Once a frame, SELECT and START as they are held (in_state's `down`): in
 * the unlock lesson, held together for Hold to Unlock's time they open the
 * stand-in lock, its press. The sound it plays, or TOUR_QUIET. */
int tour_hold(tour *t, bool select, bool start, uint32_t now);
/* How full the unlock lesson's bar is, 0 to 1: the player's hold, or 1 once
 * it has opened */
float tour_unlock_fill(const tour *t, uint32_t now);
/* Whether Leave a Game has its MENU and waits for X: MENU's glyph carries
 * the check, so the press is seen counted */
bool tour_quit_menu_in(const tour *t);
/* Whether glyph `i` of a step of two keys by name (TG_KEYS: 0 the first,
 * 1 the second) carries the reward's check in small: Leave a Game's MENU
 * once it counts (tour_quit_menu_in), and its X too once X lands, so each
 * press of the two is seen counted (the R36S test of 1.1.1-test.3: FN had
 * its check and X none); no other step's. */
bool tour_key_checked(const tour *t, int i);

/* The settings as they are, as each choice's index (tour_choice_name), for
 * the choice steps to start on and a skip to go back to. Out of range is 0. */
void tour_choices_from(tour *t, const int at[TOUR_CHOICES]);
/* Whether the card has menu music, so whether the Menu Music step comes:
 * said every pass, as the folder is read on a thread of its own. */
void tour_set_music(tour *t, bool has);
/* Whether the card has no games, so the finish offers to add them, which the
 * empty home after it shows, and not to start playing */
void tour_set_empty(tour *t, bool empty);
/* What A does on the finish, in the language that is on */
const char *tour_finish_go(const tour *t);
/* Whether the sticks step comes: the handheld's sticks can be calibrated
 * (plat_stick_tuning_here), said once as the tutorial starts */
void tour_set_sticks(tour *t, bool has);
/* The sticks step's measure as the caller runs it (src/stickcal.h): its
 * stage (0 the rest, 1 a stick spun, 2 its hold) and the stick measured (0
 * the left, 1 the right), for its words, its glyph and the handheld's lit
 * stick; said every frame of the step */
void tour_sticks_at(tour *t, int stage, int stick);
/* The measure done and kept: the step's reward. The sound it plays, or
 * TOUR_QUIET outside the step or once it has landed. */
int tour_sticks_done(tour *t, uint32_t now);
/* Both sticks skipped (Y, which the caller reads in a stick's spin): nothing
 * was kept, so no reward and no "Saved": the step is left for the next, as
 * if it were passed. The sound to play, TOUR_QUIET out of the step. */
int tour_sticks_skipped(tour *t, uint32_t now);
/* The progress strip: how many segments, and which this step is (the
 * finish: all of them, done). The welcome has none. */
int tour_segments(const tour *t);
int tour_segment(const tour *t);
/* Where a choice step's focus is, 0 to its count - 1, easing in **move**
 * from where it was when it last moved. */
float tour_focus_pos(const tour *t, uint32_t now);

/* Whether POWER belongs to the tour rather than turning the handheld off:
 * in the power step, until it has been pressed. */
bool tour_takes_power(const tour *t);

/* A part of the player's own hand, down or up this frame. */
void tour_hand(tour *t, tour_part p, bool down, uint32_t now);
/* Every part from what the hand holds this frame (in_state's `held`, src/
 * inengine.h), the same on every handheld: MENU held lights MENU, a volume
 * key held under it (brightness) MENU and that half of the rocker, the
 * Brick's F1 and F2 their own; each part the one tour_part_of says, so the
 * glyph lit is the button the answer saw. */
void tour_hands(tour *t, const bool held[IN_COUNT], uint32_t now);

/* ---- where the clocks are, for the drawing ----------------------------------- */

/* A motion token's curve, `ms` long, `at` the start, at `now`: 0 before it
 * starts, 1 from its end. */
float tour_ease(tour_curve c, uint32_t now, uint32_t at, int ms);

/* Ms into a loop `period` long, which starts 500 ms after the step does. */
int tour_loop_time(const tour *t, int period, uint32_t now);

/* A step's loop at `now`: `a` what the press does, 0 to 1, and `back`, how
 * far a faded undo has gone over the start. */
typedef struct { float a, back; } tour_loop_at;
tour_loop_at tour_loop_now(const tour *t, uint32_t now);

/* After the press: from wherever the loop was on to the end. */
float tour_real_a(const tour *t, uint32_t now);

/* Where the move step's little shelf is, -2 to 2, now. */
float tour_shelf_pos(const tour *t, uint32_t now);
/* Move Around's little shelf where it is drawn at `now`: the demonstration's
 * step right and back until the player has moved or jumped it (or the step
 * landed), then tour_shelf_pos. A first press starts from here, so the
 * shelf goes on from where it was seen, with no snap. */
float tour_move_shelf_pos(const tour *t, uint32_t now);

/* How far part `p` of the glyph is pressed, 0 to 1: by the demonstration
 * while the step waits, and by the player's hand. */
float tour_part_press(const tour *t, tour_part p, uint32_t now);

/* A wrong press's pulse of the right glyph, twice in tour-pulse, dying away:
 * 0 to 1, how far it is grown toward its 6%. */
float tour_wrong_pulse(const tour *t, uint32_t now);
/* Whether the wrong press's answer is still showing: hold-short, then out in
 * fade-out. */
bool  tour_wrong_on(const tour *t, uint32_t now);

/* Zyper at `now`, where he is: in the corner of a step (`corner`), `drop`
 * of the way under the bottom edge, or big for the welcome's and the
 * finish's hello (`hello`), `scale` of his size about his feet as he pops in.
 * Never both: at the finish the corner's leaves in **exit** and the hello
 * waits for it. Neither: the corner is empty (between rewards, and in the
 * power step, whose Zyper is the stage's, until its press), or he has not
 * popped in yet. His pose is the rig's (src/zyperrig.c, the menu's moves:
 * the tilt and tongue, a failure's cocked head, the hop and pant, the blink,
 * the breath) with the hello's ear swing on top. */
typedef struct {
	zr_pose pose;
	bool    corner, hello;
	float   drop;
	float   scale;
} tour_zyper_at;
tour_zyper_at tour_zyper_now(const tour *t, uint32_t now);

/* ---- for --shot -------------------------------------------------------------- */

/* A still: `step`, `ms` into it; its press landed `done_ms` ago, or below 0,
 * not yet. The finish includes the preceding power reward, so its first
 * frames show the corner Zyper leaving before the large hello pops in. */
void tour_pose(tour *t, tour_step step, uint32_t now, int ms, int done_ms,
               const dev_chords *c, const td_model *model);
/* And a wrong press of `k`, `ms` ago. */
void tour_pose_wrong(tour *t, tour_key k, uint32_t now, int ms);
/* And, in a choice step, the focus moved to `pick` `ms` ago from the one it
 * started on. */
void tour_pose_pick(tour *t, int pick, uint32_t now, int ms);
/* And the player's first half `ms` ago: Leave a Game's MENU pressed (its
 * check on, the menu open), Unlock the Screen's SELECT and START held. */
void tour_pose_held(tour *t, uint32_t now, int ms);
/* And Settings landed by another button than MENU: SELECT held, or, `stick`,
 * the stick's press it offers (SELECT where the handheld has no stick). */
void tour_pose_other(tour *t, bool stick);

/* ---- the setting ------------------------------------------------------------- */

/* The device database's key, seeded 0 and set to 1 once the tour is seen:
 * finished, skipped, or past the power step's press (tour_seen). */
#define TOUR_DONE_KEY "tour.done"

/* Whether the tutorial is still to be shown on this handheld: the one rule,
 * here and nowhere else. A database that opened with TOUR_DONE_KEY at 0 -
 * seeded so on a new handheld, and on one that ran a ZyperOS from before the
 * tutorial, which therefore shows it once after the upgrade (My call,
 * 2026-11-04). One that did not open says no, or the tutorial would run at
 * every start with nothing to remember it by. */
bool tour_wanted(db *dev);
/* Whether this tour counts as seen: over (finished or skipped), or past the
 * power step's press - the second POWER in that reward turns the handheld
 * off, and a tour that taught every button is not shown again for it. */
bool tour_seen(const tour *t);
/* Remember a tour that is seen. One that is not - POWER, Auto Off or a quit
 * in the middle of it - is not remembered, and runs again at the next start. */
void tour_save(db *dev, const tour *t);

#endif
