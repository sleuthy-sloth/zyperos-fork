/* SELECT as the hotkeys' chord key (src/chord.h): every case of the rule,
 * turn by turn, as the game would read the pad.
 *
 * Offline and instant, like check-screens: it links src/chord.c and nothing
 * else. A turn here is 16 ms, a frame at 60 Hz, and "the game sees" is what
 * cb_input_state answers: the pad, less what is hidden, with what is given. */
#include <stdio.h>
#include <string.h>

#include "../port/design.h"
#include "chord.h"

static int g_fail, g_pass;

static void ck(int cond, const char *what)
{
	if (cond) { g_pass++; return; }
	g_fail++;
	printf("  FAIL %s\n", what);
}

#define SEL   DIATOM_BIT(DIATOM_BTN_SELECT)
#define R1    DIATOM_BIT(DIATOM_BTN_R1)
#define L1    DIATOM_BIT(DIATOM_BTN_L1)
#define R2    DIATOM_BIT(DIATOM_BTN_R2)
#define L2    DIATOM_BIT(DIATOM_BTN_L2)
#define A     DIATOM_BIT(DIATOM_BTN_A)
#define B     DIATOM_BIT(DIATOM_BTN_B)
#define X     DIATOM_BIT(DIATOM_BTN_X)
#define Y     DIATOM_BIT(DIATOM_BTN_Y)
#define START DIATOM_BIT(DIATOM_BTN_START)
#define MENU  DIATOM_BIT(DIATOM_BTN_MENU)
#define ALL   CHORD_KEYS
#define TURN_MS 16

#define MAXT 128
static uint32_t seen[MAXT];
static unsigned acts[MAXT];

/* `n` turns of the pad as `held` gives them, from a fresh chord */
static void run(const uint32_t *held, int n, uint32_t live)
{
	chord c;
	uint32_t was = 0;
	int t;

	chord_reset(&c);
	for (t = 0; t < n; t++) {
		chord_out o = chord_turn(&c, held[t], was, (uint64_t)(1000 + t * TURN_MS), live);

		seen[t] = (held[t] & ~o.hide) | o.give;
		acts[t] = o.acts;
		was = held[t];
	}
}

/* `n` turns of `m` from `at` */
static void fill(uint32_t *h, int at, int n, uint32_t m)
{
	int i;

	for (i = 0; i < n; i++) h[at + i] |= m;
}

static int count(int from, int to, uint32_t bit)
{
	int t, k = 0;

	for (t = from; t < to; t++) k += (seen[t] & bit) != 0;
	return k;
}

static unsigned acts_in(int from, int to)
{
	unsigned a = 0;
	int t;

	for (t = from; t < to; t++) a |= acts[t];
	return a;
}

static void tap(void)
{
	uint32_t h[MAXT] = { 0 };

	/* SELECT held 6 turns and let go: hidden while held, then the game
	 * gets a press of 6 turns, from the turn it went up */
	fill(h, 2, 6, SEL);
	run(h, 30, ALL);
	ck(count(0, 8, SEL) == 0, "a tap: the game does not see SELECT while it is held");
	ck(count(8, 14, SEL) == 6, "a tap: the game gets SELECT for as long as it was held, as it is let go");
	ck(count(14, 30, SEL) == 0, "a tap: and then it is up again");
	ck(acts_in(0, 30) == 0, "a tap is no hotkey");

	/* A one-turn press is given two, so a core that reads every other
	 * frame cannot miss it */
	memset(h, 0, sizeof h);
	fill(h, 2, 1, SEL);
	run(h, 10, ALL);
	ck(count(0, 10, SEL) == 2, "a one-turn tap reaches the game as two turns");
}

static void chords(void)
{
	uint32_t h[MAXT] = { 0 };

	/* SELECT, then R1 three turns later */
	fill(h, 2, 12, SEL);
	fill(h, 5, 4, R1);
	run(h, 30, ALL);
	ck(acts[5] == 1u << CHORD_SAVE, "SELECT+R1 saves, on the turn R1 goes down");
	ck(acts_in(0, 5) == 0 && acts_in(6, 30) == 0, "and only on that turn");
	ck(count(0, 30, SEL) == 0, "the game never sees the SELECT of a chord, held or let go");
	ck(count(0, 30, R1) == 0, "nor its R1");

	memset(h, 0, sizeof h);
	fill(h, 2, 12, SEL);
	fill(h, 4, 2, L1);
	run(h, 30, ALL);
	ck(acts[4] == 1u << CHORD_LOAD, "SELECT+L1 loads");

	/* SELECT held, R2 twice and L2 once: three acts under one SELECT */
	memset(h, 0, sizeof h);
	fill(h, 2, 20, SEL);
	fill(h, 4, 2, R2);
	fill(h, 8, 2, R2);
	fill(h, 12, 2, L2);
	run(h, 30, ALL);
	ck(acts[4] == 1u << CHORD_FASTER && acts[8] == 1u << CHORD_FASTER &&
	   acts[12] == 1u << CHORD_SLOWER, "SELECT held: R2, R2, L2 step faster, faster, slower");
	ck(count(0, 30, SEL | R2 | L2) == 0, "none of it reaches the game");

	/* Pressed in the same turn */
	memset(h, 0, sizeof h);
	fill(h, 3, 6, SEL | R1);
	run(h, 20, ALL);
	ck(acts[3] == 1u << CHORD_SAVE, "SELECT and R1 in one turn: a save");
	ck(count(0, 20, SEL | R1) == 0, "and neither is the game's");

	/* A shoulder held after SELECT is let go stays hidden until it goes up */
	memset(h, 0, sizeof h);
	fill(h, 2, 5, SEL);
	fill(h, 4, 8, R1);
	run(h, 20, ALL);
	ck(count(0, 12, R1) == 0, "a chord's R1 held past SELECT stays hidden until let go");
	ck(count(0, 20, SEL) == 0, "and the SELECT is owed nothing");

	/* Other buttons under a chord's SELECT are the game's */
	memset(h, 0, sizeof h);
	fill(h, 2, 12, SEL);
	fill(h, 4, 2, R1);
	fill(h, 8, 3, A);
	run(h, 20, ALL);
	ck(count(8, 11, A) == 3, "A under a chord's SELECT is the game's");
	ck(count(0, 20, SEL) == 0, "the SELECT stays the hotkeys'");
}

