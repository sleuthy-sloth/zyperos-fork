/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_INENGINE_H
#define ZYPEROS_INENGINE_H

/* The one engine from what a handheld reports to the launcher's buttons
 * (DESIGN.md 11.9, "One input model"). Every device file gives it its raw
 * events (ie_key, ie_abs, ie_sync), a keyboard and desk mode their buttons
 * (ie_button), and it does the rest the same way on every handheld, from its
 * profile's table (src/device/devinput.h) and chords (dev_chords):
 *
 * - what the hand holds, each logical button (the sink's `hand`): a key, a
 *   stick's push, both keyboards; the glyphs light from this;
 * - MENU held is held, and opens nothing until it is let go; a button
 *   pressed under it is MENU's chord when the launcher takes it (src/
 *   menukeys.h), its press and its let-go the chord's alone, and MENU then
 *   opens nothing; the volume keys under it are brightness where the
 *   profile says so (DEV_BRIGHT_MENU_VOL);
 * - L2 and R2 as taps let go where the profile says so (lr2_taps), both
 *   together the battery's lights (battery_chord);
 * - a stick's four directions as buttons, at stickpad's lines past its dead
 *   middle (src/stickpad.h), the left one with the d-pad's keys where its
 *   table says, held while either holds.
 *
 * Before this, each device file did its own share of it, and three
 * handhelds drifted: the Brick's MENU skipped the chord rule (#496), the
 * Pixel 2's capture screen lost MENU's glyph (#464), and the R36S's L2,
 * a plain key there, skipped it too (FN+L2 was "That's L2." in the
 * tutorial, and no lock key in Hotkeys). Now no device file decides
 * anything about a button.
 *
 * Pure: no SDL. src/platform.c keeps the one engine of the launcher and
 * gives it in_state as its sink; tools/inmodel-check.c drives it for every
 * profile. */

#include <stdbool.h>
#include <stdint.h>

#include "device/profile.h"
#include "inbutton.h"
#include "stickpad.h"

/* Where a press comes from: the handheld's own keys, a keyboard or desk
 * mode, a stick, and MENU's stand-in (ie_menu_as: R3 or L3 held, from the
 * pad or a keyboard) */
enum { IE_SRC_PAD, IE_SRC_KEYS, IE_SRC_STICK_L, IE_SRC_STICK_R, IE_SRC_AS };

/* What the engine says, as it goes */
typedef struct {
	void *ctx;
	/* A button's edge, pressed as it goes down (plat_set_btn) */
	void (*set)(void *ctx, in_button b, bool down);
	/* MENU held or let go, no press: its press is `press`, as it is let go */
	void (*hold)(void *ctx, in_button b, bool down);
	void (*press)(void *ctx, in_button b);
	/* What the hand holds, whatever the button does with it */
	void (*hand)(void *ctx, in_button b, bool down);
} ie_sink;

typedef struct {
	const device_profile *p;
	/* MENU's chord takes `b` (src/menukeys.h); NULL takes none */
	bool (*take)(in_button b);
	/* L2 and R2 together, where battery_chord: the lights show the level */
	void (*battery)(void);
	/* The handheld's own MENU key went down, itself and not its stand-in;
	 * NULL for nobody to tell */
	void (*own)(void);

	uint8_t   src[IN_COUNT];        /* 1 << IE_SRC_* holding each */
	bool      menu, menu_chorded;   /* MENU held, and a chord made under it */
	in_button vol_as[2];            /* what VOL+ and VOL- went down as */
	bool      taken[IN_COUNT];      /* gone down as MENU's chord */
	in_button due;                  /* the chord to carry out, once */
	bool      lr2[2], lr2_chorded;  /* L2 and R2 held, as taps */
	bool      tap[IN_COUNT];        /* down for this poll alone */
	struct { int value, min, max, flat; bool known; } axis[DEV_STICKS][2];
	bool      moved;
	stickpad  stick[DEV_STICKS];
	/* The sticks read as they are (ie_sticks_raw): no push is a button */
	bool      raw;
	/* MENU's stand-in (src/menubutton.h, ie_menu_as): IN_NONE, IN_R3, IN_L3
	 * or IN_SELECT; and the clock ie_tick gives, for SELECT's hold */
	in_button menu_as;
	uint32_t  now;
	/* SELECT held as the stand-in: down and waiting to see whose it is,
	 * a button pressed under it (its chord, no MENU), MENU for this hold,
	 * and when it went down */
	bool      sel_wait, sel_chorded, sel_menu;
	uint32_t  sel_down;
	/* MENU and START held together (the way Home, tools/zyhome.c), and
	 * since when on the clock ie_tick gives */
	bool      home;
	uint32_t  home_at;
	/* Developer Tools' button test (ie_capture): no chord fires */
	bool      capture;
} inengine;

/* For `p`'s handheld, nothing held */
void ie_init(inengine *e, const device_profile *p);
/* The button `code` is on `p`, IN_NONE for a code it does not send */
in_button ie_code(const device_profile *p, int code);

/* An EV_KEY: 1 down, 0 up, 2 a repeat (nothing). False for a code the
 * profile has no button for, which did nothing */
