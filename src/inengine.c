/* SPDX-License-Identifier: GPL-3.0-only */
/* The one engine from a handheld's codes to the launcher's buttons:
 * src/inengine.h. */
#include "inengine.h"

#include <string.h>

#include "homehold.h"     /* HOME_HOLD_MS */
#include "inmodel.h"
#include "menubutton.h"   /* MB_HOLD_MS */

void ie_init(inengine *e, const device_profile *p)
{
	bool (*take)(in_button) = e->take;
	void (*battery)(void) = e->battery;
	void (*own)(void) = e->own;

	memset(e, 0, sizeof *e);
	e->p = p;
	e->take = take;
	e->battery = battery;
	e->own = own;
	e->vol_as[0] = e->vol_as[1] = IN_NONE;
	e->due = IN_NONE;
	e->menu_as = IN_NONE;
}

in_button ie_code(const device_profile *p, int code)
{
	int i;

	for (i = 0; p && i < p->input.n_keys; i++)
		if (p->input.keys[i].code == code) return p->input.keys[i].b;
	return IN_NONE;
}

bool ie_chord_held(const inengine *e, in_button b)
{
	return e->menu && b > IN_NONE && b < IN_COUNT && e->taken[b];
}

/* MENU went down or up: held, and pressed as it is let go when no chord was
 * made under it */
static void menu_edge(inengine *e, const ie_sink *s, bool down)
{
	if (down && !e->menu) {
		e->menu = true;
		e->menu_chorded = false;
		s->hold(s->ctx, IN_MENU, true);
	} else if (!down && e->menu) {
		e->menu = false;
		s->hold(s->ctx, IN_MENU, false);
		if (!e->menu_chorded) s->press(s->ctx, IN_MENU);
	}
}

/* A volume key: brightness under MENU where the handheld has no keys of its
 * own for it; let go as whatever it went down as, so MENU let go first leaves
 * no brightness key stuck down */
static void volume_edge(inengine *e, const ie_sink *s, bool up, bool down)
{
	const int k = up ? 0 : 1;

	if (down) {
		if (e->p && e->p->chords.bright == DEV_BRIGHT_MENU_VOL && e->menu) {
			e->vol_as[k] = up ? IN_BRIGHTUP : IN_BRIGHTDN;
			e->menu_chorded = true;
		} else {
			e->vol_as[k] = up ? IN_VOLUP : IN_VOLDN;
		}
		s->set(s->ctx, e->vol_as[k], true);
	} else if (e->vol_as[k] != IN_NONE) {
		s->set(s->ctx, e->vol_as[k], false);
		e->vol_as[k] = IN_NONE;
	}
}

/* MENU's chord: true when it takes `b`'s edge, which nothing else sees */
static bool chord_edge(inengine *e, in_button b, bool down)
{
	if (!down) {
		if (!e->taken[b]) return false;
		e->taken[b] = false;
		return true;
	}
	if (!e->menu || !e->take || e->capture || !e->take(b)) return false;
	e->taken[b] = true;
	e->menu_chorded = true;
	e->due = b;
	return true;
}

/* L2 or R2 as a tap let go, where both together are the battery's lights:
 * pressed as it is let go, and only when the other was not pressed with it
 * since both were last up */
static void tap_edge(inengine *e, const ie_sink *s, in_button b, bool down)
{
	const int i = b == IN_R2;
	const bool both = e->lr2[0] && e->lr2[1];

	e->lr2[i] = down;
	if (chord_edge(e, b, down)) {
		if (!e->lr2[0] && !e->lr2[1]) e->lr2_chorded = false;
		return;
	}
	if (!both && e->lr2[0] && e->lr2[1]) {
		if (e->p->chords.battery_chord && e->battery && !e->capture) e->battery();
		e->lr2_chorded = true;
	}
	if (!down && !e->lr2_chorded) {
		s->set(s->ctx, b, true);
		e->tap[b] = true;
	}
	if (!e->lr2[0] && !e->lr2[1]) e->lr2_chorded = false;
}

static void source(inengine *e, const ie_sink *s, in_button b, int src, bool down);

/* A button other than SELECT held now, the d-pad's and the sticks' pushes,
 * the level keys and POWER aside: what makes SELECT, as it comes, a game's
 * combo at once (the soft reset, A+B+START+SELECT), where the d-pad is how a
 * hand holds the pad to play and still reaches the hold */
static bool combo_held(const inengine *e)
{
	int b;

	for (b = 0; b < IN_COUNT; b++) {
		const in_info *in = in_info_of((in_button)b);

		if (b == IN_SELECT || !e->src[b] || !in) continue;
		if (in->kind == IK_DPAD || in->kind == IK_STICK || in->kind == IK_LEVEL || in->kind == IK_POWER)
			continue;
		return true;
	}
	return false;
}