static void game_select(void)
{
	uint32_t h[MAXT] = { 0 };

	/* SELECT, then A: SELECT reaches the game with A, on A's turn */
	fill(h, 2, 12, SEL);
	fill(h, 5, 4, A);
	run(h, 30, ALL);
	ck(count(2, 5, SEL) == 0, "SELECT then A: hidden until A goes down");
	ck((seen[5] & (SEL | A)) == (SEL | A), "and seen with A on A's turn");
	ck(count(5, 14, SEL) == 9, "then the game's, held, until let go");
	ck(count(14, 30, SEL) == 0, "and nothing owed after");

	/* Once SELECT is the game's, R1 is the game's too */
	memset(h, 0, sizeof h);
	fill(h, 2, 12, SEL);
	fill(h, 4, 6, X);
	fill(h, 6, 2, R1);
	run(h, 20, ALL);
	ck(acts_in(0, 20) == 0, "SELECT+X then R1: no hotkey (the N64's C buttons, then R)");
	ck(count(6, 8, R1) == 2, "the R1 is the game's");

	/* The soft reset: A+B+START held, then SELECT. SELECT waits its hold
	 * time, then the game has all four */
	memset(h, 0, sizeof h);
	fill(h, 1, 60, A | B | START);
	fill(h, 3, 50, SEL);
	run(h, 70, ALL);
	{
		int wait = (CHORD_HOLD_MS + TURN_MS - 1) / TURN_MS;

		ck(count(3, 3 + wait, SEL) == 0, "A+B+START then SELECT: SELECT waits");
		ck((seen[3 + wait] & (A | B | START | SEL)) == (A | B | START | SEL),
		   "and after CHORD_HOLD_MS the game sees all four, the soft reset");
	}

	/* SELECT alone, held: the game's after CHORD_HOLD_MS, held, and a
	 * shoulder pressed after that is still a hotkey: a player who holds
	 * SELECT and then looks for R1 gets the save, not an R1 */
	memset(h, 0, sizeof h);
	fill(h, 2, 60, SEL);
	fill(h, 50, 3, R1);
	run(h, 70, ALL);
	{
		int wait = (CHORD_HOLD_MS + TURN_MS - 1) / TURN_MS;

		ck(count(2, 2 + wait, SEL) == 0, "SELECT held alone: hidden for CHORD_HOLD_MS");
		ck(count(2 + wait, 62, SEL) == 60 - wait, "then the game's, held");
		ck(acts[50] == 1u << CHORD_SAVE && acts_in(0, 50) == 0 && acts_in(51, 70) == 0,
		   "and an R1 after it still saves, on its turn");
		ck(count(50, 53, R1) == 0, "and that R1 is not the game's");
	}

	/* SELECT held long, then A, then R1: A made it the game's SELECT, so
	 * the shoulders are the game's again */
	memset(h, 0, sizeof h);
	fill(h, 2, 60, SEL);
	fill(h, 40, 3, A);
	fill(h, 50, 3, R1);
	run(h, 70, ALL);
	ck(acts_in(0, 70) == 0, "SELECT held, A, then R1: no hotkey");
	ck(count(50, 53, R1) == 3, "the R1 is the game's");

	/* SELECT and A in one turn: the game's at once */
	memset(h, 0, sizeof h);
	fill(h, 3, 4, SEL | A);
	run(h, 12, ALL);
	ck(count(3, 7, SEL) == 4, "SELECT and A in one turn: the game's from that turn");

	/* A shoulder held well before SELECT is no chord: it went down for
	 * the game, longer ago than CHORD_LEAD_MS */
	memset(h, 0, sizeof h);
	fill(h, 1, 30, R1);
	fill(h, 14, 4, SEL);
	run(h, 35, ALL);
	ck(acts_in(0, 35) == 0, "R1 held long, then SELECT: no hotkey");
	ck(count(18, 22, SEL) == 4, "and the SELECT is the game's tap");
	ck(count(1, 31, R1) == 30, "and R1 stays the game's throughout");
}

/* Two buttons a player means as one press reach the pad a frame or two
 * apart, either one first */