bool ie_key(inengine *e, const ie_sink *s, int code, int value);
/* A button from a keyboard or desk mode, down or up */
void ie_button(inengine *e, const ie_sink *s, in_button b, bool down);

/* Whether one of the profile's sticks has the EV_ABS `code` */
bool ie_wants_axis(const device_profile *p, int code);
/* An axis's range and flat, as the kernel gives them (EVIOCGABS), and where
 * it is: before an axis is told, its stick moves nothing */
void ie_axis(inengine *e, int code, int value, int min, int max, int flat);
/* An EV_ABS where it is now, and at the report's end (SYN_REPORT, or the
 * read's) each stick taken as a whole */
void ie_abs(inengine *e, int code, int value);
void ie_sync(inengine *e, const ie_sink *s);

/* The buttons the hand holds for a press of `b` on `p`, into `out` (two at
 * most), how many: `b` itself, but for brightness made of MENU and a volume
 * key where the profile says so (DEV_BRIGHT_MENU_VOL). The glyphs light
 * these for that press (tools/inmodel-check.c holds them to it). */
int ie_made_of(const device_profile *p, in_button b, in_button out[2]);

/* At each poll's start: a tap of the last one ends */
void ie_poll_begin(inengine *e, const ie_sink *s);

/* MENU's stand-in, the player's MENU Button (src/menubutton.h): IN_NONE for
 * the handheld's own key alone; IN_R3 or IN_L3, that stick's press MENU's
 * too, held as MENU and never its own button; IN_SELECT, SELECT alone held
 * MB_HOLD_MS MENU (menubutton.h says the rule). Kept by ie_forget, cleared
 * by ie_init. A change lets go of what the old one held; a stick held
 * through one is let go as what it went down as. */
void ie_menu_as(inengine *e, const ie_sink *s, in_button as);
/* The clock, in ms, at each poll's start before its events: SELECT's hold
 * becomes MENU here once held long enough, and its events are stamped with
 * it (a hold is judged as the launcher reads it, as POWER's is) */
void ie_tick(inengine *e, const ie_sink *s, uint32_t now_ms);
/* Until the stand-in's SELECT hold is MENU, at `now_ms`: ms to wait at
 * most, -1 for no limit */
int ie_wait(const inengine *e, uint32_t now_ms);
/* SELECT's hold as the stand-in, for the settings pill (src/osdbar.h's
 * OSDBAR_MENU): ms held, 0 to MB_HOLD_MS, while SELECT waits alone;
 * MB_HOLD_MS once it is MENU, while no chord of MENU's has been made under
 * it (it opens MENU as it is let go); -1 when there is none to show: SELECT
 * up, a button pressed under it first (its chord), a game's SELECT, or a
 * chord made under the hold's MENU */
int ie_select_hold(const inengine *e, uint32_t now_ms);
/* MENU+START's hold, the way Home (tools/zyhome.c, which acts on it), for
 * the settings pill (src/osdbar.h's OSDBAR_HOME): ms both have been held, 0
 * to HOME_HOLD_MS (src/homehold.h), in either order, MENU being the MENU
 * Button as this engine reads it (its own key, a stick's press, SELECT held
 * past its hold); -1 while they are not both held. Both held end MENU's
 * hold as a chord does: its pill goes and it opens nothing as it is let go,
 * Home or not. */
int ie_home_hold(const inengine *e, uint32_t now_ms);
/* At its end: the chord taken, to carry out, IN_NONE for none */
in_button ie_due(inengine *e);
/* MENU and `b`, which a chord took, both held yet */
bool ie_chord_held(const inengine *e, in_button b);
/* Everything held forgotten, no edge said: a flush, whose let-gos are
 * never read. Where the axes are stays. POWER's let-go, read after it, is
 * said all the same. */
void ie_forget(inengine *e);

/* The sticks read as they are, by a screen that draws them (the sticks'
 * calibration, src/stickcal_screen.h): while on, no push of theirs is a
 * button, so a spin moves no cursor and is no wrong press, and the
 * directions they held are let go at the next report's end. Off, the next
 * report says what they hold again. */
void ie_sticks_raw(inengine *e, bool on);
/* Developer Tools' button test (src/devtools.h): while on, MENU's chords
 * take nothing and L2 with R2 shows no battery on the lights, so a chord is
 * its keys held and nothing more, and MENU's stand-in (ie_menu_as) stands
 * in for nothing: SELECT held is SELECT, R3 or L3 itself; what the hand
 * holds and every press are said as ever. Off, the chords and the stand-in
 * are back from the next press. */
void ie_capture(inengine *e, bool on);

/* Whether a hand is on a stick now: either stick off its dead middle, the
 * one a push is measured from (stickpad_centred), raw or not, whether or
 * not the push is a button. A stick resting inside it is not. For Auto
 * Off (src/zyperdraw.c, idle_due): a stick read as it is holds no button,
 * and a push short of the d-pad's line holds none either, yet both are
 * somebody there. */
bool ie_sticks_pushed(const inengine *e);
/* Where stick `stick` (DEV_STICK_*) is, as the kernel last said its two
 * axes; false before both are known */
bool ie_stick_at(const inengine *e, int stick, int *x, int *y);

#endif
