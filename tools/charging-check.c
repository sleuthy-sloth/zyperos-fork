/* SPDX-License-Identifier: GPL-3.0-only */
/* make check-charging
 *
 * The charging screen (src/charging.h): the charger's kind and its wait for
 * the PHY to name it, the two lines, the time to full in the CC and CV phases
 * and while it settles, and the screen's rules - lit, dark, a press, POWER
 * held, unplugged - across the clock's wrap. No device, no SDL. */
#include "../src/charging.h"

#include <stdio.h>
#include <string.h>

#include "../src/design.h"

static int failures;

#define CHECK(cond, what) do { \
	if (!(cond)) { printf("  FAIL: %s (line %d)\n", what, __LINE__); failures++; } \
} while (0)

static ch_reading rd(int pct, int ma, int mv, int now_mah, int full_mah)
{
	ch_reading r = { pct, ma, mv, now_mah, full_mah, CH_WALL, true, false, false, 0, true };
	return r;
}

/* The estimate after `ms` of steady readings from `t0` */
static int eta_after(const ch_reading *r, unsigned t0, unsigned ms)
{
	ch_eta e = { 0 };

	for (unsigned t = 0; t <= ms; t += 1000) ch_eta_note(&e, t0 + t, r);
	return ch_eta_minutes(&e, t0 + ms, r);
}

static void words_are(const ch_reading *r, int eta, bool settling, const char *speed,
                      const char *when, int line)
{
	char s[96], w[96];

	ch_words(r, eta, settling, s, sizeof s, w, sizeof w);
	if (strcmp(s, speed) || strcmp(w, when)) {
		printf("  FAIL: words \"%s\" / \"%s\", wanted \"%s\" / \"%s\" (line %d)\n",
		       s, w, speed, when, line);
		failures++;
	}
}

/* The kind waits from the cable's coming, or the first reading, for the PHY
 * to name it */
static void kind_wait(unsigned b)
{
	ch_kind_wait w = { 0 };
	ch_reading r = rd(50, 900, 3900, 1500, 3000), q;

	r.kind = CH_UNKNOWN;
	q = r;
	ch_kind_settle(&w, b, &q);
	CHECK(q.kind == CH_PENDING, "not named at first: not said");
	q = r;
	ch_kind_settle(&w, b + CH_KIND_WAIT_MS - 1, &q);
	CHECK(q.kind == CH_PENDING, "nor for the wait");
	q = r;
	q.kind = CH_COMPUTER;
	ch_kind_settle(&w, b + 2000, &q);
	CHECK(q.kind == CH_COMPUTER, "named: said at once");
	q = r;
	ch_kind_settle(&w, b + CH_KIND_WAIT_MS, &q);
	CHECK(q.kind == CH_UNKNOWN, "never named: \"charger\" after the wait");

	/* Out and in again: a new wait from the cable's coming */
	q = r;
	q.online = false;
	ch_kind_settle(&w, b + 20000, &q);
	CHECK(q.kind == CH_UNKNOWN, "out: as it is");
	q = r;
	ch_kind_settle(&w, b + 21000, &q);
	CHECK(q.kind == CH_PENDING, "in again: it waits");
	q = r;
	ch_kind_settle(&w, b + 21000 + CH_KIND_WAIT_MS - 1, &q);
	CHECK(q.kind == CH_PENDING, "for its own wait");
	q = r;
	q.kind = CH_WALL;
	ch_kind_settle(&w, b + 22000, &q);
	CHECK(q.kind == CH_WALL, "then named");
}

/* Y: to 100% this time (2026-11-11). Offered with a limit saved and the
 * battery short of full, charging up to the limit or held at it; a press
 * that only lights a dark screen does nothing more; over with the cable out
 * or full */