static void together(void)
{
	uint32_t h[MAXT] = { 0 };

	/* R1 two turns before SELECT, both held */
	fill(h, 3, 8, R1);
	fill(h, 5, 8, SEL);
	run(h, 20, ALL);
	ck(acts[5] == 1u << CHORD_SAVE && acts_in(0, 5) == 0 && acts_in(6, 20) == 0,
	   "R1 a moment before SELECT: a save, on SELECT's turn");
	ck(count(0, 20, SEL) == 0, "the game never sees that SELECT");
	ck(count(3, 5, R1) == 2 && count(5, 20, R1) == 0,
	   "the R1 is the game's only until SELECT came");

	/* L1 one turn before */
	memset(h, 0, sizeof h);
	fill(h, 3, 6, L1);
	fill(h, 4, 6, SEL);
	run(h, 15, ALL);
	ck(acts[4] == 1u << CHORD_LOAD, "L1 a moment before SELECT: a load");

	/* The latest a lead may come */
	memset(h, 0, sizeof h);
	{
		int lead = CHORD_LEAD_MS / TURN_MS;

		fill(h, 3, lead + 6, R1);
		fill(h, 3 + lead, 6, SEL);
		run(h, lead + 15, ALL);
		ck(acts[3 + lead] == 1u << CHORD_SAVE, "R1 CHORD_LEAD_MS before SELECT: still a save");
	}

	/* A shoulder let go before SELECT came is no lead */
	memset(h, 0, sizeof h);
	fill(h, 3, 2, R1);
	fill(h, 6, 4, SEL);
	run(h, 15, ALL);
	ck(acts_in(0, 15) == 0, "R1 tapped and let go, then SELECT: no hotkey");
	ck(count(10, 14, SEL) == 4, "and the SELECT is the game's tap");

	/* A lead is the hotkeys' once: a second SELECT over the same R1 is
	 * no second save */
	memset(h, 0, sizeof h);
	fill(h, 3, 20, R1);
	fill(h, 4, 3, SEL);
	fill(h, 9, 3, SEL);
	run(h, 25, ALL);
	ck(acts[4] == 1u << CHORD_SAVE && acts_in(5, 25) == 0,
	   "one R1 under two SELECTs: one save");

	/* No states: a lead of R1 is no hotkey */
	memset(h, 0, sizeof h);
	fill(h, 3, 8, R1);
	fill(h, 5, 4, SEL);
	run(h, 20, R2 | L2);
	ck(acts_in(0, 20) == 0, "no states: R1 then SELECT does nothing");
}

static void live_keys(void)
{
	uint32_t h[MAXT] = { 0 };

	/* No state on this core: R1 and L1 are no hotkeys, R2 and L2 still are */
	fill(h, 2, 12, SEL);
	fill(h, 5, 3, R1);
	run(h, 20, R2 | L2);
	ck(acts_in(0, 20) == 0, "no states: SELECT+R1 does nothing");
	ck((seen[5] & (SEL | R1)) == (SEL | R1), "and both reach the game on R1's turn");

	memset(h, 0, sizeof h);
	fill(h, 2, 12, SEL);
	fill(h, 5, 3, R2);
	run(h, 20, R2 | L2);
	ck(acts[5] == 1u << CHORD_FASTER, "no states: SELECT+R2 still steps the speed");
}

static void presses(void)
{
	uint32_t h[MAXT] = { 0 };

	/* Two taps close together read as two presses */
	fill(h, 2, 5, SEL);
	fill(h, 8, 5, SEL);
	run(h, 40, ALL);
	{
		int t, ups = 0, on = 0;

		for (t = 1; t < 40; t++) {
			if ((seen[t] & SEL) && !(seen[t - 1] & SEL)) on++;
			if (!(seen[t] & SEL) && (seen[t - 1] & SEL)) ups++;
		}
		ck(on == 2 && ups == 2, "two taps close together reach the game as two presses");
		ck(count(0, 40, SEL) == 10, "of five turns each");
	}

	/* MENU while SELECT waits is no other button */
	memset(h, 0, sizeof h);
	fill(h, 2, 12, SEL);
	fill(h, 4, 2, MENU);
	fill(h, 8, 2, R1);
	run(h, 20, ALL);
	ck(acts[8] == 1u << CHORD_SAVE, "MENU under a waiting SELECT does not give it to the game");
}

/* The keys from the launcher (chord_keys_parse, chord_set_keys): a face
 * button as a hotkey's, a shoulder that is none any more is the game's
 * under SELECT, and a bad spec changes nothing */