/* SELECT, where it is MENU's stand-in held (src/menubutton.h): it waits,
 * held with no press, to see whose it is. Let go before the hold, it is
 * SELECT's press, as it is let go; held MB_HOLD_MS alone (ie_tick) it is
 * MENU, held, and opens MENU as it is let go unless a chord took it; a
 * button pressed under it first makes it SELECT's chord, and neither. One
 * already held as it comes makes it a plain SELECT at once. */
static void select_edge(inengine *e, const ie_sink *s, bool down)
{
	if (down) {
		if (combo_held(e)) {
			e->sel_wait = false;
			s->set(s->ctx, IN_SELECT, true);
			return;
		}
		e->sel_wait = true;
		e->sel_chorded = false;
		e->sel_down = e->now;
		s->hold(s->ctx, IN_SELECT, true);
		return;
	}
	if (e->sel_menu) {
		e->sel_menu = false;
		source(e, s, IN_MENU, IE_SRC_AS, false);
		return;
	}
	if (!e->sel_wait) {
		s->set(s->ctx, IN_SELECT, false);
		return;
	}
	e->sel_wait = false;
	s->hold(s->ctx, IN_SELECT, false);
	if (e->sel_chorded) return;
	/* Held long enough with no poll's start between (a stall read the
	 * press and the let-go late): MENU's press all the same */
	if (e->now - e->sel_down >= MB_HOLD_MS) {
		source(e, s, IN_MENU, IE_SRC_AS, true);
		source(e, s, IN_MENU, IE_SRC_AS, false);
		return;
	}
	s->press(s->ctx, IN_SELECT);
}

/* What `b` does as the hand takes it or lets it go */
static void edge(inengine *e, const ie_sink *s, in_button b, bool down)
{
	const in_info *in = in_info_of(b);

	/* A button under SELECT that waits as MENU's stand-in: SELECT's chord,
	 * and no MENU (the level keys and POWER are no game's buttons) */
	if (down && e->sel_wait && b != IN_SELECT && in->kind != IK_LEVEL && in->kind != IK_POWER)
		e->sel_chorded = true;
	/* Under Developer Tools' test SELECT is SELECT alone (ie_capture) */
	if (b == IN_SELECT && e->menu_as == IN_SELECT && !e->capture) {
		select_edge(e, s, down);
		return;
	}
	switch (in->kind) {
	case IK_POWER:
		s->set(s->ctx, b, down);
		return;
	case IK_LEVEL:
		if (b == IN_VOLUP || b == IN_VOLDN) {
			volume_edge(e, s, b == IN_VOLUP, down);
			return;
		}
		break;   /* F1 and F2, the Brick's own: plain keys */
	case IK_KEY:
		if (b == IN_MENU) {
			menu_edge(e, s, down);
			return;
		}
		break;
	case IK_SHOULDER:
		if ((b == IN_L2 || b == IN_R2) && e->p->chords.lr2_taps) {
			tap_edge(e, s, b, down);
			return;
		}
		break;
	case IK_DPAD:
	case IK_FACE:
	case IK_CLICK:
	case IK_STICK:
		break;
	}
	if (chord_edge(e, b, down)) return;
	s->set(s->ctx, b, down);
}

/* MENU and START both held now or not, after an edge of either: since when,
 * for Home's pill (ie_home_hold). Together they are Home's chord, not MENU's
 * press: MENU's hold ends as under a chord of its own, but in Developer
 * Tools' button test, where no chord takes anything */
static void home_edge(inengine *e)
{
	const bool both = e->menu && e->src[IN_START];

	if (both && !e->home) e->home_at = e->now;
	if (both && !e->capture) e->menu_chorded = true;
	e->home = both;
}

/* `b` held by source `src` or not: what the hand holds changes when the
 * first source takes it or the last lets it go */
static void source(inengine *e, const ie_sink *s, in_button b, int src, bool down)
{
	bool was, now;

	if (!in_info_of(b) || !e->p) return;
	/* A stick's press that is MENU's stand-in is MENU, never itself, but
	 * under Developer Tools' test, where every key is its own; and one held
	 * as itself since before it became the stand-in (the tutorial's R3) is
	 * let go as itself, or it would stay held for good */
	if (b == e->menu_as && (b == IN_R3 || b == IN_L3) && !e->capture &&
	    (down || !(e->src[b] & 1u << src))) {
		b = IN_MENU;
		src = IE_SRC_AS;
	}
	was = e->src[b] != 0;
	if (down) e->src[b] |= (uint8_t)(1u << src);
	else e->src[b] &= (uint8_t)~(1u << src);
	now = e->src[b] != 0;
	/* POWER's let-go is said even when a flush forgot its press: what it is
	 * doing is not in_state's, which the flush emptied too, but a state every
	 * loop shares (platform.c, g_power), and that one still has it down */
	if (was == now && (now || b != IN_POWER)) return;
	s->hand(s->ctx, b, now);
	edge(e, s, b, now);
	if (b == IN_MENU || b == IN_START) home_edge(e);
	if (b == IN_MENU && now && src != IE_SRC_AS && e->own) e->own();
}