static void full_once(void)
{
	ch_reading r;

	ch_fake_parse("62 1480 4120 wall 1", &r);            /* charging, under the limit */
	CHECK(ch_full_offered(&r, 85, false), "under the limit: Y offered");
	CHECK(ch_full_step(&r, 85, false, true, true) == CH_FULL_START, "Y: to 100% this time");
	CHECK(ch_full_step(&r, 85, false, true, false) == CH_FULL_NONE, "Y lighting a dark screen: only that");
	CHECK(ch_full_step(&r, 85, false, false, true) == CH_FULL_NONE, "no Y: nothing");
	CHECK(!ch_full_offered(&r, 0, false) && ch_full_step(&r, 0, false, true, true) == CH_FULL_NONE,
	      "no limit saved: no Y");
	CHECK(!ch_full_offered(&r, 85, true), "asked for already: no Y");
	CHECK(ch_full_step(&r, 85, true, true, true) == CH_FULL_NONE, "asked for, charging: it goes on");
	ch_fake_parse("85 -5 4100 wall 1 1", &r);              /* held at the limit */
	CHECK(ch_full_step(&r, 85, false, true, true) == CH_FULL_START, "held at the limit: Y too");
	ch_fake_parse("100 -5 4290 wall 1 1", &r);             /* full */
	CHECK(!ch_full_offered(&r, 85, false), "full: no Y");
	CHECK(ch_full_step(&r, 85, true, false, false) == CH_FULL_END, "asked for, now full: over, the limit back");
	ch_fake_parse("70 0 3900 wall 0", &r);                 /* the cable out */
	CHECK(!ch_full_offered(&r, 85, false), "the cable out: no Y");
	CHECK(ch_full_step(&r, 85, true, false, true) == CH_FULL_END, "asked for, the cable out: over");
	ch_fake_parse("99 300 4280 wall 1", &r);
	CHECK(ch_full_step(&r, 85, true, false, true) == CH_FULL_NONE, "asked for at 99%: still on");
}

/* A charge that is over, on a charger of the board's own (Board #244) */
static void over_reading(void)
{
	/* An R36S Plus's own readings on its DC charger, turned on, at the end
	 * of a charge (its kernel log, 2026-12-22): design 4100 mV */
	ch_reading r = rd(100, 33, 4122, 3200, 3200);

	CHECK(ch_dc_over(&r, 4100), "33 mA going in at 100%: over");
	r.ma = -12;
	CHECK(ch_dc_over(&r, 4100), "a few mA under zero, as a full battery reads: over");
	r.mv = 4060;
	CHECK(ch_dc_over(&r, 4100), "the voltage settled a little under the design's: over");
	r = rd(100, 147, 4114, 3200, 3200);
	CHECK(!ch_dc_over(&r, 4100), "147 mA still going in: not yet, whatever the level says");
	r = rd(100, -185, 4087, 3200, 3200);
	CHECK(!ch_dc_over(&r, 4100), "the handheld runs from the battery: not over");
	r = rd(95, 33, 4122, 3040, 3200);
	CHECK(!ch_dc_over(&r, 4100), "95%: not over");
	r = rd(100, 33, 3990, 3200, 3200);
	CHECK(!ch_dc_over(&r, 4100), "100% at a voltage no full battery has: not over");
	r = rd(100, 33, 4122, 3200, 3200);
	CHECK(!ch_dc_over(&r, 0) && !ch_dc_over(&r, -1), "no design voltage read: never");
	r.ma_known = false;
	CHECK(!ch_dc_over(&r, 4100), "no current read: never");
	r = rd(100, 33, 4122, 3200, 3200);
	r.online = false;
	CHECK(!ch_dc_over(&r, 4100), "the cable out: never");
}

static void over_rule(unsigned b)
{
	ch_over o = { 0 };

	CHECK(!ch_over_due(&o, b, CS_DARK), "nothing read: not due");
	ch_over_note(&o, b, true);
	CHECK(!ch_over_due(&o, b + CH_OVER_MS - 1, CS_DARK), "not before its minutes");
	ch_over_note(&o, b + CH_OVER_MS / 2, true);
	CHECK(ch_over_due(&o, b + CH_OVER_MS, CS_DARK), "held for its minutes, dark: due");
	CHECK(!ch_over_due(&o, b + CH_OVER_MS, CS_LIT), "somebody looks at it: not while lit");
	CHECK(!ch_over_due(&o, b + CH_OVER_MS, CS_UNPLUGGED), "nor over the unplugged words");
	ch_over_note(&o, b + CH_OVER_MS, false);
	CHECK(!ch_over_due(&o, b + CH_OVER_MS, CS_DARK), "charging again: not due");
	ch_over_note(&o, b + CH_OVER_MS + 1000, true);
	CHECK(!ch_over_due(&o, b + 2 * CH_OVER_MS, CS_DARK), "and its minutes start over");
	CHECK(ch_over_due(&o, b + 2 * CH_OVER_MS + 1000, CS_DARK), "then due");
}