static void keys_from_launcher(void)
{
	int key[CHORD_ACTS], def[CHORD_ACTS], i;
	uint32_t h[MAXT] = { 0 };
	chord c;
	uint32_t was = 0;
	unsigned got[MAXT];
	uint32_t vis[MAXT];

	chord_default_keys(def);
	ck(def[CHORD_SAVE] == DIATOM_BTN_R1 && def[CHORD_SHOT] == -1 && def[CHORD_QUIT] == -1,
	   "the keys from the start: the shoulders' four, none for the rest");
	ck(chord_keys_parse("save:r1,load:l1,faster:r2,slower:l2,shot:y,quit:start", key) &&
	   key[CHORD_SHOT] == DIATOM_BTN_Y && key[CHORD_QUIT] == DIATOM_BTN_START &&
	   key[CHORD_SHADER] == -1, "a launcher's keys");
	memcpy(key, def, sizeof key);
	ck(!chord_keys_parse("shot:y,reset:y", key) && !chord_keys_parse("shot:select", key) &&
	   !chord_keys_parse("shot:menu", key) && !chord_keys_parse("zoom:y", key) &&
	   !chord_keys_parse("shot", key) && !chord_keys_parse("shot:y,shot:x", key) &&
	   !memcmp(key, def, sizeof key), "a bad spec, SELECT, MENU or a button twice: refused, untouched");
	ck(chord_keys_parse("none", key) && key[CHORD_SAVE] == -1 && key[CHORD_SLOWER] == -1,
	   "none: no hotkey at all");
	ck(def[CHORD_FFWD] == -1 && chord_keys_parse("faster:r2,ffwd:y", key) &&
	   key[CHORD_FFWD] == DIATOM_BTN_Y && key[CHORD_FASTER] == DIATOM_BTN_R2,
	   "Fast Forward: none from the start, ffwd:y a launcher's key");

	/* SELECT+Y with Y the screenshot's, and R1 no hotkey: SELECT then R1 is
	 * the game's, R1 and SELECT both */
	chord_keys_parse("shot:y", key);
	chord_reset(&c);
	chord_set_keys(&c, key);
	fill(h, 2, 10, SEL);
	fill(h, 5, 3, DIATOM_BIT(DIATOM_BTN_Y));
	fill(h, 30, 10, SEL);
	fill(h, 33, 3, R1);
	for (i = 0; i < 45; i++) {
		chord_out o = chord_turn(&c, h[i], was, (uint64_t)(1000 + i * TURN_MS), chord_keys(&c));

		vis[i] = (h[i] & ~o.hide) | o.give;
		got[i] = o.acts;
		was = h[i];
	}
	ck(got[5] == 1u << CHORD_SHOT, "SELECT+Y: the screenshot, on Y's turn");
	ck(!(vis[5] & DIATOM_BIT(DIATOM_BTN_Y)) && !(vis[6] & DIATOM_BIT(DIATOM_BTN_Y)),
	   "and the game never sees that Y");
	ck(!got[33] && (vis[33] & R1) && (vis[33] & SEL),
	   "R1 no hotkey: SELECT then R1 is the game's, both");
	ck(chord_keys(&c) == DIATOM_BIT(DIATOM_BTN_Y) && chord_key_of(&c, CHORD_SAVE) == 0,
	   "chord_keys: Y alone");
	/* a reset is the keys from the start again */
	chord_reset(&c);
	ck(chord_keys(&c) == (CHORD_KEYS | Y), "chord_reset: the shoulders' four and the Microphone's Y again");
}

/* The Microphone (CHORD_MIC): SELECT+Y from the start, and held, not
 * pressed: chord_holding from its chord until Y is let go, SELECT let go
 * first or not; never while Y is no hotkey (no core listens), where
 * SELECT+Y is the game's as it was */
static void microphone(void)
{
	int key[CHORD_ACTS], def[CHORD_ACTS], i;
	uint32_t h[MAXT] = { 0 }, was = 0, vis[MAXT];
	bool hold[MAXT];
	chord c;

	chord_default_keys(def);
	ck(def[CHORD_MIC] == DIATOM_BTN_Y, "the Microphone: SELECT+Y from the start");
	for (i = 0; i < CHORD_ACTS; i++)
		ck(i == CHORD_MIC || def[i] != DIATOM_BTN_Y, "and Y no other act's from the start");
	ck(chord_keys_parse("save:r1,mic:x", key) && key[CHORD_MIC] == DIATOM_BTN_X && key[CHORD_LOAD] == -1,
	   "mic:x, a launcher's key for it");
	ck(chord_keys_parse("save:r1", key) && key[CHORD_MIC] == -1, "and none where the launcher gives none");

	/* SELECT down at 2, Y at 5, SELECT let go at 10, Y at 20 */
	fill(h, 2, 8, SEL);
	fill(h, 5, 15, Y);
	/* a tap of SELECT+Y: one turn of both */
	fill(h, 30, 3, SEL);
	fill(h, 31, 1, Y);
	chord_reset(&c);
	for (i = 0; i < 40; i++) {
		chord_out o = chord_turn(&c, h[i], was, (uint64_t)(1000 + i * TURN_MS), chord_keys(&c));

		vis[i] = (h[i] & ~o.hide) | o.give;
		hold[i] = chord_holding(&c, CHORD_MIC);
		was = h[i];
	}
	ck(!hold[4] && hold[5], "held from Y's turn under SELECT");
	ck(hold[9] && hold[10] && hold[19], "and while Y is held, SELECT let go at 10 or not");
	ck(!hold[20] && !hold[25], "not from the turn Y is let go");
	ck(hold[31] && !hold[32], "a quick SELECT+Y: held its one turn");
	{
		bool y_seen = false;

		for (i = 0; i < 40; i++) y_seen |= (vis[i] & Y) != 0;
		ck(!y_seen, "and the game never sees that Y");
	}

	/* No core listens: Y is no hotkey, SELECT+Y the game's, nothing held */
	memset(h, 0, sizeof h);
	fill(h, 2, 12, SEL);
	fill(h, 5, 3, Y);
	chord_reset(&c);
	was = 0;
	for (i = 0; i < 20; i++) {
		chord_out o = chord_turn(&c, h[i], was, (uint64_t)(1000 + i * TURN_MS),
		                         chord_keys(&c) & ~chord_key_of(&c, CHORD_MIC));

		vis[i] = (h[i] & ~o.hide) | o.give;
		hold[i] = chord_holding(&c, CHORD_MIC);
		ck(!(o.acts & (1u << CHORD_MIC)), "no core listens: no act for SELECT+Y");
		was = h[i];
	}
	ck(!hold[5] && !hold[6], "no core listens: nothing held");
	ck((vis[5] & (SEL | Y)) == (SEL | Y), "and SELECT+Y reaches the game, both, on Y's turn");

	/* The Microphone on X, Y the game's again */
	ck(chord_keys_parse("mic:x", key), "mic:x");
	chord_reset(&c);
	chord_set_keys(&c, key);
	ck(chord_keys(&c) == X && chord_key_of(&c, CHORD_MIC) == X, "the Microphone's key is X alone");
}