bool ie_key(inengine *e, const ie_sink *s, int code, int value)
{
	const in_button b = ie_code(e->p, code);

	if (b == IN_NONE) return false;
	if (value != 2) source(e, s, b, IE_SRC_PAD, value != 0);
	return true;
}

void ie_button(inengine *e, const ie_sink *s, in_button b, bool down)
{
	source(e, s, b, IE_SRC_KEYS, down);
}

/* The stick and the axis (0 x, 1 y) `code` is, false for none */
static bool axis_of(const device_profile *p, int code, int *stick, int *xy)
{
	int i;

	for (i = 0; p && i < DEV_STICKS; i++) {
		const dev_stick *d = &p->input.stick[i];

		if (!d->present) continue;
		if (d->axis_x == code || d->axis_y == code) {
			*stick = i;
			*xy = d->axis_y == code;
			return true;
		}
	}
	return false;
}

bool ie_wants_axis(const device_profile *p, int code)
{
	int st, xy;

	return axis_of(p, code, &st, &xy);
}

void ie_axis(inengine *e, int code, int value, int min, int max, int flat)
{
	int st, xy;

	if (!axis_of(e->p, code, &st, &xy)) return;
	e->axis[st][xy].value = value;
	e->axis[st][xy].min = min;
	e->axis[st][xy].max = max;
	e->axis[st][xy].flat = flat;
	e->axis[st][xy].known = max > min;
	e->moved = true;
}

void ie_abs(inengine *e, int code, int value)
{
	int st, xy;

	if (!axis_of(e->p, code, &st, &xy)) return;
	e->axis[st][xy].value = value;
	e->moved = true;
}

/* Axis `k` (0 x, 1 y) of stick `i`: evdev units taken out of its middle,
 * the table's dead middle or the kernel's flat, whichever is wider */
static int dead_of(const inengine *e, int i, int k)
{
	const int dead = e->p->input.stick[i].dead;

	return e->axis[i][k].flat > dead ? e->axis[i][k].flat : dead;
}

/* Stick `i` where its axes are: each direction it holds or lets go */
static void stick_apply(inengine *e, const ie_sink *s, int i)
{
	const dev_stick *d = &e->p->input.stick[i];
	int rx, ry, x, y, k, dead[2];
	bool was[STICK_DIRS];

	if (!d->present || !e->axis[i][0].known || !e->axis[i][1].known) return;
	/* Read as they are: what the stick held is let go, nothing more */
	if (e->raw) {
		for (k = 0; k < STICK_DIRS; k++)
			if (e->stick[i].held[k]) {
				e->stick[i].held[k] = false;
				source(e, s, (in_button)(d->first + k), IE_SRC_STICK_L + i, false);
			}
		return;
	}
	for (k = 0; k < 2; k++) dead[k] = dead_of(e, i, k);
	memcpy(was, e->stick[i].held, sizeof was);
	x = stickpad_centred(e->axis[i][0].value, e->axis[i][0].min, e->axis[i][0].max, dead[0], &rx);
	y = stickpad_centred(e->axis[i][1].value, e->axis[i][1].min, e->axis[i][1].max, dead[1], &ry);
	/* The two axes on one scale, the smaller range's */
	if (rx != ry && rx > 0 && ry > 0) {
		if (rx > ry) x = (int)((long)x * ry / rx);
		else y = (int)((long)y * rx / ry);
	}
	stickpad_update(&e->stick[i], x, y, rx < ry ? rx : ry);
	for (k = 0; k < STICK_DIRS; k++)
		if (e->stick[i].held[k] != was[k])
			source(e, s, (in_button)(d->first + k), IE_SRC_STICK_L + i, e->stick[i].held[k]);
}

void ie_sync(inengine *e, const ie_sink *s)
{
	int i;

	if (!e->moved || !e->p) return;
	e->moved = false;
	for (i = 0; i < DEV_STICKS; i++) stick_apply(e, s, i);
}

int ie_made_of(const device_profile *p, in_button b, in_button out[2])
{
	if ((b == IN_BRIGHTUP || b == IN_BRIGHTDN) && p && p->chords.bright == DEV_BRIGHT_MENU_VOL) {
		out[0] = IN_MENU;
		out[1] = b == IN_BRIGHTUP ? IN_VOLUP : IN_VOLDN;
		return 2;
	}
	out[0] = b;
	return 1;
}