static void rules(unsigned b)
{
	ch_screen s;

	ch_screen_start(&s, b);
	CHECK(ch_screen_tick(&s, b + 100, false, false, true) == CS_LIT, "lit at first");
	CHECK(ch_screen_tick(&s, b + DS_MS_HOLD_CHARGE_LIT - 1, false, false, true) == CS_LIT, "lit for its time");
	CHECK(ch_screen_tick(&s, b + DS_MS_HOLD_CHARGE_LIT, false, false, true) == CS_DARK, "then dark");
	CHECK(ch_screen_tick(&s, b + 20000, true, false, true) == CS_LIT, "a press lights it");
	CHECK(ch_screen_tick(&s, b + 20000 + DS_MS_HOLD_CHARGE_LIT, false, false, true) == CS_DARK, "and it goes dark again");

	/* POWER: a press lights, a hold starts. One second, Power Button on
	 * Hold's (hold-power, since 1.0.6), not the lock's two */
	CHECK(DS_MS_HOLD_POWER == 1000, "the hold to start is one second");
	CHECK(ch_screen_tick(&s, b + 40000, true, true, true) == CS_LIT, "POWER down lights it");
	CHECK(ch_screen_hold(&s, b + 40000 + DS_MS_HOLD_POWER / 2) > 0.49f &&
	      ch_screen_hold(&s, b + 40000 + DS_MS_HOLD_POWER / 2) < 0.51f, "the bar is half full at half a second");
	CHECK(ch_screen_tick(&s, b + 40000 + DS_MS_HOLD_POWER - 1, false, true, true) == CS_LIT, "not yet");
	CHECK(ch_screen_hold(&s, b + 40000 + DS_MS_HOLD_POWER) == 1.0f, "the bar full at the second");
	CHECK(ch_screen_tick(&s, b + 40000 + DS_MS_HOLD_POWER, false, true, true) == CS_START, "held long enough: start");
	CHECK(ch_screen_tick(&s, b + 90000, false, false, false) == CS_START, "start stays");

	ch_screen_start(&s, b);
	ch_screen_tick(&s, b + 100, true, true, true);
	CHECK(ch_screen_tick(&s, b + 100 + DS_MS_HOLD_POWER - 50, false, true, true) == CS_LIT,
	      "held a little short of the second");
	ch_screen_tick(&s, b + 100 + DS_MS_HOLD_POWER - 40, false, false, true);
	CHECK(ch_screen_hold(&s, b + 100 + DS_MS_HOLD_POWER - 40) == 0.0f, "let go: the bar empties");
	CHECK(ch_screen_tick(&s, b + 1600, true, true, true) == CS_LIT, "down again");
	CHECK(ch_screen_tick(&s, b + 1600 + DS_MS_HOLD_POWER - 1, false, true, true) == CS_LIT,
	      "a new hold counts from its own start");
	CHECK(ch_screen_tick(&s, b + 1600 + DS_MS_HOLD_POWER, false, true, true) == CS_START,
	      "and starts at its own second");

	/* Unplugged */
	ch_screen_start(&s, b);
	CHECK(ch_screen_tick(&s, b + 500, false, false, false) == CS_UNPLUGGED, "unplugged says so");
	CHECK(ch_screen_tick(&s, b + 500 + DS_MS_HOLD_SHORT - 1, true, false, false) == CS_UNPLUGGED,
	      "a button does not keep it");
	CHECK(ch_screen_tick(&s, b + 500 + DS_MS_HOLD_SHORT, false, false, false) == CS_OFF, "then off");
	CHECK(ch_screen_tick(&s, b + 9000, false, false, true) == CS_OFF, "off stays");
	ch_screen_start(&s, b);
	ch_screen_tick(&s, b + 15000, false, false, true);
	ch_screen_tick(&s, b + 15100, false, false, false);
	CHECK(ch_screen_tick(&s, b + 15200, false, false, true) == CS_LIT, "plugged in again: lit");
	ch_screen_start(&s, b);
	ch_screen_tick(&s, b + 500, false, false, false);
	CHECK(ch_screen_tick(&s, b + 900, true, true, false) == CS_START, "unplugged, POWER: on at once");
	CHECK(ch_screen_tick(&s, b + 9000, false, false, false) == CS_START, "and it stays");
}