/* A slow game's turns (chord_view, as main.c's sel_poll feeds the rule): a
 * tenth of a second each, a Saturn game's 10 fps, and `pr` what went down at
 * each poll, a tap let go again before it too. `seen` is what the core is
 * answered: the pad as it is, less what is hidden, with what is given. */
#define SLOW_MS 100
static void run_slow(const uint32_t *held, const uint32_t *pr, int n, uint32_t live)
{
	chord c;
	uint32_t was = 0, pad_was = 0;
	int t;

	chord_reset(&c);
	for (t = 0; t < n; t++) {
		const uint32_t view = chord_view(&c, held[t], pad_was, pr[t], live);
		chord_out o = chord_turn(&c, view, was, (uint64_t)(1000 + t * SLOW_MS), live);

		seen[t] = (held[t] & ~o.hide) | o.give;
		acts[t] = o.acts;
		was = view;
		pad_was = held[t];
	}
}

static void taps(void)
{
	uint32_t h[MAXT], pr[MAXT];
	const unsigned SAVE = 1u << CHORD_SAVE;

	/* SELECT held, R1 down and up between two polls: the hotkey once, on
	 * that turn, and the game never sees SELECT or R1 */
	memset(h, 0, sizeof h); memset(pr, 0, sizeof pr);
	fill(h, 2, 6, SEL);
	pr[2] = SEL;
	pr[4] = R1;
	run_slow(h, pr, 12, ALL);
	ck(acts[4] == SAVE && acts_in(0, 12) == SAVE, "slow: SELECT held, R1 tapped between two polls: save once");
	ck(count(0, 12, SEL) == 0 && count(0, 12, R1) == 0, "  and the game sees neither SELECT nor R1");

	/* The same tap with SELECT let go in that same moment: the hotkey still,
	 * and no SELECT given to the game for it */
	memset(h, 0, sizeof h); memset(pr, 0, sizeof pr);
	fill(h, 2, 2, SEL);
	pr[2] = SEL;
	pr[4] = R1;
	run_slow(h, pr, 12, ALL);
	ck(acts_in(0, 12) == SAVE && acts[4] == SAVE, "slow: R1 tapped as SELECT is let go: save once");
	ck(count(0, 12, SEL) == 0, "  and the game is given no SELECT");

	/* SELECT held past CHORD_HOLD_MS, the game's then: a tapped R1 is a
	 * hotkey still, as a held one is */
	memset(h, 0, sizeof h); memset(pr, 0, sizeof pr);
	fill(h, 2, 12, SEL);
	pr[2] = SEL;
	pr[10] = R1;
	run_slow(h, pr, 16, ALL);
	ck(acts_in(0, 16) == SAVE && acts[10] == SAVE, "slow: SELECT held 0.8 s, R1 tapped: save once");
	ck(count(10, 12, R1) == 0, "  and the game never sees that R1");

	/* R1 tapped with no SELECT: the game's, and nothing more than libretro's
	 * poll gave it before (nothing: it was up at the poll) */
	memset(h, 0, sizeof h); memset(pr, 0, sizeof pr);
	pr[3] = R1;
	run_slow(h, pr, 8, ALL);
	ck(acts_in(0, 8) == 0 && count(0, 8, R1) == 0, "slow: R1 tapped alone: no hotkey, nothing given");

	/* SELECT down in the same turn R1 was tapped: R1 may have been let go
	 * before SELECT came, so no hotkey (a game's R1, then SELECT) */
	memset(h, 0, sizeof h); memset(pr, 0, sizeof pr);
	fill(h, 3, 6, SEL);
	pr[3] = SEL | R1;
	run_slow(h, pr, 12, ALL);
	ck(acts_in(0, 12) == 0, "slow: R1 tapped in SELECT's own turn: no hotkey");

	/* SELECT tapped alone between two polls: never added, so the game's as
	 * libretro polls it */
	memset(h, 0, sizeof h); memset(pr, 0, sizeof pr);
	pr[3] = SEL;
	run_slow(h, pr, 8, ALL);
	ck(acts_in(0, 8) == 0 && count(0, 8, SEL) == 0, "slow: SELECT tapped alone: not made up");

	/* A key that is no hotkey now (no states: save's R1 the game's) */
	memset(h, 0, sizeof h); memset(pr, 0, sizeof pr);
	fill(h, 2, 6, SEL);
	pr[2] = SEL;
	pr[4] = R1;
	run_slow(h, pr, 12, ALL & ~R1);
	ck(acts_in(0, 12) == 0, "slow: R1 tapped under SELECT, R1 no live hotkey: nothing");

	/* A hold under SELECT, many polls long, is one hotkey, as before */
	memset(h, 0, sizeof h); memset(pr, 0, sizeof pr);
	fill(h, 2, 10, SEL);
	fill(h, 4, 5, R1);
	pr[2] = SEL;
	pr[4] = R1;
	run_slow(h, pr, 16, ALL);
	ck(acts_in(0, 16) == SAVE && acts[4] == SAVE, "slow: SELECT+R1 held 0.5 s: save once");
	ck(count(0, 16, R1) == 0 && count(0, 16, SEL) == 0, "  and the game sees neither");

	/* Two taps of R2 under one SELECT, a poll between them up: two steps */
	memset(h, 0, sizeof h); memset(pr, 0, sizeof pr);
	fill(h, 2, 10, SEL);
	pr[2] = SEL;
	pr[4] = R2;
	pr[6] = R2;
	run_slow(h, pr, 16, ALL);
	ck(acts[4] == 1u << CHORD_FASTER && acts[6] == 1u << CHORD_FASTER &&
	   acts_in(0, 16) == 1u << CHORD_FASTER && acts_in(5, 6) == 0,
	   "slow: R2 tapped twice under SELECT: faster twice");
}