void ie_menu_as(inengine *e, const ie_sink *s, in_button as)
{
	if (as != IN_R3 && as != IN_L3 && as != IN_SELECT) as = IN_NONE;
	if (as == e->menu_as) return;
	/* What the old one held is let go with no press: SELECT waiting, or
	 * MENU as its stand-in */
	if (e->sel_wait) s->hold(s->ctx, IN_SELECT, false);
	e->sel_wait = e->sel_menu = e->sel_chorded = false;
	if (e->src[IN_MENU] & (1u << IE_SRC_AS)) {
		e->menu_chorded = true;
		source(e, s, IN_MENU, IE_SRC_AS, false);
	}
	e->menu_as = as;
}

void ie_tick(inengine *e, const ie_sink *s, uint32_t now_ms)
{
	e->now = now_ms;
	if (e->capture || !e->sel_wait || e->sel_chorded || now_ms - e->sel_down < MB_HOLD_MS) return;
	/* SELECT alone held long enough: MENU, held, SELECT no more */
	e->sel_wait = false;
	e->sel_menu = true;
	s->hold(s->ctx, IN_SELECT, false);
	source(e, s, IN_MENU, IE_SRC_AS, true);
}

int ie_wait(const inengine *e, uint32_t now_ms)
{
	uint32_t held;

	if (!e->sel_wait || e->sel_chorded) return -1;
	held = now_ms - e->sel_down;
	return held >= MB_HOLD_MS ? 0 : (int)(MB_HOLD_MS - held);
}

int ie_select_hold(const inengine *e, uint32_t now_ms)
{
	uint32_t held;

	if (e->menu_as != IN_SELECT) return -1;
	if (e->sel_menu) return e->menu_chorded ? -1 : MB_HOLD_MS;
	if (!e->sel_wait || e->sel_chorded) return -1;
	held = now_ms - e->sel_down;
	return held >= MB_HOLD_MS ? MB_HOLD_MS : (int)held;
}

int ie_home_hold(const inengine *e, uint32_t now_ms)
{
	uint32_t held;

	if (!e->home) return -1;
	held = now_ms - e->home_at;
	return held >= HOME_HOLD_MS ? HOME_HOLD_MS : (int)held;
}

void ie_poll_begin(inengine *e, const ie_sink *s)
{
	int b;

	for (b = 0; b < IN_COUNT; b++)
		if (e->tap[b]) {
			e->tap[b] = false;
			s->set(s->ctx, (in_button)b, false);
		}
}

in_button ie_due(inengine *e)
{
	const in_button b = e->due;

	e->due = IN_NONE;
	return b;
}

void ie_forget(inengine *e)
{
	int i, k;

	memset(e->src, 0, sizeof e->src);
	memset(e->taken, 0, sizeof e->taken);
	memset(e->tap, 0, sizeof e->tap);
	e->menu = e->menu_chorded = false;
	e->vol_as[0] = e->vol_as[1] = IN_NONE;
	e->due = IN_NONE;
	e->lr2[0] = e->lr2[1] = e->lr2_chorded = false;
	e->sel_wait = e->sel_chorded = e->sel_menu = false;
	e->home = false;
	/* The sticks held nothing; where they are, they are, and the next
	 * report says what they hold */
	for (i = 0; i < DEV_STICKS; i++) {
		for (k = 0; k < STICK_DIRS; k++) e->stick[i].held[k] = false;
	}
	e->moved = true;
}

void ie_capture(inengine *e, bool on)
{
	/* SELECT waiting as MENU's stand-in waits no more: under the test it
	 * is SELECT, and after it a new press starts its wait again */
	e->sel_wait = e->sel_chorded = e->sel_menu = false;
	e->capture = on;
}

void ie_sticks_raw(inengine *e, bool on)
{
	if (e->raw == on) return;
	e->raw = on;
	e->moved = true;
}

bool ie_sticks_pushed(const inengine *e)
{
	int i, k, range;

	if (!e->p) return false;
	for (i = 0; i < DEV_STICKS; i++) {
		if (!e->p->input.stick[i].present || !e->axis[i][0].known || !e->axis[i][1].known) continue;
		for (k = 0; k < 2; k++)
			if (stickpad_centred(e->axis[i][k].value, e->axis[i][k].min, e->axis[i][k].max, dead_of(e, i, k),
			                     &range))
				return true;
	}
	return false;
}

bool ie_stick_at(const inengine *e, int stick, int *x, int *y)
{
	if (!e->p || stick < 0 || stick >= DEV_STICKS || !e->p->input.stick[stick].present ||
	    !e->axis[stick][0].known || !e->axis[stick][1].known)
		return false;
	*x = e->axis[stick][0].value;
	*y = e->axis[stick][1].value;
	return true;
}