int main(void)
{
	ch_reading r;

	printf("charging: the charger's kind\n");
	CHECK(ch_kind_parse("Unknown SDP [DCP] CDP ACA") == CH_WALL, "DCP is a wall charger");
	CHECK(ch_kind_parse("Unknown [SDP] DCP CDP") == CH_COMPUTER, "SDP is a computer");
	CHECK(ch_kind_parse("Unknown SDP DCP [CDP]") == CH_COMPUTER, "CDP is a computer");
	CHECK(ch_kind_parse("[Unknown] SDP DCP") == CH_UNKNOWN, "unknown");
	CHECK(ch_kind_parse("SDP DCP") == CH_UNKNOWN, "no brackets");
	CHECK(ch_kind_parse(NULL) == CH_UNKNOWN, "nothing read");

	printf("charging: the test file's line\n");
	CHECK(ch_fake_parse("62 1480 4120 wall 1", &r) && r.pct == 62 && r.ma == 1480 && r.mv == 4120 &&
	      r.kind == CH_WALL && r.online && !r.full && r.full_mah == 3000 && r.now_mah == 1860,
	      "a whole line");
	CHECK(ch_fake_parse("40 900 3800\n", &r) && r.kind == CH_WALL && r.online, "kind and cable left out");
	CHECK(ch_fake_parse("40 900 3800 computer 0", &r) && r.kind == CH_COMPUTER && !r.online, "a computer, out");
	CHECK(ch_fake_parse("40 900 3800 unknown", &r) && r.kind == CH_UNKNOWN && r.online, "a kind not named");
	CHECK(ch_fake_parse("85 0 4100 wall 1 1", &r) && r.held && r.online, "held at the limit");
	CHECK(ch_fake_parse("85 0 4100 wall 0 1", &r) && !r.held, "not held with the cable out");
	CHECK(ch_fake_parse("85 0 4100 wall 1", &r) && !r.held, "held left out: not held");
	CHECK(ch_fake_parse("100 20 4340 wall", &r) && r.full, "100% is full");
	CHECK(!ch_fake_parse("62 1480", &r) && !ch_fake_parse("", &r) && !ch_fake_parse(NULL, &r) &&
	      !ch_fake_parse("120 1 1", &r), "not a line");

	printf("charging: the lines\n");
	r = rd(62, 1480, 4120, 1860, 3000);
	words_are(&r, 70, false, "Charging · 6.1 W · wall charger", "Full in about 1 h 10 min", __LINE__);
	words_are(&r, 25, false, "Charging · 6.1 W · wall charger", "Full in about 25 min", __LINE__);
	words_are(&r, 120, false, "Charging · 6.1 W · wall charger", "Full in about 2 h", __LINE__);
	words_are(&r, 5, false, "Charging · 6.1 W · wall charger", "Almost full", __LINE__);
	words_are(&r, -1, true, "Charging · 6.1 W · wall charger", "Working out the time to full", __LINE__);
	words_are(&r, -1, false, "Charging · 6.1 W · wall charger", "", __LINE__);
	r.kind = CH_COMPUTER;
	r.ma = 20;
	words_are(&r, -1, false, "Plugged in · computer", "", __LINE__);
	r.kind = CH_UNKNOWN;
	words_are(&r, -1, false, "Plugged in · charger", "", __LINE__);
	r = rd(62, 1480, 4120, 1860, 3000);
	r.kind = CH_PENDING;
	words_are(&r, 70, false, "", "Full in about 1 h 10 min", __LINE__);
	printf("charging: the lines with a charge limit\n");
	r = rd(62, 1480, 4120, 1860, 3000);
	r.limit = 85;
	words_are(&r, 40, false, "Charging · 6.1 W · wall charger", "85% in about 40 min", __LINE__);
	words_are(&r, 70, false, "Charging · 6.1 W · wall charger", "85% in about 1 h 10 min", __LINE__);
	words_are(&r, 60, false, "Charging · 6.1 W · wall charger", "85% in about 1 h", __LINE__);
	words_are(&r, 5, false, "Charging · 6.1 W · wall charger", "Almost at 85%", __LINE__);
	words_are(&r, -1, true, "Charging · 6.1 W · wall charger", "Working out the time to 85%", __LINE__);
	words_are(&r, -1, false, "Charging · 6.1 W · wall charger", "", __LINE__);
	r = rd(85, -5, 4100, 2550, 3000);
	r.limit = 85;
	r.held = true;
	words_are(&r, 0, false, "Kept at 85% · wall charger", "Charge Limit in MENU", __LINE__);
	r.kind = CH_COMPUTER;
	words_are(&r, 0, false, "Kept at 85% · computer", "Charge Limit in MENU", __LINE__);
	r.kind = CH_PENDING;
	words_are(&r, 0, false, "", "Charge Limit in MENU", __LINE__);
	r = rd(83, -5, 4080, 2490, 3000);
	r.limit = 85;
	r.held = true;
	words_are(&r, 0, false, "Kept at 85% · wall charger", "Charge Limit in MENU", __LINE__);
	r.limit = 0;
	words_are(&r, -1, false, "Plugged in · wall charger", "", __LINE__);
	r = rd(62, 1480, 4120, 1860, 3000);
	r.limit = 100;
	words_are(&r, 70, false, "Charging · 6.1 W · wall charger", "Full in about 1 h 10 min", __LINE__);

	r = rd(100, 30, 4340, 3000, 3000);
	r.full = true;
	words_are(&r, 0, false, "Charged · wall charger", "Fully charged", __LINE__);
	r.kind = CH_PENDING;
	words_are(&r, 0, false, "", "Fully charged", __LINE__);

	printf("charging: the time to full\n");
	r = rd(50, 1500, 3900, 1500, 3000);
	CHECK(eta_after(&r, 0, CH_SETTLE_MS - 1000) == -1, "nothing said while it settles");
	/* 1050 mAh at 1.5 A is 42 min; the CV share, 450 mAh falling from
	 * 1.5 A to 150 mA, 46 min more: 88, up to 90 */
	CHECK(eta_after(&r, 0, CH_SETTLE_MS) == 90, "CC then CV: 1 h 30 min");
	r = rd(90, 600, 4300, 2700, 3000);
	/* 300 mAh, 600 mA falling to 150: 300/450 x ln 4 h = 55.5 min, to 60 */
	CHECK(eta_after(&r, 0, 60000) == 60, "in CV: 1 h");
	r = rd(99, 160, 4340, 2990, 3000);
	CHECK(eta_after(&r, 0, 60000) >= 0 && eta_after(&r, 0, 60000) <= 5, "at the very end: almost full");
	r.full = true;
	CHECK(eta_after(&r, 0, 60000) == 0, "full is 0");
	r = rd(50, 1500, 3900, 1500, 3000);
	r.limit = 80;
	/* 900 mAh at 1.5 A, all before the CV phase: 36 min, to 40 */
	CHECK(eta_after(&r, 0, 60000) == 40, "to 80%: 40 min");
	r.limit = 90;
	/* 1050 mAh at 1.5 A is 42 min; then 150 of the CV share's 450, the
	 * current falling from 1.5 A to 1.05 A, 7 min more: 49, to 50 */
	CHECK(eta_after(&r, 0, 60000) == 50, "to 90%: 50 min");
	r.limit = 100;
	CHECK(eta_after(&r, 0, 60000) == 90, "a limit of 100 is none");
	r = rd(85, 600, 4300, 2550, 3000);
	r.limit = 85;
	CHECK(eta_after(&r, 0, 60000) == 0, "at the limit: there");
	r = rd(88, 600, 4300, 2640, 3000);
	r.limit = 90;
	/* In CV, 60 of the 360 left, from 600 mA: 360/450 x ln(600/525) h = 6.4 min, to 10 */
	CHECK(eta_after(&r, 0, 60000) == 10, "to 90% in the CV phase: 10 min");
	r = rd(50, 1500, 3900, -1, 3000);
	CHECK(eta_after(&r, 0, 60000) == -1, "no charge numbers: nothing");
	r = rd(50, 10, 3900, 1500, 3000);
	CHECK(eta_after(&r, 0, 60000) == -1, "nothing going in: nothing");
	{
		/* The average follows a change in about its time constant */
		ch_eta e = { 0 };
		ch_reading a = rd(50, 1500, 3900, 1500, 3000), c = rd(50, 750, 3900, 1500, 3000);
		unsigned t;

		for (t = 0; t <= 60000; t += 1000) ch_eta_note(&e, t, &a);
		for (; t <= 60000 + CH_SMOOTH_MS; t += 1000) ch_eta_note(&e, t, &c);
		CHECK(e.ma > 750 + 750 * 0.30 && e.ma < 750 + 750 * 0.45, "one time constant: about 37% left");
		ch_eta_note(&e, t, &(ch_reading){ 50, 0, 3900, 1500, 3000, CH_WALL, true, false, false, 0, true });
		CHECK(!e.primed, "the current gone: start over");
	}

	printf("charging: the kind, once sure\n");
	kind_wait(1000);
	kind_wait(0xFFFFFFFFu - 3000u);

	printf("charging: a full charge, held for\n");
	full_once();

	printf("charging: a charge that is over\n");
	over_reading();
	over_rule(1000);
	over_rule(0xFFFFFFFFu - CH_OVER_MS / 3);

	printf("charging: the screen's rules\n");
	rules(1000);
	printf("charging: across the clock's wrap\n");
	rules(0xFFFFFFFFu - 30000u);

	if (failures) {
		printf("charging: %d FAILED\n", failures);
		return 1;
	}
	printf("charging: ok\n");
	return 0;
}