/* MENU's chords (mchord): MENU held and the screenshot's or the lock's
 * button, in a game as on the launcher's screens (ZyperOS's 1.1.1-test.3
 * notes: they should work in games too) */
static void menu_chords(void)
{
	mchord m;
	int key[MCHORD_ACTS];
	unsigned a = 0;
	uint32_t hide;

	ck(mchord_keys_parse("shot:l1,lock:l2", key) && key[MCHORD_SHOT] == DIATOM_BTN_L1 &&
	   key[MCHORD_LOCK] == DIATOM_BTN_L2, "menukeys: shot:l1,lock:l2");
	ck(!mchord_keys_parse("shot:start", key) && !mchord_keys_parse("shot:l1,lock:l1", key) &&
	   !mchord_keys_parse("shot:select", key) && !mchord_keys_parse("x:l1", key),
	   "menukeys: never START (Home with MENU), SELECT, one button for two, an unknown act");
	ck(mchord_keys_parse("", key) && key[MCHORD_SHOT] < 0 && key[MCHORD_LOCK] < 0, "menukeys: \"\" none");

	/* none until the launcher says: MENU+L1 is the game's L1 */
	mchord_reset(&m, 0);
	mchord_poll(&m, MENU, 0, 0, &a);
	hide = mchord_poll(&m, MENU | L1, L1, 0, &a);
	ck(!a && !hide, "no keys: MENU+L1 is the game's");

	mchord_keys_parse("shot:l1,lock:l2", key);
	mchord_set_keys(&m, key);
	mchord_restart(&m, 0);
	a = 0;
	mchord_poll(&m, MENU, MENU, 0, &a);
	hide = mchord_poll(&m, MENU | L1, L1, 0, &a);
	ck(a == 1u << MCHORD_SHOT && hide == L1, "MENU held, then L1: the screenshot, L1 hidden");
	a = 0;
	hide = mchord_poll(&m, MENU | L1, 0, 0, &a);
	ck(!a && hide == L1, "held on: once, and still hidden");
	hide = mchord_poll(&m, L1, 0, 0, &a);
	ck(!a && hide == L1, "MENU let go first: L1 stays hidden until it is let go");
	hide = mchord_poll(&m, 0, 0, 0, &a);
	ck(!a && !hide, "let go: nothing hidden");
	hide = mchord_poll(&m, L1, L1, 0, &a);
	ck(!a && !hide, "L1 alone: the game's");
	mchord_poll(&m, 0, 0, 0, &a);
	hide = mchord_poll(&m, MENU | L2, MENU | L2, 0, &a);
	ck(a == 1u << MCHORD_LOCK && hide == L2, "MENU and L2 down in one poll: the lock");
	a = 0;
	mchord_poll(&m, MENU, 0, 0, &a);
	hide = mchord_poll(&m, MENU, L1, 0, &a);
	ck(a == 1u << MCHORD_SHOT && !hide, "L1 tapped between two polls under MENU: the screenshot once");
	a = 0;
	hide = mchord_poll(&m, MENU | R1 | A, R1 | A, 0, &a);
	ck(!a && !hide, "any other button under MENU is the game's");
	mchord_poll(&m, 0, 0, 0, &a);
	mchord_poll(&m, L1, L1, 0, &a);
	hide = mchord_poll(&m, MENU | L1, MENU, 0, &a);
	ck(!a && !hide, "L1 held before MENU is the game's, not a chord");
	mchord_restart(&m, MENU | L1);
	hide = mchord_poll(&m, MENU | L1, 0, 0, &a);
	ck(!a && !hide, "held across a resume: no press");
}

/* The screenshot's chord where a hold of it is a recording (mchord_hold):
 * the press says so at once, for its frame, and what it was once it is known */
