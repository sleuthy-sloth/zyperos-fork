/* SPDX-License-Identifier: GPL-3.0-only */
/* The launcher's half of usbrole (src/usbpower.h): usbrole's state lines as
 * it writes them, a request as usbrole reads it, and the question asked once
 * per plug, after the plug has waited USBPOWER_ASK_MS, never for a computer's
 * plug that usbrole says may not be asked about; and Automatic offered once,
 * at the second USB Accessory answer. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../src/usbpower.h"

static int fails;

#define CHECK(cond, ...) do { \
	if (!(cond)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
	               fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } \
} while (0)

/* The plug asked about, or 0 (USBPOWER_ASK only) */
static unsigned follow(usbpower_follow_state *f, const usb_power *p, unsigned now)
{
	unsigned plug;

	return usbpower_follow(f, p, now, &plug) == USBPOWER_ASK ? plug : 0;
}

int main(void)
{
	usb_power p;
	usbpower_follow_state f = { 0 };
	unsigned plug;
	char dir[] = "/tmp/usbpower-check-XXXXXX", path[256], text[32] = "";
	FILE *fp;
	unsigned t;

	/* usbrole's own line (plastron's usbrole.c write_state) */
	CHECK(usbpower_parse("plug=7 ask=1 pin=1 vbus=0 computer=0 role=device auto=0\n", &p) &&
	      p.plug == 7 && p.ask && p.pin == 1 && p.vbus == 0 && !p.computer && !p.host,
	      "a plug that may be asked about");
	CHECK(usbpower_waits(&p), "a plug that waits for power is not waiting");
	CHECK(usbpower_parse("plug=3 ask=0 pin=1 vbus=0 computer=0 role=device auto=0\n", &p) && !p.ask &&
	      usbpower_waits(&p), "a computer's plug that waits");
	CHECK(usbpower_parse("plug=3 ask=0 pin=1 vbus=1 computer=0 role=host auto=0\n", &p) && p.host &&
	      !usbpower_waits(&p), "a host port waits");
	CHECK(usbpower_parse("plug=0 ask=0 pin=0 vbus=1 computer=0 role=device auto=0\n", &p) &&
	      !usbpower_waits(&p), "a computer giving power waits");
	CHECK(!p.batt_low, "a battery not said low is low");
	CHECK(usbpower_parse("plug=0 ask=0 pin=0 vbus=0 computer=0 role=device auto=0 paused=0 fed=- batt=low\n", &p) &&
	      p.batt_low && !p.host && p.fed == USBPOWER_FED_UNTOLD, "a battery too low for the port's 5 V");
	CHECK(!usbpower_parse("plug=1 ask=1 pin=1\n", &p) && !p.known, "half a line read");
	CHECK(!usbpower_parse("plug=1 ask=1 pin=1 vbus=0 computer=0 role=otg auto=0\n", &p), "a role of no kind read");
	CHECK(!usbpower_parse("", &p) && !usbpower_parse(NULL, &p), "nothing read");

	/* fed= (usbrole's ur_fed_word): which host configured the gadget, for
	 * Computer Connected (usblink.c); lines without it, and words this
	 * launcher does not know, untold, so the question is asked as ever */
	CHECK(usbpower_parse("plug=0 ask=0 pin=0 vbus=1 computer=0 role=device auto=0 paused=0 fed=handheld\n", &p) &&
	      p.known && p.vbus == 1 && !p.paused && p.fed == USBPOWER_FED_HANDHELD,
	      "a gadget configured by a ZyperOS handheld that feeds this one not read (fed %d)", p.fed);
	CHECK(usbpower_parse("plug=0 ask=0 pin=0 vbus=1 computer=0 role=device auto=0 paused=0 fed=computer\n", &p) &&
	      p.fed == USBPOWER_FED_COMPUTER, "a computer's configuration not read (fed %d)", p.fed);
	CHECK(usbpower_parse("plug=0 ask=0 pin=0 vbus=1 computer=0 role=device auto=0 paused=0 fed=wait\n", &p) &&
	      p.fed == USBPOWER_FED_WAIT, "a data port's power, not configured yet, not read (fed %d)", p.fed);
	CHECK(usbpower_parse("plug=0 ask=0 pin=0 vbus=0 computer=0 role=device auto=0 paused=0 fed=no\n", &p) &&
	      p.fed == USBPOWER_FED_NO, "no data port's power not read (fed %d)", p.fed);
	CHECK(usbpower_parse("plug=2 ask=1 pin=1 vbus=0 computer=0 role=device auto=1 paused=1 fed=-\n", &p) &&
	      p.fed == USBPOWER_FED_UNTOLD && p.ask && p.automatic && p.paused,
	      "a board without the gadget (the R36S) read as told, or the rest of its line lost");
	CHECK(usbpower_parse("plug=0 ask=0 pin=0 vbus=1 computer=0 role=device auto=0 paused=0\n", &p) &&
	      p.fed == USBPOWER_FED_UNTOLD, "a usbrole from before fed= read as told (fed %d)", p.fed);
	CHECK(usbpower_parse("plug=0 ask=0 pin=0 vbus=1 computer=0 role=device auto=0\n", &p) &&
	      p.fed == USBPOWER_FED_UNTOLD, "a usbrole from before paused= read as told (fed %d)", p.fed);
	CHECK(usbpower_parse("plug=0 ask=0 pin=0 vbus=1 computer=0 role=device auto=0 paused=0 fed=tablet\n", &p) &&
	      p.fed == USBPOWER_FED_UNTOLD, "a word this launcher does not know read as told (fed %d)", p.fed);
	CHECK(usbpower_parse("plug=0 ask=0 pin=0 vbus=1 computer=0 role=device auto=0 paused=0 fed=handhelds\n", &p) &&
	      p.fed == USBPOWER_FED_UNTOLD, "a longer word read as handheld (fed %d)", p.fed);

	/* Once per plug, after 2 s of being askable; a plug that stops being
	 * askable starts again; a new plug is asked about again */
	usbpower_parse("plug=4 ask=1 pin=1 vbus=0 computer=0 role=device auto=0", &p);
	for (t = 1000; t < 1000 + USBPOWER_ASK_MS; t += 100)
		CHECK(!follow(&f, &p, t), "asked at %u, before 2 s", t);
	CHECK(follow(&f, &p, 1000 + USBPOWER_ASK_MS) == 4, "not asked after 2 s");
	CHECK(!follow(&f, &p, 9000), "asked twice for one plug");
	usbpower_parse("plug=5 ask=1 pin=1 vbus=0 computer=0 role=device auto=0", &p);
	CHECK(!follow(&f, &p, 10000), "a new plug asked at once");
	usbpower_parse("plug=5 ask=0 pin=1 vbus=1 computer=0 role=device auto=0", &p);
	CHECK(!follow(&f, &p, 11000), "asked while power comes in");
	usbpower_parse("plug=5 ask=1 pin=1 vbus=0 computer=0 role=device auto=0", &p);
	CHECK(!follow(&f, &p, 11500), "the wait did not start again");
	CHECK(follow(&f, &p, 11500 + USBPOWER_ASK_MS) == 5, "plug 5 never asked about");
	usbpower_parse("plug=6 ask=0 pin=1 vbus=0 computer=0 role=device auto=0", &p);
	CHECK(!follow(&f, &p, 30000) && !follow(&f, &p, 60000),
	      "a computer's plug was asked about");

	/* The quick swap of 2026-11-10: a plug right after a computer's is
	 * asked about like any other, never told to replug; told to replug only
	 * when a computer showed up on the bus during the plug, once */
	{
		usbpower_follow_state g = { 0 };

		usbpower_parse("plug=1 ask=1 pin=1 vbus=0 computer=0 role=device auto=0", &p);
		CHECK(usbpower_follow(&g, &p, 1000, &plug) == USBPOWER_NOTHING, "asked at once");
		CHECK(usbpower_follow(&g, &p, 1000 + USBPOWER_ASK_MS, &plug) == USBPOWER_ASK && plug == 1,
		      "a plug right after a computer's not asked about");
		usbpower_parse("plug=1 ask=0 pin=1 vbus=0 computer=1 role=device auto=0", &p);
		CHECK(usbpower_follow(&g, &p, 9000, &plug) == USBPOWER_REPLUG && plug == 1,
		      "a computer on the bus, waiting: not told to replug");
		CHECK(usbpower_follow(&g, &p, 9500, &plug) == USBPOWER_NOTHING, "told twice for one plug");
		/* Waiting with no computer seen and not askable (the boot grace):
		 * neither asked nor told */
		usbpower_parse("plug=2 ask=0 pin=1 vbus=0 computer=0 role=device auto=0", &p);
		CHECK(usbpower_follow(&g, &p, 10000, &plug) == USBPOWER_NOTHING &&
		      usbpower_follow(&g, &p, 20000, &plug) == USBPOWER_NOTHING, "told or asked in the grace");
		/* Power Automatically: never asked, usbrole powers it */
		usbpower_parse("plug=3 ask=1 pin=1 vbus=0 computer=0 role=device auto=1", &p);
		CHECK(usbpower_follow(&g, &p, 30000, &plug) == USBPOWER_NOTHING &&
		      usbpower_follow(&g, &p, 40000, &plug) == USBPOWER_NOTHING, "asked in automatic");
		CHECK(p.automatic, "auto=1 not read");
		CHECK(!p.paused, "a line without paused= read as paused");
		/* Automatic paused by a computer (the Mac's dropping port,
		 * 2026-11-10): its next plug gets the replug message at once,
		 * and the question after 2 s, once each */
		CHECK(usbpower_parse("plug=7 ask=1 pin=1 vbus=0 computer=0 role=device auto=1 paused=1", &p) &&
		      p.paused && p.automatic, "paused=1 not read");
		CHECK(usbpower_follow(&g, &p, 50000, &plug) == USBPOWER_REPLUG && plug == 7,
		      "paused: the plug after the computer not told to replug");
		CHECK(usbpower_follow(&g, &p, 50200, &plug) == USBPOWER_NOTHING, "paused: asked at once");
		CHECK(usbpower_follow(&g, &p, 50200 + USBPOWER_ASK_MS, &plug) == USBPOWER_ASK && plug == 7,
		      "paused: not asked about after 2 s");
		CHECK(usbpower_follow(&g, &p, 60000, &plug) == USBPOWER_NOTHING, "paused: asked or told twice");
		CHECK(!usbpower_parse("plug=7 ask=1 pin=1 vbus=0 computer=0 role=device auto=1 paused=", &p) ||
		      !p.paused, "an empty paused= read as paused");
	}

	/* The message an answer leaves up, until its plug ends. Computer's:
	 * the cable out, another plug, power in (the computer connected), or
	 * the port a host (USB Accessory after all) */
	usbpower_parse("plug=4 ask=1 pin=1 vbus=0 computer=0 role=device auto=0 paused=0", &p);
	CHECK(!usbpower_said_ends(USBPOWER_SAY_COMPUTER, 4, &p), "Computer's message gone while the plug waits");
	CHECK(usbpower_said_ends(USBPOWER_SAY_COMPUTER, 3, &p), "Computer's message kept for another plug");
	usbpower_parse("plug=4 ask=0 pin=0 vbus=0 computer=0 role=device auto=0 paused=0", &p);
	CHECK(usbpower_said_ends(USBPOWER_SAY_COMPUTER, 4, &p), "Computer's message kept, the cable out");
	usbpower_parse("plug=4 ask=0 pin=1 vbus=1 computer=0 role=device auto=0 paused=0", &p);
	CHECK(usbpower_said_ends(USBPOWER_SAY_COMPUTER, 4, &p), "Computer's message kept, power in");
	usbpower_parse("plug=4 ask=0 pin=1 vbus=1 computer=0 role=host auto=0 paused=0", &p);
	CHECK(usbpower_said_ends(USBPOWER_SAY_COMPUTER, 4, &p), "Computer's message kept, the port a host");
	CHECK(usbpower_said_ends(USBPOWER_SAY_NONE, 4, &p), "no message is up, yet it goes on");
	/* Phone's and the iPhone's: Phone powers the phone (2026-11-13: on a
	 * USB-C to USB-C cable a phone is always the side that waits, and once
	 * powered it is on the handheld's bus as a device), so the port a host is
	 * their point and keeps them, its power reading then the port's own. They
	 * end with the cable out, another plug, usbrole unread, or power in while
	 * the port is no host (the phone on an adapter, a new plug anyway). */
	for (int say = USBPOWER_SAY_PHONE; say <= USBPOWER_SAY_IPHONE; say++) {
		usbpower_parse("plug=4 ask=1 pin=1 vbus=0 computer=0 role=device auto=0 paused=0", &p);
		CHECK(!usbpower_said_ends(say, 4, &p), "Phone's message gone while the phone waits for power");
		CHECK(usbpower_said_ends(say, 5, &p), "Phone's message kept for another plug");
		usbpower_parse("plug=4 ask=0 pin=1 vbus=0 computer=0 role=host auto=0 paused=0", &p);
		CHECK(!usbpower_said_ends(say, 4, &p), "Phone's message gone, the port powering the phone");
		usbpower_parse("plug=4 ask=0 pin=1 vbus=1 computer=0 role=host auto=0 paused=0", &p);
		CHECK(!usbpower_said_ends(say, 4, &p), "Phone's message gone, the port's own power read as power in");
		usbpower_parse("plug=4 ask=0 pin=0 vbus=1 computer=0 role=device auto=0 paused=0", &p);
		CHECK(usbpower_said_ends(say, 4, &p), "Phone's message kept, the phone giving power");
		usbpower_parse("plug=4 ask=0 pin=0 vbus=0 computer=0 role=host auto=0 paused=0", &p);
		CHECK(usbpower_said_ends(say, 4, &p), "Phone's message kept, the cable out while powered");
		usbpower_parse("plug=4 ask=0 pin=1 vbus=1 computer=0 role=device auto=0 paused=0", &p);
		CHECK(usbpower_said_ends(say, 4, &p), "Phone's message kept, power in");
		CHECK(usbpower_said_ends(say, 4, &(usb_power){ 0 }), "Phone's message kept, usbrole unread");
	}

	/* Back on with the accessory that was powered at the power-off: powered
	 * again unasked, only the first plug, there from the start */
	usbpower_parse("plug=1 ask=1 pin=1 vbus=0 computer=0 role=device auto=0 paused=0", &p);
	CHECK(usbpower_resume(&p, true, 4000), "the kept accessory at the start: not powered again");
	CHECK(!usbpower_resume(&p, false, 4000), "nothing kept: powered unasked");
	CHECK(!usbpower_resume(&p, true, USBPOWER_RESUME_MS), "a plug made after the start: powered unasked");
	usbpower_parse("plug=2 ask=1 pin=1 vbus=0 computer=0 role=device auto=0 paused=0", &p);
	CHECK(!usbpower_resume(&p, true, 4000), "a second plug: powered unasked");
	usbpower_parse("plug=1 ask=0 pin=1 vbus=1 computer=0 role=device auto=0 paused=0", &p);
	CHECK(!usbpower_resume(&p, true, 4000), "power coming in: powered");
	usbpower_parse("plug=1 ask=1 pin=1 vbus=0 computer=0 role=device auto=1 paused=0", &p);
	CHECK(!usbpower_resume(&p, true, 4000), "on Automatic: granted besides usbrole's own");
	usbpower_parse("plug=1 ask=0 pin=1 vbus=0 computer=1 role=device auto=0 paused=0", &p);
	CHECK(!usbpower_resume(&p, true, 4000), "a computer seen: powered again");

	/* Zyper's offer of Automatic: at the second USB Accessory answer, on
	 * Ask, while it was never answered; once answered, never again; an
	 * offer with no answer comes back at the next USB Accessory */
	{
		unsigned n = 99, i;

		CHECK(!usbpower_offer_after(0, false, false, &n) && n == 1, "the first answer: offered, or %u kept", n);
		CHECK(usbpower_offer_after(n, false, false, &n) && n == USBPOWER_OFFER_AT,
		      "the second answer: not offered (%u kept)", n);
		/* No answer to it (POWER): offered again, the count no higher */
		CHECK(usbpower_offer_after(n, false, false, &n) && n == USBPOWER_OFFER_AT,
		      "an offer with no answer not offered again (%u kept)", n);
		/* Answered: never again, whatever the count; the count left as it is */
		for (i = 0; i < 2 * USBPOWER_OFFER_AT; i++)
			CHECK(!usbpower_offer_after(n, false, true, &n) && n == USBPOWER_OFFER_AT,
			      "an answered offer offered again (%u kept)", n);
		CHECK(!usbpower_offer_after(0, false, true, &n) && n == 0, "answered: counted on");
		/* On Automatic (a paused Automatic asks): not counted, not offered */
		CHECK(!usbpower_offer_after(1, true, false, &n) && n == 1, "on Automatic: offered or counted");
		CHECK(!usbpower_offer_after(USBPOWER_OFFER_AT, true, false, &n), "on Automatic: offered");
		/* A count from before past the offer's: due, and kept as it was */
		CHECK(usbpower_offer_after(7, false, false, &n) && n == 7, "a higher count: not offered");
	}

	/* A question that came by itself: a button held through its start, or
	 * pressed in its first half second, counts only after a release */
	{
		usbpower_guard g;
		const unsigned A = 1u << 1, B = 1u << 2, L = 1u << 3;

		/* B held as it appeared (the menus' back), still down: nothing */
		usbpower_guard_start(&g, 10000, B);
		CHECK(usbpower_guard_pass(&g, 10100, B, 0) == 0, "held through: counted");
		CHECK(usbpower_guard_pass(&g, 11000, B, B) == 0, "held through, past the half second: counted");
		/* Let go, then pressed again: answers at once */
		CHECK(usbpower_guard_pass(&g, 11100, 0, 0) == 0, "a release counted as a press");
		CHECK(usbpower_guard_pass(&g, 11200, B, B) == B, "released then pressed: not counted");
		/* A pressed at 0.4 s: not counted, and not after either while it is down */
		usbpower_guard_start(&g, 20000, 0);
		CHECK(usbpower_guard_pass(&g, 20000 + USBPOWER_TAKES_MS - 1, A, A) == 0, "a press at 0.499 s counted");
		CHECK(usbpower_guard_pass(&g, 20000 + USBPOWER_TAKES_MS + 50, A, A) == 0, "the early press, still down, counted");
		CHECK(usbpower_guard_pass(&g, 20000 + USBPOWER_TAKES_MS + 100, 0, 0) == 0, "its release counted");
		CHECK(usbpower_guard_pass(&g, 20000 + USBPOWER_TAKES_MS + 150, A, A) == A, "pressed again: not counted");
		/* At 0.5 s exactly: counts */
		usbpower_guard_start(&g, 30000, 0);
		CHECK(usbpower_guard_pass(&g, 30000 + USBPOWER_TAKES_MS, L, L) == L, "a press at 0.5 s not counted");
		/* One held, another pressed after the half second: that one counts */
		usbpower_guard_start(&g, 40000, B);
		CHECK(usbpower_guard_pass(&g, 40000 + USBPOWER_TAKES_MS + 10, B | A, A) == A, "a fresh press beside a held one");
		/* The hints from the half second */
		CHECK(!usbpower_guard_hints(&g, 40000 + USBPOWER_TAKES_MS - 1) && usbpower_guard_hints(&g, 40000 + USBPOWER_TAKES_MS),
		      "the hints before the half second, or not after");
		/* The clock's wrap */
		usbpower_guard_start(&g, 0xfffffe00u, 0);
		CHECK(usbpower_guard_pass(&g, 0xfffffe00u + 100, A, A) == 0, "early across the wrap counted");
		CHECK(usbpower_guard_pass(&g, 0xfffffe00u + USBPOWER_TAKES_MS + 200, 0, 0) == 0 &&
		      usbpower_guard_pass(&g, 0xfffffe00u + USBPOWER_TAKES_MS + 300, A, A) == A,
		      "after the wrap, a fresh press not counted");
	}

	/* The files, in a scratch folder */
	CHECK(mkdtemp(dir) != NULL, "no scratch folder");
	snprintf(path, sizeof path, "%s/state", dir);
	CHECK(!usbpower_read(dir, &p), "a missing state read");
	if ((fp = fopen(path, "w"))) {
		fputs("plug=9 ask=1 pin=1 vbus=0 computer=0 role=device auto=0\n", fp);
		fclose(fp);
	}
	CHECK(usbpower_read(dir, &p) && p.plug == 9 && p.ask, "the state file not read");
	CHECK(usbpower_request(dir, 9), "the request not written");
	snprintf(path, sizeof path, "%s/host", dir);
	if ((fp = fopen(path, "r"))) {
		if (!fgets(text, sizeof text, fp)) text[0] = '\0';
		fclose(fp);
	}
	CHECK(!strcmp(text, "9\n"), "the request reads \"%s\"", text);
	snprintf(path, sizeof path, "%s/host.new", dir);
	CHECK(access(path, F_OK) != 0, "the request's temporary file left behind");
	/* A link where the state goes is not followed */
	snprintf(path, sizeof path, "%s/state", dir);
	unlink(path);
	CHECK(symlink("/etc/hosts", path) == 0, "no link made");
	CHECK(!usbpower_read(dir, &p), "a link read as the state");
	/* The setting, written whole */
	CHECK(usbpower_mode(dir, true), "the mode not written");
	{
		char mp[256], mt[16] = "";
		FILE *mf;

		snprintf(mp, sizeof mp, "%s/mode", dir);
		if ((mf = fopen(mp, "r"))) { if (!fgets(mt, sizeof mt, mf)) mt[0] = 0; fclose(mf); }
		CHECK(!strcmp(mt, "auto\n"), "the mode reads \"%s\"", mt);
		CHECK(usbpower_mode(dir, false), "the mode not written back");
		if ((mf = fopen(mp, "r"))) { if (!fgets(mt, sizeof mt, mf)) mt[0] = 0; fclose(mf); }
		CHECK(!strcmp(mt, "ask\n"), "the mode reads \"%s\"", mt);
		unlink(mp);
	}
	/* Demand-driven host mode toggle, written whole */
	CHECK(usbpower_demand(dir, true), "host demand on not written");
	snprintf(path, sizeof path, "%s/host", dir);
	if ((fp = fopen(path, "r"))) {
		if (!fgets(text, sizeof text, fp)) text[0] = '\0';
		fclose(fp);
	}
	CHECK(!strcmp(text, "on\n"), "host demand on reads \"%s\"", text);
	CHECK(usbpower_demand(dir, false), "host demand off not written");
	if ((fp = fopen(path, "r"))) {
		if (!fgets(text, sizeof text, fp)) text[0] = '\0';
		fclose(fp);
	}
	CHECK(!strcmp(text, "off\n"), "host demand off reads \"%s\"", text);
	unlink(path);
	snprintf(path, sizeof path, "%s/state", dir);
	unlink(path);
	rmdir(dir);

	if (fails) {
		fprintf(stderr, "usbpower-check: %d failed\n", fails);
		return 1;
	}
	printf("usbpower-check: usbrole's lines read, a request written whole, asked once per plug after 2 s, "
	       "Automatic offered once at the second USB Accessory\n");
	return 0;
}