static void menu_hold(void)
{
	const unsigned shot = 1u << MCHORD_SHOT;
	const unsigned hold = DS_MS_HOLD_RECORD;
	mchord m;
	int key[MCHORD_ACTS];
	unsigned a;
	uint32_t hide;
	uint64_t t;
	int n;

	mchord_keys_parse("shot:l1,lock:l2", key);
	mchord_reset(&m, 0);
	mchord_set_keys(&m, key);
	mchord_hold(&m, hold);

#define POLL(pad, went, at) (a = 0, hide = mchord_poll(&m, (pad), (went), (at), &a))
	POLL(MENU, MENU, 1000);
	POLL(MENU | L1, L1, 1016);
	ck(a == shot && hide == L1, "record: the press says the screenshot, for its frame");
	POLL(MENU | L1, 0, 1016 + hold - 1);
	ck(!a, "record: a millisecond short of the hold, nothing yet");
	POLL(MENU, 0, 1016 + hold - 1);
	ck(a == MCHORD_LET && !hide, "record: let go before it, a press");
	POLL(MENU, 0, 9000);
	ck(!a, "record: and once");

	POLL(MENU | L1, L1, 10000);
	POLL(MENU | L1, 0, 10000 + hold);
	ck(a == MCHORD_HELD && hide == L1, "record: held that long, a hold");
	POLL(MENU | L1, 0, 20000);
	ck(!a && hide == L1, "record: held on, once, and L1 never the game's");
	POLL(0, 0, 20016);
	ck(!a && !hide, "record: let go after a hold says nothing");

	/* Again, for the recording's end: the same chord, from its press */
	POLL(MENU | L1, MENU | L1, 21000);
	POLL(MENU | L1, 0, 21000 + hold - 16);
	ck(!a, "record: the next hold is counted from its own press");
	POLL(MENU | L1, 0, 21000 + hold);
	ck(a == MCHORD_HELD, "record: and is one");
	POLL(0, 0, 22000);

	POLL(MENU, MENU, 23000);
	POLL(MENU | L1, L1, 23016);
	POLL(L1, 0, 23100);
	ck(a == MCHORD_LET && hide == L1, "record: MENU let go first is a press too, L1 still hidden");
	POLL(L1, 0, 23016 + hold);
	ck(!a, "record: L1 alone after it is no hold");
	POLL(0, 0, 24000);

	POLL(MENU, MENU, 25000);
	POLL(MENU, L1, 25100);
	ck(a == (shot | MCHORD_LET) && !hide, "record: a tap between two polls, a press in one");

	/* A game at ten turns a second */
	POLL(MENU | L1, L1, 30000);
	for (t = 30100, n = 0; t < 32000 && !n; t += 100) {
		POLL(MENU | L1, 0, t);
		n = a == MCHORD_HELD ? (int)(t - 30000) : 0;
	}
	ck(n >= (int)hold && n < (int)hold + 100, "record: a slow game, the hold at the first turn past it");
	POLL(0, 0, 33000);

	POLL(MENU | L2, MENU | L2, 34000);
	ck(a == 1u << MCHORD_LOCK, "record: the lock is its press's, at once");
	POLL(MENU | L2, 0, 34000 + 2 * hold);
	ck(!a, "record: and has no hold");
	POLL(0, 0, 36000);

	POLL(MENU | L1, MENU | L1, 37000);
	mchord_restart(&m, MENU | L1);
	POLL(MENU | L1, 0, 38000);
	ck(!a, "record: a menu over the press forgets it");
	POLL(0, 0, 38016);

	mchord_hold(&m, 0);
	POLL(MENU | L1, MENU | L1, 39000);
	ck(a == shot, "no recording: the press");
	POLL(MENU | L1, 0, 40000);
	ck(!a, "no recording: held, nothing more");
	POLL(0, 0, 40016);
	ck(!a, "no recording: let go, nothing more");
#undef POLL
}

/* SELECT held as the player's MENU Button (RUN menu=select, chord_menu_hold):
 * MENU, held, from the hold; its press as it is let go; a short press still
 * the game's; a hotkey or a game button under it first, SELECT's as ever; a
 * game button already held, SELECT the game's at once; and with no hold,
 * the rule as it always was. menu_wait, which the settings pill fills over
 * (main.c's sel_pill): from SELECT's press while it waits alone for the
 * hold, not once it is MENU, let go, a chord or the game's. */
static void select_menu(void)
{
	const int wait = (DIATOM_MENU_HOLD_MS + TURN_MS - 1) / TURN_MS;
	chord c;
	chord_out o = { 0 };
	uint32_t was = 0;
	int t;

	/* Held alone: MENU, held, nothing opened yet, nothing owed */
	chord_reset(&c);
	chord_menu_hold(&c, DIATOM_MENU_HOLD_MS);
	for (t = 0; t <= wait; t++) {
		o = chord_turn(&c, SEL, was, 1000 + (uint64_t)t * TURN_MS, ALL);
		was = SEL;
		if (t == 0) ck(o.menu_wait && c.down_ms == 1000, "hold: SELECT down waits for the hold, from its press");
		if (t == wait - 1) ck(!o.menu_held && !o.menu && o.menu_wait,
		                      "hold: before the second, no MENU yet, still waiting");
		if (t == (CHORD_HOLD_MS + TURN_MS - 1) / TURN_MS + 1)
			ck(o.hide & SEL, "hold: SELECT still hidden past CHORD_HOLD_MS (not the game's)");
	}
	ck(o.menu_held && !o.menu && !o.menu_wait, "hold: SELECT held a second is MENU, held, nothing opened yet");
	ck((o.hide & SEL) && !(o.give & SEL), "hold: and hidden from the game, nothing owed");
	o = chord_turn(&c, 0, SEL, 1000 + (uint64_t)(wait + 1) * TURN_MS, ALL);
	ck(o.menu && !o.menu_held, "hold: let go, MENU opens");
	ck(!(o.give & SEL), "hold: and the game never had that SELECT");
	o = chord_turn(&c, 0, 0, 1000 + (uint64_t)(wait + 2) * TURN_MS, ALL);
	ck(!o.menu && !o.menu_held, "hold: once");

	/* A short press: the game's, as it is let go */
	chord_reset(&c);
	chord_menu_hold(&c, DIATOM_MENU_HOLD_MS);
	(void)chord_turn(&c, SEL, 0, 1000, ALL);
	(void)chord_turn(&c, SEL, SEL, 1000 + TURN_MS, ALL);
	o = chord_turn(&c, 0, SEL, 1000 + 2 * TURN_MS, ALL);
	ck(!o.menu && (o.give & SEL), "hold: a short SELECT is the game's, given as it is let go");
	ck(!o.menu_wait, "hold: and waits no more");

	/* R1 under SELECT inside the second: the save, as ever, and no MENU */
	chord_reset(&c);
	chord_menu_hold(&c, DIATOM_MENU_HOLD_MS);
	(void)chord_turn(&c, SEL, 0, 1000, ALL);
	o = chord_turn(&c, SEL | R1, SEL, 1000 + TURN_MS, ALL);
	ck(o.acts == 1u << CHORD_SAVE, "hold: SELECT+R1 inside the second still saves");
	ck(!o.menu_wait, "hold: and waits for no MENU from then");
	for (t = 2; t <= wait + 2; t++)
		o = chord_turn(&c, SEL, SEL, 1000 + (uint64_t)t * TURN_MS, ALL);
	ck(!o.menu_held, "hold: and that SELECT is no MENU, however long");
	o = chord_turn(&c, 0, SEL, 1000 + (uint64_t)(wait + 3) * TURN_MS, ALL);
	ck(!o.menu, "hold: and opens nothing as it is let go");

	/* A under SELECT first: the game's SELECT and A, no MENU */
	chord_reset(&c);
	chord_menu_hold(&c, DIATOM_MENU_HOLD_MS);
	(void)chord_turn(&c, SEL, 0, 1000, ALL);
	o = chord_turn(&c, SEL | A, SEL, 1000 + TURN_MS, ALL);
	for (t = 2; t <= wait + 2; t++)
		o = chord_turn(&c, SEL | A, SEL | A, 1000 + (uint64_t)t * TURN_MS, ALL);
	ck(!o.menu_held && !(o.hide & SEL) && !o.menu_wait, "hold: SELECT+A is the game's, never MENU");

	/* A+B+START held, then SELECT: the soft reset at once */
	chord_reset(&c);
	chord_menu_hold(&c, DIATOM_MENU_HOLD_MS);
	(void)chord_turn(&c, A | B | START, 0, 1000, ALL);
	o = chord_turn(&c, A | B | START | SEL, A | B | START, 1000 + TURN_MS, ALL);
	ck(!(o.hide & SEL) && !o.menu_wait, "hold: A+B+START then SELECT, the game has SELECT at once");

	/* The d-pad held: SELECT still reaches the hold */
	chord_reset(&c);
	chord_menu_hold(&c, DIATOM_MENU_HOLD_MS);
	was = DIATOM_BIT(DIATOM_BTN_LEFT);
	(void)chord_turn(&c, was, 0, 1000, ALL);
	for (t = 1; t <= wait + 1; t++) {
		o = chord_turn(&c, was | SEL, t == 1 ? was : was | SEL, 1000 + (uint64_t)t * TURN_MS, ALL);
	}
	ck(o.menu_held, "hold: with the d-pad held, SELECT held a second is still MENU");

	/* A turn as long as the hold: let go past it, MENU all the same */
	chord_reset(&c);
	chord_menu_hold(&c, DIATOM_MENU_HOLD_MS);
	(void)chord_turn(&c, SEL, 0, 1000, ALL);
	o = chord_turn(&c, 0, SEL, 1000 + DIATOM_MENU_HOLD_MS + 50, ALL);
	ck(o.menu && !(o.give & SEL), "hold: let go past the hold with no turn between, MENU");

	/* No hold (0, every port before): the game's after CHORD_HOLD_MS */
	chord_reset(&c);
	chord_menu_hold(&c, 0);
	was = 0;
	for (t = 0; t <= wait; t++) {
		o = chord_turn(&c, SEL, was, 1000 + (uint64_t)t * TURN_MS, ALL);
		was = SEL;
	}
	ck(!o.menu_held && !(o.hide & SEL), "no hold: SELECT held is the game's, as ever");
	(void)chord_turn(&c, 0, SEL, 1000 + (uint64_t)(wait + 1) * TURN_MS, ALL);
	o = chord_turn(&c, SEL, 0, 1000 + (uint64_t)(wait + 2) * TURN_MS, ALL);
	ck(!o.menu_wait, "no hold: SELECT waits for no MENU");
}

int main(void)
{
	select_menu();
	menu_chords();
	menu_hold();
	tap();
	chords();
	game_select();
	together();
	live_keys();
	presses();
	keys_from_launcher();
	microphone();
	taps();
	printf("chord: %d passed, %d failed\n", g_pass, g_fail);
	return g_fail ? 1 : 0;
}
