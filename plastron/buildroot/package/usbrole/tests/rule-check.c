/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * usbrole's rule (src/rule.h), replayed. The nine plugs of a Mac that
 * usbrole's data build traced on 2026-11-10, as the readings came: never host
 * unanswered. The quick swap of that day (the Mac's cable out, the TP-Link in
 * a second later) and a plug made during a game: asked about, and host on
 * the answer. Power Automatically: host after the settle. And never with
 * power in, a charger detection, a failed reading or a computer on the bus.
 */
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../src/rule.h"

static int fails;

#define CHECK(cond, ...) do { \
	if (!(cond)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
	               fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } \
} while (0)

typedef struct { unsigned at; ur_sense in; } step;

#define S(p, v, c, k) { (p), (v), (c), (k) }

/* Readings from t0 to `end`, the rule asked at each change and every 50 ms
 * (usbrole asks at each event; asking more often must change nothing).
 * `grant_all`: the launcher says USB Accessory the moment it may be asked, as a
 * player who presses A at once would. Returns how many times it went host;
 * every decision held to the safety rule. */
static int run(const char *what, const step *st, int n, unsigned end, int grant_all,
               int auto_mode, unsigned *asked_at)
{
	ur_state s;
	unsigned now, again;
	int i = 0, role = UR_DEVICE, hosts = 0;

	memset(&s, 0, sizeof s);
	s.auto_mode = auto_mode;
	if (asked_at) *asked_at = 0;
	for (now = st[0].at; now <= end; now += 10) {
		const ur_sense *in;
		int was = role;

		while (i < n && st[i].at <= now) i++;
		in = &st[i - 1].in;
		role = ur_decide(&s, in, now, &again);
		if (s.can_ask && asked_at && !*asked_at) *asked_at = now;
		if (s.can_ask && grant_all) {
			ur_grant(&s, s.plug);
			role = ur_decide(&s, in, now, &again);
		}
		if (role == UR_HOST && was == UR_DEVICE) {
			hosts++;
			CHECK(in->pin == 1 && in->vbus == 0 && !in->charger && !in->computer,
			      "%s: host at %u with pin %d power %d detection %d computer %d",
			      what, now, in->pin, in->vbus, in->charger, in->computer);
			CHECK(s.granted == s.plug, "%s: host at %u without an answer for plug %u", what, now, s.plug);
		}
	}
	return hosts;
}

/* The data build's trace, 2026-11-10 (times in ms of uptime): the Mac on
 * the cable from boot; then my plugs in the order I made them. The
 * port is never host and the launcher would ask about one plug only, the
 * seventh, where the Mac's port sat on the sink side after the cable had
 * been out for half a minute. */
static const step MAC[] = {
	{ 1115,     S(0, 1, 0, 0) },        /* booted with the Mac giving power */
	{ 2330,     S(0, 1, 1, 0) },        /* SDP */
	{ 31920225, S(0, 0, 1, 0) },        /* out */
	{ 31921330, S(0, 0, 0, 0) },
	{ 31945071, S(0, 1, 0, 0) },        /* plug 1, side A: power at once */
	{ 31945166, S(0, 1, 1, 0) },        /* CDP */
	{ 31955720, S(0, 0, 1, 0) },        /* out */
	{ 31955887, S(0, 0, 0, 0) },
	{ 31962090, S(0, 1, 0, 0) },        /* plug 2, side B */
	{ 31962179, S(0, 1, 1, 0) },
	{ 31969184, S(0, 0, 1, 0) },        /* out */
	{ 31970608, S(0, 0, 0, 0) },
	{ 31971407, S(1, 0, 0, 0) },        /* plug 3, side A: the Mac waits, 16.1 s */
	{ 31987526, S(0, 0, 0, 0) },        /* out */
	{ 31989092, S(1, 0, 0, 0) },        /* plug 4, side A: waits, 10.3 s */
	{ 31999346, S(0, 0, 0, 0) },        /* out */
	{ 32001438, S(0, 1, 0, 0) },        /* plug 5, side A: power */
	{ 32001732, S(0, 1, 1, 0) },
	{ 32010984, S(0, 0, 1, 0) },        /* out */
	{ 32012421, S(0, 0, 0, 0) },
	{ 32013342, S(0, 1, 0, 0) },        /* plug 6, side B: power */
	{ 32013436, S(0, 1, 1, 0) },
	{ 32026789, S(0, 0, 1, 0) },        /* out */
	{ 32028420, S(0, 0, 0, 0) },
	{ 32055817, S(1, 0, 0, 0) },        /* plug 7, back in: the Mac waits */
	{ 32107539, S(0, 0, 0, 0) },        /* it turns to the source side by itself */
	{ 32109030, S(0, 1, 0, 0) },
	{ 32109892, S(0, 1, 1, 0) },        /* CDP: the link */
};

static void mac_replugs(void)
{
	int n = (int)(sizeof MAC / sizeof MAC[0]);
	unsigned asked;

	/* Nobody answers: never host. Every plug where the Mac waited may be
	 * asked about, the first at plug 3, once its detection had cleared:
	 * no plug inherits the last one's power (2026-11-10) */
	CHECK(!run("the Mac, nobody answers", MAC, n, 32115000, 0, 0, &asked), "the Mac's plugs: host");
	CHECK(asked >= 31971407 && asked < 31971407 + 20, "the Mac's plugs: first asked at %u, not plug 3", asked);
	/* Answered at every chance: host only under the safety rule (run holds
	 * every one), never while the Mac gives power */
	run("the Mac, answered at every chance", MAC, n, 32115000, 1, 0, NULL);
}

/* 2026-11-10, in Crazy Taxi 2: the Mac cable out, the TP-Link in a second
 * later, while the detection (CDP) still lingered. Not asked about while it
 * lingers; asked once it clears; host on the answer */
static void quick_swap(void)
{
	static const step st[] = {
		{ 0,     S(0, 1, 1, 0) },        /* the Mac giving power, CDP */
		{ 20000, S(0, 0, 1, 0) },        /* out: power gone, CDP lingers */
		{ 21000, S(1, 0, 1, 0) },        /* the adapter in */
		{ 21500, S(1, 0, 0, 0) },        /* the detection clears */
	};
	unsigned asked;

	CHECK(!run("the swap, nobody answers", st, 4, 60000, 0, 0, &asked), "the swap went host unasked");
	CHECK(asked == 21500, "the swap: asked at %u, not when the detection cleared", asked);
	CHECK(run("the swap, USB Accessory", st, 4, 60000, 1, 0, NULL) == 1, "the swap: not host on the answer");
}

/* An adapter plugged in during a game: it waits, unpowered, for as long as
 * the game lasts, and is powered on the answer the shelf gets after it */
static void plugged_in_a_game(void)
{
	static const step st[] = { { 0, S(0, 0, 0, 0) }, { 40000, S(1, 0, 0, 0) } };
	ur_state s;
	unsigned again, t;
	int i = 0;

	memset(&s, 0, sizeof s);
	for (t = 0; t <= 100000; t += 10) {
		while (i < 2 && st[i].at <= t) i++;
		CHECK(ur_decide(&s, &st[i - 1].in, t, &again) == UR_DEVICE, "the game's plug went host unasked at %u", t);
	}
	CHECK(s.can_ask && ur_grant(&s, s.plug), "the game's plug, back on the shelf: refused");
	CHECK(ur_decide(&s, &st[1].in, 100010, &again) == UR_HOST, "the game's plug: not host on the answer");
}

/* USB Accessory by mistake on the Mac's waiting plug: the Mac shows up on
 * the bus and the port goes back to device for the rest of the plug */
static void mac_power_it_by_mistake(void)
{
	static const step st[] = {
		{ 0,     S(0, 0, 0, 0) },
		{ 40000, S(1, 0, 0, 0) },        /* the Mac waits */
		{ 42500, S(1, 0, 0, 1) },        /* fed: "Product: Mac" on the bus */
		{ 42600, S(1, 0, 0, 0) },
		{ 60000, S(0, 0, 0, 0) },
		{ 61500, S(0, 1, 1, 0) },        /* it gives power: the link */
	};
	ur_state s;
	unsigned again, t;
	int i = 0, role, hosts = 0, was = UR_DEVICE;

	memset(&s, 0, sizeof s);
	for (t = 0; t <= 70000; t += 10) {
		while (i < 6 && st[i].at <= t) i++;
		if (t == 41000) CHECK(ur_grant(&s, s.plug), "USB Accessory on the Mac's plug was refused");
		role = ur_decide(&s, &st[i - 1].in, t, &again);
		if (t > 42600 && t < 60000) CHECK(!ur_grant(&s, s.plug), "the Mac's plug granted again at %u", t);
		if (role == UR_HOST && was == UR_DEVICE) hosts++;
		if (t >= 42500) CHECK(role == UR_DEVICE, "the Mac on the bus: host at %u", t);
		was = role;
	}
	CHECK(hosts == 1, "USB Accessory by mistake: host %d times", hosts);
}

/* A USB-C DAC a minute after boot: asked about after the grace, host the
 * moment USB Accessory comes for its plug, and back to device when it goes */
static void dac(void)
{
	static const step st[] = {
		{ 0,     S(0, 0, 0, 0) },
		{ 60000, S(1, 0, 0, 0) },
		{ 90000, S(0, 0, 0, 0) },       /* out */
		{ 91000, S(1, 0, 0, 0) },       /* in again, a second later */
	};
	ur_state s;
	unsigned again, t, first = 0;
	int i = 0, role;

	memset(&s, 0, sizeof s);
	for (t = 0; t <= 95000; t += 10) {
		while (i < 4 && st[i].at <= t) i++;
		role = ur_decide(&s, &st[i - 1].in, t, &again);
		if (t == 59990) CHECK(!ur_grant(&s, 1), "an answer before anything wanted power was kept");
		if (t == 60000) {
			first = s.plug;
			CHECK(s.can_ask, "the DAC: not asked about");
			CHECK(role == UR_DEVICE, "the DAC: host before the answer");
			CHECK(!ur_grant(&s, first + 1), "an answer for another plug was kept");
			CHECK(ur_grant(&s, first), "the answer for the DAC's plug was refused");
		}
		if (t == 60010) CHECK(role == UR_HOST, "the DAC: not host after the answer");
		if (t > 60010 && t < 90000) CHECK(role == UR_HOST, "the DAC: host ended at %u", t);
		if (t >= 90000) CHECK(role == UR_DEVICE, "the DAC out, or in again unasked: host at %u", t);
		if (t == 91000) {
			CHECK(s.plug == first + 1, "in again: the same plug number");
			CHECK(s.can_ask, "in again a second later: not asked about");
		}
	}
}

/* At boot: not asked about in the grace */
static void dac_at_boot(void)
{
	static const step st[] = { { 1000, S(1, 0, 0, 0) } };
	unsigned asked;

	CHECK(!run("DAC at boot", st, 1, 1000 + UR_GRACE_MS + 5000, 0, 0, &asked), "DAC at boot: host unasked");
	CHECK(asked == 1000 + UR_GRACE_MS, "DAC at boot: asked at %u", asked);
	CHECK(run("DAC at boot, answered", st, 1, 1000 + UR_GRACE_MS + 5000, 1, 0, NULL) == 1,
	      "DAC at boot: not host after the answer");
}

/* Power Automatically: a DAC is host after its settle with no answer; the
 * Mac waiting is too, shows up on the bus, and goes back to device for the
 * rest of its plug; a charger and failed readings never */
static void automatic(void)
{
	static const step dac_st[] = { { 0, S(0, 0, 0, 0) }, { 10000, S(1, 0, 0, 0) } };
	static const step mac_st[] = {
		{ 0,     S(0, 0, 0, 0) },
		{ 10000, S(1, 0, 0, 0) },                          /* the Mac waits */
		{ 10000 + UR_SETTLE_MS + 1900, S(1, 0, 0, 1) },    /* fed, on the bus */
		{ 10000 + UR_SETTLE_MS + 2000, S(1, 0, 0, 0) },    /* still waiting */
	};
	static const step charger[] = { { 0, S(0, 1, 1, 0) }, { 5000, S(1, 1, 1, 0) } };
	static const step no_power_reading[] = { { 0, S(1, -1, 0, 0) } };
	unsigned asked;
	int h;

	/* The settle: device until it has passed, host the moment it has */
	{
		ur_state a;
		unsigned again;
		ur_sense none = S(0, 0, 0, 0), want = S(1, 0, 0, 0);

		memset(&a, 0, sizeof a);
		a.auto_mode = 1;
		ur_decide(&a, &none, 0, &again);
		CHECK(ur_decide(&a, &want, 10000, &again) == UR_DEVICE && again == UR_SETTLE_MS,
		      "auto: host before the settle, or no time to look again (%u)", again);
		CHECK(ur_decide(&a, &want, 10000 + UR_SETTLE_MS - 1, &again) == UR_DEVICE, "auto: host 1 ms early");
		CHECK(ur_decide(&a, &want, 10000 + UR_SETTLE_MS, &again) == UR_HOST, "auto: not host after the settle");
	}
	h = run("auto, a DAC", dac_st, 2, 30000, 0, 1, &asked);
	CHECK(h == 1, "auto: the DAC host %d times", h);
	h = run("auto, the Mac", mac_st, 4, 60000, 0, 1, NULL);
	CHECK(h == 1, "auto: the Mac fed %d times in one plug", h);
	CHECK(!run("auto, a charger", charger, 2, 30000, 0, 1, NULL), "auto: a charger went host");
	CHECK(!run("auto, no power reading", no_power_reading, 1, 30000, 0, 1, NULL), "auto: a failed reading went host");
}

/* The Mac fed by mistake shows up on the bus; the cable out, a DAC in: the
 * DAC's plug knows nothing of the Mac's, and is asked about */
static void computer_then_dac(void)
{
	ur_state s;
	unsigned again;
	ur_sense want = S(1, 0, 0, 0), mac = S(1, 0, 0, 1), none = S(0, 0, 0, 0);

	memset(&s, 0, sizeof s);
	ur_decide(&s, &none, 0, &again);
	ur_decide(&s, &want, 10000, &again);
	CHECK(ur_grant(&s, s.plug), "the first plug refused");
	CHECK(ur_decide(&s, &want, 10010, &again) == UR_HOST, "the first plug not host");
	CHECK(ur_decide(&s, &mac, 12000, &again) == UR_DEVICE, "the Mac on the bus stayed host");
	CHECK(!s.can_ask, "the Mac's plug may still be asked about");
	ur_decide(&s, &none, 13000, &again);
	ur_decide(&s, &want, 13500, &again);
	CHECK(s.can_ask, "the DAC after the Mac: not asked about");
}

/* 2026-11-10 on the device, Automatic: the Mac on its sink side. Fed after
 * its settle, it shows up on the bus 1.9 s later; the port goes back to
 * device, the Mac's port drops with the power and comes back half a second
 * later as a new plug, and again, every 4.5 s until unplugged. A model of
 * that Mac, against the rule: fed at most once. And its plugs after that
 * are asked about, so an accessory swapped in is one press away; and once
 * the port has rested empty, Automatic is back. */
static void automatic_mac_loop(void)
{
	ur_state s;
	unsigned again, t, host_at = 0, gone_at = 0, asked = 0;
	int role = UR_DEVICE, hosts = 0, was = UR_DEVICE, pin = 0, seen = 0;
	ur_sense in;

	memset(&s, 0, sizeof s);
	s.auto_mode = 1;
	for (t = 0; t <= 120000; t += 10) {
		/* The Mac: plugged at 10 s, out at 100 s */
		if (t == 10000) pin = 1;
		if (role == UR_HOST && !host_at) host_at = t;
		if (role != UR_HOST) host_at = 0;
		seen = host_at && t - host_at >= 1900;
		/* Fed and then let go: its port drops for half a second */
		if (was == UR_HOST && role == UR_DEVICE && t < 100000) { pin = 0; gone_at = t; }
		if (gone_at && t - gone_at >= 500 && t < 100000) { pin = 1; gone_at = 0; }
		if (t == 100000) { pin = 0; gone_at = 0; }
		in = (ur_sense)S(pin, 0, 0, seen);
		was = role;
		role = ur_decide(&s, &in, t, &again);
		if (role == UR_HOST && was == UR_DEVICE) hosts++;
		if (t > 20000 && t < 100000 && s.can_ask && !asked) asked = t;
	}
	CHECK(hosts == 1, "Automatic and the Mac's dropping port: fed %d times", hosts);
	CHECK(asked, "the Mac's plug after the pause: not asked about");
	CHECK(!s.paused, "the pause outlived 20 s of an empty port");

	/* The pause: a quick swap to an adapter is asked about, granted with one
	 * press, and that answer ends the pause */
	{
		ur_sense want = S(1, 0, 0, 0), none = S(0, 0, 0, 0);

		memset(&s, 0, sizeof s);
		s.auto_mode = 1;
		ur_decide(&s, &none, 0, &again);
		ur_decide(&s, &want, 10000, &again);
		CHECK(ur_decide(&s, &want, 10000 + UR_SETTLE_MS, &again) == UR_HOST, "auto: not host");
		CHECK(ur_decide(&s, &(ur_sense)S(1, 0, 0, 1), 13900, &again) == UR_DEVICE, "the Mac seen: still host");
		CHECK(s.paused, "the Mac seen: Automatic not paused");
		ur_decide(&s, &none, 14000, &again);
		CHECK(again && again <= UR_REST_MS, "paused and empty: no time to look again (%u)", again);
		ur_decide(&s, &want, 15000, &again);        /* the adapter, a second later */
		CHECK(ur_decide(&s, &want, 15000 + UR_SETTLE_MS + 10, &again) == UR_DEVICE,
		      "paused: the next plug powered with no answer");
		CHECK(s.can_ask && ur_grant(&s, s.plug), "paused: the next plug not asked about");
		CHECK(ur_decide(&s, &want, 17100, &again) == UR_HOST, "paused: not host on the answer");
		CHECK(!s.paused, "the answer did not end the pause");
		/* An empty port 2.9 s keeps the pause, 3 s ends it */
		memset(&s, 0, sizeof s);
		s.auto_mode = 1;
		s.paused = 1;
		ur_decide(&s, &none, 10000, &again);
		ur_decide(&s, &none, 10000 + UR_REST_MS - 10, &again);
		CHECK(s.paused, "the pause ended before the port rested");
		ur_decide(&s, &want, 10000 + UR_REST_MS - 5, &again);
		ur_decide(&s, &none, 10000 + UR_REST_MS, &again);
		CHECK(s.paused, "a plug in the rest did not start it again");
		ur_decide(&s, &none, 10000 + 2 * UR_REST_MS, &again);
		CHECK(!s.paused, "a rested port kept the pause");
	}
}

/* Answered, then power comes in before the role changes: device */
static void power_after_grant(void)
{
	ur_state s;
	unsigned again;
	ur_sense dac = S(1, 0, 0, 0), powered = S(1, 1, 0, 0);

	memset(&s, 0, sizeof s);
	ur_decide(&s, &dac, 0, &again);
	ur_decide(&s, &dac, UR_GRACE_MS, &again);
	CHECK(ur_grant(&s, s.plug), "the answer refused");
	CHECK(ur_decide(&s, &powered, UR_GRACE_MS + 10, &again) == UR_DEVICE, "host with power in");
	CHECK(ur_decide(&s, &dac, UR_GRACE_MS + 20, &again) == UR_DEVICE,
	      "a plug went host on an answer from before the power came");
}

/* A computer or a charger, and failed readings, answered at every chance:
 * never host */
static void never(void)
{
	static const step computer[] = {
		{ 0,    S(0, 1, 0, 0) }, { 100, S(1, 1, 0, 0) }, { 300, S(1, 1, 1, 0) },
		{ 4000, S(1, 1, 1, 0) }, { 4300, S(0, 1, 1, 0) },
	};
	static const step no_power_reading[] = { { 0, S(1, -1, 0, 0) } };
	static const step no_pin_reading[] = { { 0, S(-1, 0, 0, 0) } };

	CHECK(!run("computer", computer, 5, 30000, 1, 0, NULL), "a computer went host");
	CHECK(!run("no power reading", no_power_reading, 1, 30000, 1, 0, NULL), "a failed power reading went host");
	CHECK(!run("no pin reading", no_pin_reading, 1, 30000, 1, 0, NULL), "a failed pin reading went host");
}

/* /etc/default/usbrole's one role for good, and the facts' lines (rule.c) */
static void fixed_and_facts(void)
{
	char text[4096], out[400];
	FILE *f;
	size_t got;

	CHECK(!ur_fixed_role(""), "no file's text is no role");
	CHECK(!ur_fixed_role("# ROLE=host in a comment\n"), "a comment is no role");
	CHECK(!ur_fixed_role("ROLE=hosted\n"), "ROLE=hosted is no role");
	CHECK(ur_fixed_role("# why\nROLE=device\n") && !strcmp(ur_fixed_role("# why\nROLE=device\n"), "device"),
	      "ROLE=device after a comment");
	CHECK(ur_fixed_role("ROLE=host") && !strcmp(ur_fixed_role("ROLE=host"), "host"), "ROLE=host at the end");
	CHECK(ur_fixed_role("ROLE=demand\n") && !strcmp(ur_fixed_role("ROLE=demand\n"), "demand"), "ROLE=demand");
	/* The R36S's own: a host for good, as ArkOS has it (a Wi-Fi adapter, a
	 * pad, a drive at once), a device only while File Transfer holds it */
	f = fopen("plastron/buildroot/board/r36s/rootfs-overlay/etc/default/usbrole", "r");
	CHECK(f != NULL, "the R36S's /etc/default/usbrole is there (run from the repository's top)");
	if (f) {
		got = fread(text, 1, sizeof text - 1, f);
		fclose(f);
		text[got] = '\0';
		CHECK(ur_fixed_role(text) && !strcmp(ur_fixed_role(text), "host"), "the R36S's port is a host for good");
		CHECK(got < sizeof text - 1, "the R36S's file fits usbrole's room for it");
		CHECK(ur_default(text, "FACTS_REGULATORS", out, sizeof out) && !strcmp(out, "vcc_host usb_midu otg_switch vcc_wifi LDO_REG9 vbus_otg"),
		      "the R36S's facts name its port's regulators: '%s'", out);
		CHECK(ur_default(text, "FACTS_PX30_USB2PHY", out, sizeof out) && !strcmp(out, "0xff2c0000"),
		      "the R36S's facts name its USB2 PHY's GRF: '%s'", out);
	}
	/* The BatleXP G350's own: cold device default on its single USB-C port
	 * with demand-driven sticky host mode (ROLE=demand, LINK_GADGET) */
	f = fopen("plastron/buildroot/board/g350/rootfs-overlay/etc/default/usbrole", "r");
	CHECK(f != NULL, "the G350's /etc/default/usbrole is there");
	if (f) {
		got = fread(text, 1, sizeof text - 1, f);
		fclose(f);
		text[got] = '\0';
		CHECK(ur_fixed_role(text) && !strcmp(ur_fixed_role(text), "demand"), "the G350's port is ROLE=demand");
		CHECK(got < sizeof text - 1, "the G350's file fits usbrole's room for it");
		CHECK(ur_default(text, "SUPPLY", out, sizeof out) && !strcmp(out, "dc-charger"),
		      "the G350's SUPPLY is dc-charger: '%s'", out);
		CHECK(ur_default(text, "LINK_GADGET", out, sizeof out) &&
		      !strcmp(out, "/sys/kernel/config/usb_gadget/px2"),
		      "the G350's LINK_GADGET is px2: '%s'", out);
		CHECK(!ur_default(text, "VBUS_YIELD", out, sizeof out),
		      "the G350's ROLE=demand needs no VBUS_YIELD");
		CHECK(ur_default(text, "FACTS_REGULATORS", out, sizeof out) && !strcmp(out, "usb_midu otg_switch LDO_REG9"),
		      "the G350's facts name its port's regulators: '%s'", out);
		CHECK(ur_default(text, "FACTS_PX30_USB2PHY", out, sizeof out) && !strcmp(out, "0xff2c0000"),
		      "the G350's facts name its USB2 PHY's GRF: '%s'", out);
		CHECK(ur_default(text, "FACTS_DWC2", out, sizeof out) && !strcmp(out, "0xff300000"),
		      "the G350's facts name its DWC2 controller: '%s'", out);
		CHECK(!ur_default(text, "FED_GADGET", out, sizeof out) && !ur_default(text, "FED_INPUT_UA", out, sizeof out),
		      "the G350's usbrole defaults name a fed gadget or cap");
	}
	ur_uevent_line("POWER_SUPPLY_NAME=rk817-charger\nPOWER_SUPPLY_TYPE=USB\nPOWER_SUPPLY_ONLINE=1\n"
	               "POWER_SUPPLY_VOLTAGE_NOW=5012000\nPOWER_SUPPLY_USB_TYPE=[SDP] DCP\n", out, sizeof out);
	CHECK(!strcmp(out, "NAME=rk817-charger TYPE=USB ONLINE=1 USB_TYPE=[SDP] DCP"),
	      "a charger's uevent one line, its moving voltage left out: '%s'", out);
	ur_uevent_line("POWER_SUPPLY_STATUS=Charging\nPOWER_SUPPLY_CAPACITY=63\nPOWER_SUPPLY_TEMP=250\n"
	               "POWER_SUPPLY_CURRENT_NOW=-120000\nPOWER_SUPPLY_CHARGE_FULL=3380000\n", out, sizeof out);
	CHECK(!strcmp(out, "STATUS=Charging"), "a battery's line its status alone: '%s'", out);
	ur_uevent_line("POWER_SUPPLY_NAME=abcdefghijklmnopqrstuvwxyz\n", out, 10);
	CHECK(strlen(out) == 9 && !strncmp(out, "NAME=abcd", 9), "cut to its room, ended: '%s'", out);
	ur_uevent_line("", out, sizeof out);
	CHECK(out[0] == '\0', "nothing is an empty line");
}

/* The R36S's controller as test.3 logged it (2026-11-28): the driver's
 * override holding the B session, the device role forced, the pull-up on,
 * suspended with D+ high; and the same registers a second later with the
 * mode mismatch a debugfs read of HPRT0 raises, and a frame number moved,
 * the same line. VUSB in words. */
static void r36s_facts(void)
{
	static const char *const t3 =
		"GOTGCTL = 0x000980dc\nGOTGINT = 0x00000000\nGUSBCFG = 0x4000140f\n"
		"GINTSTS = 0x04008020\nDCTL = 0x00000000\nDSTS = 0x00400003\nHPRT0 = 0x00000400\n";
	static const char *const t3b =
		"GOTGCTL = 0x000980dc\nGUSBCFG = 0x4000140f\nGINTSTS = 0x04008022\n"
		"DCTL = 0x00000000\nDSTS = 0x0047f103\nHPRT0 = 0x00000400\n";
	char a[700], b[700];

	ur_dwc2_line(t3, a, sizeof a);
	CHECK(!strcmp(a, "device mode; B session 1 (the driver's override, 1), A session 0, ID B; "
	                 "forced device; pull-up on; device side suspended 1, speed full; "
	                 "host port power 0, connected 0, enabled 0"),
	      "test.3's registers in words: '%s'", a);
	ur_dwc2_lines(t3, b, sizeof b);
	CHECK(!strcmp(b, "device side D+ 1 D- 0; host port D+ 1 D- 0"), "and their lines apart: '%s'", b);
	ur_dwc2_line(t3b, b, sizeof b);
	CHECK(!strcmp(a, b), "a mode mismatch and a frame number are no change: '%s' / '%s'", a, b);
	ur_dwc2_line("GOTGCTL = 0x000c0000\nGINTSTS = 0x00000001\nGUSBCFG = 0x2000140f\n"
	             "DCTL = 0x00000002\nHPRT0 = 0x00001005\n", a, sizeof a);
	CHECK(!strcmp(a, "host mode; B session 1, A session 1, ID A; forced host; pull-up off; "
	                 "host port power 1, connected 1, enabled 1, suspended 0, speed high"),
	      "a host with a device on its port, no override: '%s'", a);
	/* what usbrole's dwc2_line reads now: the mode's own registers alone */
	ur_dwc2_line("GOTGCTL = 0x000d0000\nGUSBCFG = 0x2000140f\nGINTSTS = 0x04000021\n"
	             "HPRT0 = 0x00001000\n", a, sizeof a);
	CHECK(!strcmp(a, "host mode; B session 1, A session 1, ID B; forced host; "
	                 "host port power 1, connected 0, enabled 0"),
	      "a host's own registers, no device side: '%s'", a);
	ur_dwc2_line("GOTGCTL = 0x000980dc\nGUSBCFG = 0x4000140f\nGINTSTS = 0x04008020\n"
	             "DCTL = 0x00000002\nDSTS = 0x00400003\n", a, sizeof a);
	CHECK(!strcmp(a, "device mode; B session 1 (the driver's override, 1), A session 0, ID B; "
	                 "forced device; pull-up off; device side suspended 1, speed full"),
	      "a device's own registers, no host port: '%s'", a);
	/* A tester's R36S-V22 with a computer on the cable (2026-12-10): the
	 * same session, its D+ moving with the traffic, made a block each time.
	 * The lines are a sample, not a fact: the facts read the same */
	ur_dwc2_line("GOTGCTL = 0x000980dc\nGUSBCFG = 0x4000140f\nGINTSTS = 0x04008020\n"
	             "DCTL = 0x00000000\nDSTS = 0x00400000\n", a, sizeof a);
	ur_dwc2_line("GOTGCTL = 0x000980dc\nGUSBCFG = 0x4000140f\nGINTSTS = 0x04008020\n"
	             "DCTL = 0x00000000\nDSTS = 0x00000000\n", b, sizeof b);
	CHECK(!strcmp(a, b), "a device's D+ moving is no change: '%s' / '%s'", a, b);
	ur_dwc2_line("GOTGCTL = 0x000d0000\nGUSBCFG = 0x2000140f\nGINTSTS = 0x04000021\n"
	             "HPRT0 = 0x00001405\n", a, sizeof a);
	ur_dwc2_line("GOTGCTL = 0x000d0000\nGUSBCFG = 0x2000140f\nGINTSTS = 0x04000021\n"
	             "HPRT0 = 0x00001005\n", b, sizeof b);
	CHECK(!strcmp(a, b), "nor a host port's, a stick on it: '%s' / '%s'", a, b);
	ur_dwc2_lines("HPRT0 = 0x00001405\n", a, sizeof a);
	CHECK(!strcmp(a, "host port D+ 1 D- 0"), "its lines, apart: '%s'", a);
	/* A device on a host port: whether the port is suspended (then no
	 * start-of-frames, and no high-speed disconnect for the PHY to see),
	 * the speed it took, an over-current */
	ur_dwc2_line("GINTSTS = 0x04000021\nHPRT0 = 0x00021085\n", a, sizeof a);
	CHECK(!strcmp(a, "host mode; host port power 1, connected 1, enabled 1, suspended 1, speed full"),
	      "a full-speed device, its port suspended: '%s'", a);
	ur_dwc2_line("GINTSTS = 0x04000021\nHPRT0 = 0x00001015\n", a, sizeof a);
	CHECK(!strcmp(a, "host mode; host port power 1, connected 1, enabled 1, suspended 0, speed high, "
	                 "over-current"), "an over-current: '%s'", a);
	ur_dwc2_line("GINTSTS = 0x04000021\nHPRT0 = 0x00001010\n", a, sizeof a);
	CHECK(!strcmp(a, "host mode; host port power 1, connected 0, enabled 0, over-current"),
	      "an over-current, nothing on the port: '%s'", a);
	/* and the frame timer, read twice: moving while the port sends
	 * start-of-frames, standing while it sends none; a sample, never a fact */
	ur_dwc2_lines("HPRT0 = 0x00001005\nHFNUM = 0x0e5c2a41\nHFNUM2 = 0x0e3f2a41\n", a, sizeof a);
	CHECK(!strcmp(a, "host port D+ 0 D- 0, frame timer running"), "its frame timer running: '%s'", a);
	ur_dwc2_lines("HPRT0 = 0x00001085\nHFNUM = 0x07123fff\nHFNUM2 = 0x07123fff\n", a, sizeof a);
	CHECK(!strcmp(a, "host port D+ 0 D- 0, frame timer standing"), "its frame timer standing: '%s'", a);
	ur_dwc2_line("GINTSTS = 0x04000021\nHPRT0 = 0x00001005\nHFNUM = 0x0e5c2a41\n", a, sizeof a);
	ur_dwc2_line("GINTSTS = 0x04000021\nHPRT0 = 0x00001005\nHFNUM = 0x01002a42\n", b, sizeof b);
	CHECK(!strcmp(a, b), "the frame number moving is no change: '%s' / '%s'", a, b);
	ur_dwc2_lines("HPRT0 = 0x00001005\nHFNUM = 0x0e5c2a41\n", a, sizeof a);
	CHECK(!strcmp(a, "host port D+ 0 D- 0"), "one reading of it says nothing of it: '%s'", a);
	ur_dwc2_lines("", a, sizeof a);
	CHECK(!strcmp(a, "-"), "no lines read: '%s'", a);
	/* and a block only for a change: the same facts never again */
	CHECK(ur_facts_head(0, "role: host\n", "") &&
	      strstr(ur_facts_head(0, "role: host\n", ""), "at the start"), "the first block");
	CHECK(ur_facts_head(1, "role: device\n", "role: host\n") &&
	      strstr(ur_facts_head(1, "role: device\n", "role: host\n"), "changed"), "a fact changed");
	CHECK(ur_facts_head(1, "role: host\n", "role: host\n") == NULL,
	      "the same facts, a second after a plug or not: no block");
	ur_dwc2_line("", a, sizeof a);
	CHECK(!strcmp(a, "-"), "no registers: '%s'", a);
	ur_dwc2_line(t3, a, 20);
	CHECK(strlen(a) == 19, "cut to its room, ended: '%s'", a);
	CHECK(!strcmp(ur_vbus_words(0), "0 V") && !strcmp(ur_vbus_words(20000), "0 V") &&
	      !strcmp(ur_vbus_words(3000000), "some, under 4 V") &&
	      !strcmp(ur_vbus_words(5007000), "5 V") && !strcmp(ur_vbus_words(-1), "-"),
	      "VUSB in words");
}

/* A port that is a host for good (ROLE=host) and the launcher's hold
 * (/run/usbrole/device): a device only while File Transfer holds it, and
 * after while a computer's session is on the cable; a host again when it
 * ends, and when the launcher that held it is gone (its request's process
 * dead: usbrole drops the request, so asked is 0, the restart path). The
 * 5 V off before the device role is the controller driver's own order on
 * the role write (dwc2_conn_id_status_change); usbrole writes the role and
 * nothing else. */
static void host_for_good(void)
{
	const char *why = NULL;

	/* boot and normal use: host, whatever the gadget controller says */
	CHECK(!strcmp(ur_fixed_want("host", 0, "host", "not attached", &why), "host") && why,
	      "the boot's port a host");
	CHECK(!strcmp(ur_fixed_want("host", 0, "host", "configured", NULL), "host"),
	      "a host with no hold stays a host, even with a stale controller state");
	/* File Transfer opens: held, a device; the computer takes the gadget */
	CHECK(!strcmp(ur_fixed_want("host", 1, "host", "not attached", NULL), "device"),
	      "File Transfer's hold made no device");
	CHECK(!strcmp(ur_fixed_want("host", 1, "device", "configured", NULL), "device"),
	      "a held port with a computer left device");
	/* File Transfer closes with the computer's cable in: a device until the
	 * session ends, so the port never feeds the computer's own 5 V */
	CHECK(!strcmp(ur_fixed_want("host", 0, "device", "configured", &why), "device") &&
	      strstr(why, "session"), "let go with a computer on the cable: host at once");
	CHECK(!strcmp(ur_fixed_want("host", 0, "device", "addressed", NULL), "device") &&
	      !strcmp(ur_fixed_want("host", 0, "device", "default", NULL), "device"),
	      "a computer's reset or address after the hold: host at once");
	/* the cable out (the bus idle) or nothing came: host again */
	CHECK(!strcmp(ur_fixed_want("host", 0, "device", "suspended", NULL), "host"),
	      "the cable out, still a device");
	CHECK(!strcmp(ur_fixed_want("host", 0, "device", "not attached", NULL), "host"),
	      "nobody came, still a device");
	CHECK(!strcmp(ur_fixed_want("host", 0, "device", "", NULL), "host"),
	      "an unreadable controller, still a device");
	/* ROLE=device stays a device, held or not */
	CHECK(!strcmp(ur_fixed_want("device", 0, "device", "not attached", NULL), "device") &&
	      !strcmp(ur_fixed_want("device", 1, "host", "configured", NULL), "device"),
	      "ROLE=device moved");
	/* VBUS_YIELD=1 (ur_fixed_vbus_want): a single-port ROLE=host board yields
	 * to device while incoming external power is present or unreadable, and
	 * returns to host once power is gone and no session remains */
	CHECK(!strcmp(ur_fixed_vbus_want("host", 0, 0, "none", "not attached", &why), "host") && why,
	      "vbus_yield: boot unplugged not host");
	CHECK(!strcmp(ur_fixed_vbus_want("host", 0, 1, "none", "not attached", &why), "device") &&
	      strstr(why, "power coming in"), "vbus_yield: boot with charger/PC went host");
	CHECK(!strcmp(ur_fixed_vbus_want("host", 0, 1, "host", "not attached", &why), "device") &&
	      strstr(why, "power coming in"), "vbus_yield: charger plugged in while host did not yield");
	CHECK(!strcmp(ur_fixed_vbus_want("host", 0, -1, "host", "not attached", &why), "device") &&
	      strstr(why, "failed"), "vbus_yield: unreadable power went host");
	CHECK(!strcmp(ur_fixed_vbus_want("host", 0, 1, "device", "not attached", NULL), "device"),
	      "vbus_yield: File Transfer closed with cable still plugged in went host");
	CHECK(!strcmp(ur_fixed_vbus_want("host", 0, 0, "device", "not attached", NULL), "host"),
	      "vbus_yield: cable unplugged did not return to host");
	CHECK(!strcmp(ur_fixed_vbus_want("host", 1, 0, "host", "not attached", &why), "device") &&
	      strstr(why, "launcher"), "vbus_yield: File Transfer hold while unplugged did not make device");
	CHECK(!strcmp(ur_fixed_vbus_want("host", 1, 1, "device", "configured", NULL), "device"),
	      "vbus_yield: File Transfer held with cable in left device");
	/* Cable unplugged while held (or after let-go) with a stale session on
	 * dwc2: drop B-session ("none") so dwc2 resets out of High-Speed mode to
	 * "not attached", then return to "device" (if held) or "host" (if not) */
	CHECK(!strcmp(ur_fixed_vbus_want("host", 1, 0, "device", "configured", &why), "none") &&
	      strstr(why, "B-session"), "vbus_yield: unplug while held with session did not drop B-session");
	CHECK(!strcmp(ur_fixed_vbus_want("host", 1, 0, "none", "configured", NULL), "none"),
	      "vbus_yield: returned to device before controller finished dropping session");
	CHECK(!strcmp(ur_fixed_vbus_want("host", 1, 0, "none", "not attached", NULL), "device"),
	      "vbus_yield: did not return to device once session cleared while held");
	CHECK(!strcmp(ur_fixed_vbus_want("host", 0, 0, "device", "configured", NULL), "none"),
	      "vbus_yield: unplug with stale session and no hold did not drop B-session");
	CHECK(!strcmp(ur_fixed_vbus_want("host", 0, 0, "none", "not attached", NULL), "host"),
	      "vbus_yield: did not return to host once session cleared with no hold");
	CHECK(!strcmp(ur_fixed_vbus_want("device", 0, 0, "device", "not attached", NULL), "device"),
	      "vbus_yield: ROLE=device moved with vbus 0");
	/* Apple Macs on the host bus (ur_is_computer): match every Mac model,
	 * never an iPhone/iPad or Apple USB-C audio/video adapter */
	CHECK(ur_is_computer("05ac", "Mac"), "Mac not seen as computer");
	CHECK(ur_is_computer("05ac\n", "MacBook Pro\n"), "MacBook Pro not seen as computer");
	CHECK(ur_is_computer("05ac", "MacBook Air"), "MacBook Air not seen as computer");
	CHECK(ur_is_computer("05ac", "Mac mini"), "Mac mini not seen as computer");
	CHECK(ur_is_computer("05ac", "Mac Studio"), "Mac Studio not seen as computer");
	CHECK(ur_is_computer("05ac", "Mac Pro"), "Mac Pro not seen as computer");
	CHECK(ur_is_computer("05ac", "iMac"), "iMac not seen as computer");
	CHECK(!ur_is_computer("05ac", "iPhone"), "iPhone taken for a computer");
	CHECK(!ur_is_computer("05ac", "iPad"), "iPad taken for a computer");
	CHECK(!ur_is_computer("05ac", "USB-C to 3.5mm Headphone Jack Adapter"),
	      "Apple USB-C DAC taken for a computer");
	CHECK(!ur_is_computer("0bda", "MacBook Pro"), "non-Apple vendor taken for a Mac");
	CHECK(!ur_is_computer("05ac", "") && !ur_is_computer("05ac", NULL) && !ur_is_computer(NULL, "Mac"),
	      "empty/NULL taken for a computer");
	/* the request's text: the process id, or none */
	CHECK(ur_request_pid("145\n") == 145 && ur_request_pid("145") == 145, "a process id not read");
	CHECK(!ur_request_pid("") && !ur_request_pid("abc") && !ur_request_pid("-3\n") &&
	      !ur_request_pid("12x") && !ur_request_pid(NULL), "a junk request read as a process id");
	/* the restart path: a request whose launcher lives holds the port; one
	 * whose launcher is gone (a crash, a restart) does not, so the port is
	 * a host again */
	{
		char text[32];
		pid_t child = fork();

		snprintf(text, sizeof text, "%ld\n", (long)getpid());
		CHECK(ur_request_held(text), "a living launcher's hold not held");
		if (child == 0) _exit(0);
		if (child > 0) {
			waitpid(child, NULL, 0);
			snprintf(text, sizeof text, "%ld\n", (long)child);
			CHECK(!ur_request_held(text), "a gone launcher's hold still held");
			CHECK(!strcmp(ur_fixed_want("host", ur_request_held(text), "device", "suspended", NULL), "host"),
			      "after a crash the port did not come back to host");
		}
		CHECK(!ur_request_held("junk"), "a junk request held the port");
	}
}

/* The R36S's diagnostics for test.6 (its etc/default/usbrole names them):
 * the regulators the OTG port's 5 V comes through, and its PHY's OTG port as
 * the PHY's registers say it, which no driver reads while the device tree
 * leaves that port disabled */
static void diag_facts(void)
{
	const char *def = "# a comment\nROLE=host\nFACTS_REGULATORS=\"otg_switch usb_midu\"\n"
	                  "FACTS_PX30_USB2PHY=0xff2c0000\nEMPTY=\n";
	char v[64], a[300], b[300];

	CHECK(ur_default(def, "FACTS_REGULATORS", v, sizeof v) && !strcmp(v, "otg_switch usb_midu"),
	      "a quoted value: '%s'", v);
	CHECK(ur_default(def, "FACTS_PX30_USB2PHY", v, sizeof v) && !strcmp(v, "0xff2c0000"),
	      "a plain value: '%s'", v);
	CHECK(!ur_default(def, "EMPTY", v, sizeof v) && !v[0], "an empty value is none");
	CHECK(!ur_default(def, "FACTS", v, sizeof v) && !ur_default(def, "ROLE=host", v, sizeof v),
	      "a key's start or a whole line is no key");
	CHECK(ur_default("K='x y'", "K", v, sizeof v) && !strcmp(v, "x y"), "single quotes: '%s'", v);
	CHECK(ur_default(def, "FACTS_REGULATORS", v, 6) && !strcmp(v, "otg_s"), "cut to its room: '%s'", v);

	ur_regulator_line("enabled", "5000000", "1", a, sizeof a);
	CHECK(!strcmp(a, "enabled, 5000000 uV, 1 user"), "a regulator in words: '%s'", a);
	ur_regulator_line("disabled", NULL, "0", a, sizeof a);
	CHECK(!strcmp(a, "disabled, 0 users"), "a switch, no voltage: '%s'", a);
	ur_regulator_line(NULL, NULL, NULL, a, sizeof a);
	CHECK(!strcmp(a, "-"), "nothing read: '%s'", a);

	ur_usb2phy_line(0x240, 0, a, sizeof a);
	CHECK(!strcmp(a, "ID high (B), B-valid 1, A-valid 0, host disconnect 0; "
	                 "control 0x0000 (the controller's own)"), "a B device with 5 V on: '%s'", a);
	ur_usb2phy_line(0x410, 0xffff01d1, a, sizeof a);
	CHECK(!strcmp(a, "ID grounded (A), B-valid 0, A-valid 1, host disconnect 0; "
	                 "control 0x01d1 (suspended by the PHY's driver)"), "an A device, suspended: '%s'", a);
	/* the tester's V22, its status read 0x00080819 and 0x00080008 a second
	 * apart with nothing changed but the bus's traffic */
	ur_usb2phy_line(0x00080819, 0x0452, a, sizeof a);
	ur_usb2phy_line(0x00080008, 0x0452, b, sizeof b);
	CHECK(!strcmp(a, b), "the PHY's lines moving is no change: '%s' / '%s'", a, b);
	/* My R36S-V21 (1.1.2-rc.3, 2026-12-17), a Realtek adapter (0bda:8179) on
	 * the OTG port as a host: 0x00080008 with it in, 0x00080888 once the
	 * kernel had seen it pulled (an earlier start). And pulled in a later
	 * start with no "USB disconnect" after it: 0x00080008 still, 11 to 43 s
	 * on, the PHY seeing a high-speed device's terminations on lines that had
	 * none. The bit says which, and its change is a fact */
	ur_usb2phy_line(0x00080008, 0x0452, a, sizeof a);
	CHECK(!strcmp(a, "ID grounded (A), B-valid 0, A-valid 0, host disconnect 0; control 0x0452"),
	      "a high-speed device on the port as the PHY sees it: '%s'", a);
	ur_usb2phy_line(0x00080888, 0x0452, b, sizeof b);
	CHECK(!strcmp(b, "ID grounded (A), B-valid 0, A-valid 0, host disconnect 1; control 0x0452"),
	      "and none: '%s'", b);
	CHECK(strcmp(a, b), "a device gone is a change of the facts: '%s' / '%s'", a, b);
	ur_usb2phy_lines(0x00080819, a, sizeof a);
	CHECK(!strcmp(a, "D+ 1 D- 0 (status 0x00080819)"), "its lines and status, apart: '%s'", a);
	ur_usb2phy_lines(-1, a, sizeof a);
	CHECK(!strcmp(a, "status unread"), "unread: '%s'", a);
	ur_usb2phy_line(-1, 0x12, a, sizeof a);
	CHECK(!strcmp(a, "status unread; control 0x0012"), "unread status, other control: '%s'", a);
	ur_usb2phy_line(0x240, -1, a, 20);
	CHECK(strlen(a) == 19, "cut to its room, ended: '%s'", a);
}

/* ---- a handheld fed by another one's port (rule.h, ur_fed_*) ------------ */

static char *slurp(const char *path)
{
	static char text[8192];
	FILE *f = fopen(path, "r");
	size_t got;

	if (!f) return NULL;
	got = fread(text, 1, sizeof text - 1, f);
	fclose(f);
	text[got] = '\0';
	return text;
}

/* The fed one's readings as a Pixel 2 fed by another one's port gives them,
 * each event of a cable in order: power first (rk817-charger online), the
 * PHY's detection a few hundred ms later (SDP), the other end's pick of the
 * configuration after the gadget is bound, then the cable out. The gadget is
 * bound once a power-in, the input capped once a cable and never for a
 * computer's configuration. */
static void fed_guest(void)
{
	ur_fed f;
	int binds = 0, caps = 0;

	memset(&f, 0, sizeof f);
	binds += ur_fed_power(&f, 0, 0);                 /* booted with nothing in */
	binds += ur_fed_power(&f, 1, 0);                 /* the cable: power first */
	CHECK(binds == 0, "bound before the PHY saw a data port");
	binds += ur_fed_power(&f, 1, 1);                 /* SDP */
	CHECK(binds == 1, "not bound when power came in from a data port");
	binds += ur_fed_power(&f, 1, 1);                 /* more events, the same reading */
	binds += ur_fed_power(&f, -1, 0);                /* a failed reading changes nothing */
	binds += ur_fed_power(&f, 1, 1);
	CHECK(binds == 1, "bound %d times for one power-in", binds);
	caps += ur_fed_cap(&f, 1, -1);                   /* no gadget yet / no attribute */
	caps += ur_fed_cap(&f, 1, 0);                    /* bound, not configured */
	caps += ur_fed_cap(&f, 1, 1);                    /* the kernel's own first choice */
	CHECK(caps == 0, "capped before the other end picked UR_FED_CONFIG");
	caps += ur_fed_cap(&f, 1, UR_FED_CONFIG);        /* the feeding handheld's pick */
	CHECK(caps == 1, "not capped once fed by a handheld");
	caps += ur_fed_cap(&f, 1, UR_FED_CONFIG);        /* every later look */
	caps += ur_fed_cap(&f, -1, UR_FED_CONFIG);
	CHECK(caps == 1, "capped %d times for one cable", caps);
	ur_fed_power(&f, 0, 0);                          /* the cable out */
	CHECK(!f.capped, "a cable out kept its cap's mark");
	caps += ur_fed_cap(&f, 0, UR_FED_CONFIG);        /* no power: nothing to cap */
	CHECK(caps == 1, "capped with no power in");
	binds += ur_fed_power(&f, 1, 0);
	binds += ur_fed_power(&f, 1, 1);                 /* the next cable */
	caps += ur_fed_cap(&f, 1, UR_FED_CONFIG);
	CHECK(binds == 2 && caps == 2, "the next cable: bound %d, capped %d (want 2, 2)", binds, caps);
}

/* A computer's port (SDP, or CDP), a charger (DCP), a start with the cable in */
static void fed_computer_charger(void)
{
	ur_fed f;
	int binds = 0, caps = 0;

	memset(&f, 0, sizeof f);
	binds += ur_fed_power(&f, 1, 1);                 /* a start with a Mac on the cable */
	CHECK(binds == 1, "a start with a computer's power in did not bind");
	for (int i = 0; i < 20; i++)                     /* the Mac takes configuration 1 */
		caps += ur_fed_cap(&f, 1, i % 3 == 0 ? 0 : 1);
	CHECK(caps == 0, "a computer's configuration capped the input");
	ur_fed_power(&f, 0, 0);
	memset(&f, 0, sizeof f);
	binds = 0;
	binds += ur_fed_power(&f, 1, 0);                 /* a wall charger: DCP, no data */
	binds += ur_fed_power(&f, 1, 0);
	CHECK(binds == 0, "a charger's power bound the gadget");
	binds += ur_fed_power(&f, 0, 0);
	binds += ur_fed_power(&f, 1, 1);                 /* a powered hub's port: CDP */
	CHECK(binds == 1, "a CDP port did not bind");
	binds += ur_fed_power(&f, 0, 0);                 /* a quick replug */
	binds += ur_fed_power(&f, 1, 1);
	CHECK(binds == 2, "a quick replug did not bind again");
}

/* fed= for the launcher's Computer Connected (src/usbpower.h) */
static void fed_word(void)
{
	CHECK(!strcmp(ur_fed_word(0, 1, UR_FED_CONFIG), "-"), "a board with no gadget followed told the launcher");
	CHECK(!strcmp(ur_fed_word(0, 0, -1), "-"), "a board with no gadget (the R36S) told the launcher");
	CHECK(!strcmp(ur_fed_word(1, 0, -1), "no") && !strcmp(ur_fed_word(1, 0, 1), "no") &&
	      !strcmp(ur_fed_word(1, 0, UR_FED_CONFIG), "no"),
	      "no power from a data port (out, a charger, a host port) not \"no\"");
	CHECK(!strcmp(ur_fed_word(1, 1, -1), "wait"), "a data port's power, the gadget not bound yet, not \"wait\"");
	CHECK(!strcmp(ur_fed_word(1, 1, 0), "wait"), "a data port's power, not configured yet, not \"wait\"");
	CHECK(!strcmp(ur_fed_word(1, 1, UR_FED_CONFIG), "handheld"), "UR_FED_CONFIG not \"handheld\"");
	CHECK(!strcmp(ur_fed_word(1, 1, 1), "computer"), "a computer's configuration not \"computer\"");
	CHECK(!strcmp(ur_fed_word(1, 1, 3), "computer"), "another configuration than UR_FED_CONFIG not \"computer\"");
}

/* The two ends of the Link Cable together, as an R36S's log has a Pixel
 * 2 met over its port (2026-12-02: "Product: GKD Pixel 2", 0.185 s after
 * "new high-speed USB device"): the fed one's power, its detection, its
 * bind, the feeding one's kernel setting UR_FED_CONFIG at its first
 * SET_CONFIGURATION (9-px2-usbfed-3), the fed one's cap, and fed= at each
 * step: never "computer", so Computer Connected is never asked. Then a
 * computer's plug, which reads "computer" only once configured. Then the
 * boards' own files: the Pixel 2's names its gadget and the stock 450 mA,
 * the R36S's (its charger on the DC side) names neither. */
static void fed_link_cable(void)
{
	ur_fed guest;
	char out[256], *t, gadget[256] = "", said[128] = "";
	int bound = 0, conf = -1, capped = 0;

#define SAY() snprintf(said + strlen(said), sizeof said - strlen(said), " %s", \
	               ur_fed_word(1, guest.data_was, conf))
	memset(&guest, 0, sizeof guest);
	/* 0 ms the feeding port's 5 V; ~300 ms the PHY's SDP */
	ur_fed_power(&guest, 1, 0);
	SAY();
	if (ur_fed_power(&guest, 1, 1)) bound = 1;
	SAY();                                           /* the child still binding */
	if (bound) conf = 0;                             /* bound, the host enumerating */
	SAY();
	capped += ur_fed_cap(&guest, 1, conf);
	if (bound) conf = UR_FED_CONFIG;                 /* the host's first SET_CONFIGURATION */
	SAY();
	capped += ur_fed_cap(&guest, 1, conf);
	CHECK(bound && conf == UR_FED_CONFIG && capped == 1,
	      "the Link Cable's two ends: bound %d, configuration %d, capped %d", bound, conf, capped);
	CHECK(!strcmp(said, " no wait wait handheld"), "the Link Cable's fed= went%s (want no wait wait handheld)",
	      said);
	ur_fed_power(&guest, 0, 0);                      /* the cable out */
	conf = -1;
	said[0] = '\0';
	SAY();
	ur_fed_power(&guest, 1, 1);                      /* a Mac's port */
	conf = 0;
	SAY();
	conf = 1;
	SAY();
	CHECK(!strcmp(said, " no wait computer"), "a computer's fed= went%s (want no wait computer)", said);
#undef SAY

	t = slurp("plastron/buildroot/board/px2/rootfs-overlay/etc/init.d/S40usbgadget");
	CHECK(t != NULL, "board/px2's S40usbgadget is there (run from the repository's top)");
	if (t && strstr(t, "\nGADGET=")) {
		const char *g = strstr(t, "\nGADGET=") + 8;
		size_t n = strcspn(g, "\n");

		snprintf(gadget, sizeof gadget, "%.*s", (int)n, g);
	}
	t = slurp("plastron/buildroot/board/px2/rootfs-overlay/etc/default/usbrole");
	CHECK(t != NULL, "the Pixel 2's /etc/default/usbrole is there");
	if (t) {
		CHECK(!ur_fixed_role(t), "the Pixel 2's port has a role for good: it follows its pin");
		CHECK(ur_default(t, "FED_GADGET", out, sizeof out) && gadget[0] && !strcmp(out, gadget),
		      "the Pixel 2's FED_GADGET '%s' is not S40usbgadget's gadget '%s'", out, gadget);
		CHECK(ur_default(t, "FED_INPUT_UA", out, sizeof out) && !strcmp(out, "450000"),
		      "the Pixel 2's cap is not the stock 450 mA: '%s'", out);
	}
	t = slurp("plastron/buildroot/board/r36s/rootfs-overlay/etc/default/usbrole");
	CHECK(t && !ur_default(t, "FED_GADGET", out, sizeof out) && !ur_default(t, "FED_INPUT_UA", out, sizeof out),
	      "the R36S's usbrole defaults name a fed gadget or cap: its port is a host by default, its charger on the DC side");
}

/* ---- the otg manager's port (rule.h, ur_otg_*: the A133's) -------------- */

/* A reading of the A133's port: the USB supply's scope (NULL unreadable)
 * and its online */
typedef struct { unsigned at; const char *scope; int online; } cc_step;

/* The rule run on readings as usbrole makes them from the scope and online
 * (ur_otg_sense), with run()'s safety check at each host: the pin, no power
 * in, no detection, no computer, the answer for that plug */
static int run_cc(const char *what, const cc_step *cs, int n, unsigned end, int grant_all, int auto_mode,
                  unsigned *asked_at)
{
	step st[16];

	for (int i = 0; i < n && i < 16; i++) {
		memset(&st[i], 0, sizeof st[i]);
		st[i].at = cs[i].at;
		ur_otg_sense(cs[i].scope, cs[i].online, &st[i].in);
	}
	return run(what, st, n, end, grant_all, auto_mode, asked_at);
}

/* The scope and the power as the rule's pin and power: a sink on CC wants
 * power, a source on CC is power coming in before its 5 V is up, and a
 * reading that failed is never a plug nor no power */
static void otg_sense(void)
{
	static const struct { const char *scope; int online, pin, vbus; } t[] = {
		{ "System",  0,  1,  0 },   /* a sink there, nothing coming in: wants power */
		{ "System",  1,  1,  1 },   /* a sink that feeds the port anyway */
		{ "System", -1,  1, -1 },
		{ "Device",  0,  0,  1 },   /* a source there, its 5 V not up yet */
		{ "Device",  1,  0,  1 },
		{ "Device", -1,  0,  1 },
		{ "Unknown", 0,  0,  0 },   /* nothing, or no Type-C logic (the Smart Pro) */
		{ "Unknown", 1,  0,  1 },
		{ "Unknown", -1, 0, -1 },
		{ NULL,      0, -1,  0 },   /* unreadable */
		{ NULL,      1, -1,  1 },
		{ "",        0,  0,  0 },
	};
	ur_sense in;

	for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++) {
		memset(&in, 0, sizeof in);
		ur_otg_sense(t[i].scope, t[i].online, &in);
		CHECK(in.pin == t[i].pin && in.vbus == t[i].vbus, "scope %s online %d: pin %d power %d (want %d %d)",
		      t[i].scope ? t[i].scope : "(unread)", t[i].online, in.pin, in.vbus, t[i].pin, t[i].vbus);
	}
}

/* otg_role's words both ways: written only to change the role, never a
 * device over the manager's own start ("null") */
static void otg_role(void)
{
	static const struct { const char *now, *want, *write; } t[] = {
		{ "usb_device", "host",   "usb_host" },
		{ "null",       "host",   "usb_host" },
		{ "usb_host",   "host",   NULL },
		{ "usb_host",   "device", "usb_device" },
		{ "usb_device", "device", NULL },
		{ "null",       "device", NULL },   /* the manager's start makes it a device */
		{ "",           "device", NULL },
		{ NULL,         "device", NULL },
		{ "usb_device", NULL,     NULL },
	};

	CHECK(!strcmp(ur_otg_role("usb_host"), "host") && !strcmp(ur_otg_role("usb_device"), "device") &&
	      !strcmp(ur_otg_role("null"), "none") && !strcmp(ur_otg_role(NULL), "none") &&
	      !strcmp(ur_otg_role("usb_hostx"), "none"), "otg_role's words read wrong");
	for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++) {
		const char *w = ur_otg_write(t[i].now, t[i].want);

		CHECK(t[i].write ? w && !strcmp(w, t[i].write) : !w, "otg_role %s, wanted %s: wrote %s (want %s)",
		      t[i].now ? t[i].now : "(unread)", t[i].want ? t[i].want : "(none)", w ? w : "nothing",
		      t[i].write ? t[i].write : "nothing");
	}
}

/* Plugs on the A133's port, as the PMIC's Type-C logic reads them */
static void otg_plugs(void)
{
	/* An OTG adapter with a pad: a sink on CC, nothing coming in; asked
	 * about, powered on the answer; the adapter out ends it */
	static const cc_step adapter[] = {
		{ 0, "Unknown", 0 }, { 5000, "System", 0 }, { 12000, "Unknown", 0 },
	};
	/* Two handhelds on a USB-C cable: this one's CC took the source. Once a
	 * host, its own 5 V reads as power in, which is the port's own */
	static const cc_step gives[] = {
		{ 0, "Unknown", 0 }, { 5000, "System", 0 }, { 5300, "System", 1 }, { 20000, "Unknown", 0 },
	};
	/* ...and the other one, whose CC took the sink: a source on CC before
	 * the 5 V comes, then the 5 V; never asked, never a host */
	static const cc_step takes[] = {
		{ 0, "Unknown", 0 }, { 5000, "Device", 0 }, { 5400, "Device", 1 }, { 20000, "Unknown", 0 },
	};
	/* A charger, a computer: the same as the other handheld */
	static const cc_step charger[] = {
		{ 0, "Device", 0 }, { 150, "Device", 1 }, { 9000, "Unknown", 0 }, { 9500, "Device", 1 },
	};
	/* An adapter that shows a sink and feeds the port anyway (a charging
	 * OTG adapter with its charger in): power in, never a host */
	static const cc_step feeds[] = { { 0, "System", 1 } };
	/* The Smart Pro: its Type-C logic off, the scope always Unknown, whatever
	 * is on the cable */
	static const cc_step smartpro[] = {
		{ 0, "Unknown", 0 }, { 4000, "Unknown", 1 }, { 9000, "Unknown", 0 },
	};
	/* Readings that fail: an unreadable scope, an unreadable power with a
	 * sink on CC */
	static const cc_step no_scope[] = { { 0, NULL, 0 } };
	static const cc_step no_power[] = { { 0, "System", -1 } };
	/* The adapter out and a charger in within a second, while a host: a
	 * source on CC ends the host before the charger's 5 V is up */
	static const cc_step swap[] = {
		{ 0, "System", 0 }, { 6000, "System", 1 }, { 9000, "Device", 1 }, { 9050, "Device", 1 },
	};
	unsigned asked;
	ur_state s;
	ur_sense in;
	unsigned again;

	CHECK(run_cc("adapter", adapter, 3, 20000, 1, 0, &asked) == 1, "an OTG adapter's pad was not powered on the answer");
	CHECK(asked >= UR_GRACE_MS && asked <= 5010, "the adapter was asked about at %u", asked);
	CHECK(!run_cc("adapter, no answer", adapter, 3, 20000, 0, 0, NULL), "an adapter was powered unanswered");
	CHECK(run_cc("gives", gives, 4, 30000, 1, 0, NULL) == 1, "the end whose CC took the source did not give power");
	CHECK(!run_cc("takes", takes, 4, 30000, 1, 0, &asked) && !asked,
	      "the end whose CC took the sink was asked about or went host");
	CHECK(!run_cc("takes, Automatic", takes, 4, 30000, 0, 1, NULL), "the fed end went host on Automatic");
	CHECK(!run_cc("charger", charger, 4, 30000, 1, 0, &asked) && !asked, "a charger was asked about or fed");
	CHECK(!run_cc("charger, Automatic", charger, 4, 30000, 0, 1, NULL), "a charger was fed on Automatic");
	CHECK(!run_cc("feeds", feeds, 1, 30000, 1, 1, NULL), "a port with power in went host");
	CHECK(!run_cc("smartpro", smartpro, 3, 30000, 1, 1, &asked) && !asked, "a port with no Type-C logic was asked about");
	CHECK(!run_cc("no scope", no_scope, 1, 30000, 1, 1, NULL), "an unreadable scope went host");
	CHECK(!run_cc("no power", no_power, 1, 30000, 1, 1, NULL), "an unreadable power went host");

	/* Automatic: the adapter after its settle */
	CHECK(run_cc("adapter, Automatic", adapter, 3, 20000, 0, 1, NULL) == 1, "Automatic did not power the adapter");

	/* The swap, step by step: host, then a source on CC is device at once */
	memset(&s, 0, sizeof s);
	memset(&in, 0, sizeof in);
	ur_otg_sense("System", 0, &in);
	ur_decide(&s, &in, 0, &again);
	ur_decide(&s, &in, UR_GRACE_MS, &again);
	CHECK(ur_grant(&s, s.plug) && ur_decide(&s, &in, UR_GRACE_MS + 10, &again) == UR_HOST, "the adapter not powered");
	ur_otg_sense("System", 1, &in);                  /* its own 5 V */
	CHECK(ur_decide(&s, &in, UR_GRACE_MS + 400, &again) == UR_HOST, "a host's own 5 V ended it");
	ur_otg_sense("Device", 0, &in);                  /* a charger's CC, its 5 V not up */
	CHECK(ur_decide(&s, &in, UR_GRACE_MS + 900, &again) == UR_DEVICE, "a source on CC left the port a host");
	CHECK(run_cc("swap", swap, 4, 20000, 1, 0, NULL) == 1, "the swap went host other than once, on the adapter");

	/* Answered, then a source shows on CC before the role changed */
	memset(&s, 0, sizeof s);
	memset(&in, 0, sizeof in);
	ur_otg_sense("System", 0, &in);
	ur_decide(&s, &in, 0, &again);
	ur_decide(&s, &in, UR_GRACE_MS, &again);
	CHECK(ur_grant(&s, s.plug), "the answer refused");
	ur_otg_sense("Device", 0, &in);
	CHECK(ur_decide(&s, &in, UR_GRACE_MS + 10, &again) == UR_DEVICE, "host with a source on CC");
	ur_otg_sense("System", 0, &in);
	CHECK(ur_decide(&s, &in, UR_GRACE_MS + 20, &again) == UR_DEVICE,
	      "a plug went host on an answer from before a source showed");
}

/* The otg manager's role over a plug as usbrole writes it: nothing at the
 * start (the manager's own device), the host on the answer, the device back
 * at the cable out; never two writes for one change */
static void otg_writes(void)
{
	const char *now = "null", *w;
	int writes = 0;
	ur_state s;
	ur_sense in;
	unsigned again;
	const char *want;

#define LOOK(sc, on, t) do { \
	ur_otg_sense((sc), (on), &in); \
	want = ur_decide(&s, &in, (t), &again) == UR_HOST ? "host" : "device"; \
	if ((w = ur_otg_write(now, want))) { writes++; now = w; } \
} while (0)
	memset(&s, 0, sizeof s);
	memset(&in, 0, sizeof in);
	LOOK("Unknown", 0, 0);
	CHECK(!writes && !strcmp(now, "null"), "written over the manager's start: %s", now);
	now = "usb_device";                              /* the manager's start */
	LOOK("Unknown", 0, 1000);
	LOOK("System", 0, 5000);
	CHECK(!writes, "written before the answer");
	ur_grant(&s, s.plug);
	LOOK("System", 0, 5100);
	LOOK("System", 1, 5400);
	LOOK("System", 1, 9000);
	CHECK(writes == 1 && !strcmp(now, "usb_host"), "the answer: %d writes, %s", writes, now);
	LOOK("Unknown", 1, 12000);
	LOOK("Unknown", 0, 12100);
	CHECK(writes == 2 && !strcmp(now, "usb_device"), "the cable out: %d writes, %s", writes, now);
#undef LOOK
}

/* The Brick's /etc/default/usbrole (the Smart Pro runs the same root): the
 * AXP2202's USB supply and its Type-C state as the pin, no role for good */
static void otg_board(void)
{
	char out[256], *t = slurp("plastron/buildroot/board/brick/rootfs-overlay/etc/default/usbrole");

	CHECK(t != NULL, "the Brick's /etc/default/usbrole is there");
	if (!t) return;
	CHECK(!ur_fixed_role(t), "the Brick's port has a role for good: it follows its Type-C state");
	CHECK(ur_default(t, "SUPPLY", out, sizeof out) && !strcmp(out, "axp2202-usb"),
	      "the Brick's SUPPLY is not the AXP2202's USB input: '%s'", out);
	CHECK(ur_default(t, "PIN", out, sizeof out) && !strcmp(out, "cc"), "the Brick's pin is not its Type-C state: '%s'", out);
	CHECK(!ur_default(t, "FED_GADGET", out, sizeof out), "the Brick's defaults bind a gadget at a data port's power");
}

/* The aliases usbrole loads a driver for: a USB device's and an SDIO card's
 * (the RK915's functions on an R36S clone's sdio slot, as the kernel gives
 * them), nothing else */
static void module_aliases(void)
{
	CHECK(ur_module_alias("usb:v0BDAp8179d0000dc00dsc00dp00icFFiscFFipFFin00"), "a USB adapter's alias");
	CHECK(ur_module_alias("sdio:c07v0296d5347"), "the RK915's function 1");
	CHECK(ur_module_alias("sdio:c00v0296d5347"), "an SDIO function of class 0");
	CHECK(!ur_module_alias("platform:rk915"), "a platform device's alias");
	CHECK(!ur_module_alias("of:Nwifi@1T(null)Crockchip,rk915"), "a device tree node's alias");
	CHECK(!ur_module_alias("mmc:block"), "an SD card's");
	CHECK(!ur_module_alias("usb"), "a word with no colon");
	CHECK(!ur_module_alias(""), "nothing");
}

/* Demand-driven sticky host mode (ROLE=demand) */
static void demand_host(void)
{
	ur_demand d = { 0 };
	const char *why = NULL;
	int on = -1;

	/* Parse host demand request words */
	CHECK(ur_demand_parse("on\n", &on) && on == 1, "parse on");
	CHECK(ur_demand_parse("1\r\n", &on) && on == 1, "parse 1");
	CHECK(ur_demand_parse("off\n", &on) && on == 0, "parse off");
	CHECK(ur_demand_parse("0", &on) && on == 0, "parse 0");
	CHECK(!ur_demand_parse("maybe\n", &on) && !ur_demand_parse("", &on), "reject invalid demand word");

	/* Cold device idle when unplugged with no demand */
	CHECK(!strcmp(ur_demand_want(&d, &(ur_demand_in){ .vbus = 0, .role_now = "none" }, &why), "none"),
	      "unplugged idle is none (%s)", why ? why : "");
	/* External power or unreadable power forces device and clears demand */
	CHECK(!ur_demand_set(&d, 1, 1, 0, -1), "host demand refused while vbus=1");
	CHECK(!ur_demand_set(&d, 1, -1, 0, -1), "host demand refused while vbus=-1");
	CHECK(!ur_demand_set(&d, 1, 0, 1, -1), "host demand refused while device held");
	CHECK(!strcmp(ur_demand_want(&d, &(ur_demand_in){ .vbus = 1, .role_now = "none" }, &why), "device"),
	      "vbus=1 yields to device");
	/* Unplugged after charger: wait if gadget link still busy, then return to none */
	CHECK(!strcmp(ur_demand_want(&d, &(ur_demand_in){ .vbus = 0, .link_busy = 1, .role_now = "device" }, &why),
	              "device"),
	      "wait for link unbind after unplug");
	CHECK(!strcmp(ur_demand_want(&d, &(ur_demand_in){ .vbus = 0, .link_busy = 0, .role_now = "device" }, &why),
	              "none"),
	      "return to cold none once unbind completes");

	/* Request host mode when unplugged: wait for link unbind if busy, then switch to host */
	CHECK(ur_demand_set(&d, 1, 0, 0, -1) && d.wanted == 1, "host demand accepted when vbus=0");
	CHECK(!strcmp(ur_demand_want(&d, &(ur_demand_in){ .vbus = 0, .link_busy = 1, .role_now = "device" }, &why),
	              "device"),
	      "wait for gadget unbind before switching to host");
	CHECK(!strcmp(ur_demand_want(&d, &(ur_demand_in){ .vbus = 0, .link_busy = 0, .role_now = "device" }, &why),
	              "host"),
	      "enter host once unbind done");
	/* Wait patiently in host mode while empty or during usb_modeswitch CD-ROM -> WLAN flip */
	CHECK(!strcmp(ur_demand_want(&d, &(ur_demand_in){ .vbus = 0, .role_now = "host" }, &why), "host") &&
	      d.wanted && !d.seen_dev,
	      "empty host stays armed waiting for dongle");
	CHECK(!strcmp(ur_demand_want(&d, &(ur_demand_in){ .vbus = 0, .bus_any = 1, .accessory = 0,
	                                                  .role_now = "host" }, &why), "host") &&
	      !d.seen_dev,
	      "modeswitch CD-ROM keeps host armed without latching seen_dev");
	CHECK(!strcmp(ur_demand_want(&d, &(ur_demand_in){ .vbus = 0, .bus_any = 0, .accessory = 0,
	                                                  .role_now = "host" }, &why), "host") &&
	      d.wanted,
	      "transient disconnect during modeswitch stays host");
	/* Real accessory enumerates -> seen_dev latches -> unplug auto-returns to cold none */
	CHECK(!strcmp(ur_demand_want(&d, &(ur_demand_in){ .vbus = 0, .bus_any = 1, .accessory = 1,
	                                                  .role_now = "host" }, &why), "host") &&
	      d.seen_dev,
	      "real accessory latches seen_dev");
	CHECK(!strcmp(ur_demand_want(&d, &(ur_demand_in){ .vbus = 0, .bus_any = 0, .accessory = 0,
	                                                  .role_now = "host" }, &why), "none") &&
	      !d.wanted && !d.seen_dev,
	      "accessory unplug clears demand back to cold none");

	/* External vbus=1 overrides active host mode */
	CHECK(ur_demand_set(&d, 1, 0, 0, -1) && d.wanted == 1, "re-arm demand host");
	CHECK(!strcmp(ur_demand_want(&d, &(ur_demand_in){ .vbus = 1, .role_now = "host" }, &why), "device") &&
	      !d.wanted,
	      "vbus=1 drops active host mode");

	/* Mac on host bus drops back to none and sets computer flag */
	CHECK(ur_demand_set(&d, 1, 0, 0, -1) && d.wanted == 1, "re-arm demand host for Mac test");
	CHECK(!strcmp(ur_demand_want(&d, &(ur_demand_in){ .vbus = 0, .computer = 1, .bus_any = 1,
	                                                  .role_now = "host" }, &why), "none") &&
	      !d.wanted && d.computer,
	      "Mac on host bus returns to cold none");

	/* Manual Off clears demand immediately */
	CHECK(ur_demand_set(&d, 1, 0, 0, -1) && ur_demand_set(&d, 0, 0, 0, -1) && !d.wanted, "manual off");
	CHECK(!strcmp(ur_demand_want(&d, &(ur_demand_in){ .vbus = 0, .role_now = "host" }, &why), "none"),
	      "manual off returns to none");
	/* No battery limit and no look on this port (the G350's) */
	CHECK(!ur_demand_low(&d, 3000) && !ur_demand_low(&d, -1), "no limit: never too low");
	CHECK(!ur_demand_start(&d, 0, 0, 0, -1, 0) && !d.wanted, "no look: an empty port at the start stays off");
	CHECK(ur_demand_start(&d, 0, 1, 0, -1, 0) && d.wanted && d.seen_dev, "an accessory there already is kept");
}

/* zyusbrole=demand, a board printed Y3506 (usbrole.c, cmdline_role): its ID
 * pin stays high with an OTG adapter in, so the port is a device from
 * power-on and at rest, where a computer meets it, and a host only for USB
 * Accessories or for the start's look, with a battery that can feed it */
#define FULL 4100   /* a battery well over the limit, mV at rest */
static const char *y3506(ur_demand *d, int vbus, int bus_any, int accessory, int bat, unsigned now, const char *role,
                         const char **why)
{
	return ur_demand_want(d, &(ur_demand_in){ .vbus = vbus, .bus_any = bus_any, .accessory = accessory,
	                                          .bat_mv = bat, .now = now, .role_now = role }, why);
}

static void demand_y3506(void)
{
	const ur_demand cold = { .idle = "device", .look = 1, .bat_min = UR_BAT_MIN_MV };
	ur_demand d = cold;
	const char *why = NULL;

	CHECK(!strcmp(y3506(&d, 0, 0, 0, FULL, 0, "none", &why), "device"),
	      "y3506: at rest a device, not none (%s)", why ? why : "");
	/* The start's look: never with power in, unread, a computer there */
	CHECK(!ur_demand_start(&d, 1, 0, 0, FULL, 0) && !d.wanted, "y3506 start: a charger in: no 5 V out");
	CHECK(!ur_demand_start(&d, -1, 1, 0, FULL, 0) && !d.wanted, "y3506 start: power unreadable: no 5 V out");
	CHECK(!ur_demand_start(&d, 0, 1, 1, FULL, 0) && !d.wanted, "y3506 start: a computer on the bus: no 5 V out");
	/* an empty port: 5 V for UR_LOOK_MS, then at rest */
	CHECK(ur_demand_start(&d, 0, 0, 0, FULL, 1000) && d.wanted && d.looking, "y3506 start: a look");
	CHECK(!strcmp(y3506(&d, 0, 0, 0, FULL, 1000, "device", &why), "host"), "y3506 start: a host to look");
	CHECK(!strcmp(y3506(&d, 0, 0, 0, FULL, 1000 + UR_LOOK_MS - 1, "host", &why), "host"), "y3506 start: still looking");
	CHECK(!strcmp(y3506(&d, 0, 0, 0, FULL, 1000 + UR_LOOK_MS, "host", &why), "device") && !d.wanted && !d.looking,
	      "y3506 start: nothing there: at rest, no 5 V (%s)", why ? why : "");
	/* a dongle that shows a CD drive first, gone a moment, then itself,
	 * long after the first look would have ended; and the clock going round */
	d = cold;
	CHECK(ur_demand_start(&d, 0, 0, 0, FULL, 0u - 3000u), "y3506 start: a look near the clock's end");
	CHECK(!strcmp(y3506(&d, 0, 1, 0, FULL, 4000, "host", &why), "host") && d.looking, "y3506 start: a CD drive is no answer yet");
	CHECK(!strcmp(y3506(&d, 0, 0, 0, FULL, 7000, "host", &why), "host"), "y3506 start: off the bus a moment: still looking");
	CHECK(!strcmp(y3506(&d, 0, 1, 1, FULL, 9000, "host", &why), "host") && d.seen_dev && !d.looking,
	      "y3506 start: the dongle itself: kept");
	CHECK(!strcmp(y3506(&d, 0, 1, 1, FULL, 900000, "host", &why), "host"), "y3506: kept while it is on the bus");
	CHECK(!strcmp(y3506(&d, 0, 0, 0, FULL, 901000, "host", &why), "device") && !d.wanted,
	      "y3506: dongle unplugged: at rest (%s)", why ? why : "");
	/* a charger in during the look */
	CHECK(ur_demand_start(&d, 0, 0, 0, FULL, 0) && !strcmp(y3506(&d, 1, 0, 0, FULL, 500, "host", &why), "device") &&
	      !d.wanted && !d.looking, "y3506 start: a charger in during the look ends it");
	/* usbrole started again with the dongle powered: kept at once */
	CHECK(ur_demand_start(&d, 0, 1, 0, FULL, 0) && d.seen_dev && !d.looking, "y3506: a dongle on the bus already: kept");

	/* The battery. Low at the start: no look, and none kept */
	d = cold;
	CHECK(!ur_demand_start(&d, 0, 0, 0, UR_BAT_MIN_MV + UR_BAT_STEP_MV - 1, 0) && !d.wanted,
	      "y3506 battery: low at the start: no 5 V out");
	CHECK(!ur_demand_start(&d, 0, 1, 0, 3600, 0) && !d.wanted, "y3506 battery: low at the start with a dongle on: let go");
	CHECK(!ur_demand_start(&d, 0, 0, 0, -1, 0) && !d.wanted, "y3506 battery: unreadable at the start: no 5 V out");
	/* Low at the player's request */
	CHECK(!ur_demand_set(&d, 1, 0, 0, 3600) && !d.wanted && ur_demand_low(&d, 3600), "y3506 battery: low: On refused");
	CHECK(!ur_demand_set(&d, 1, 0, 0, -1) && !d.wanted, "y3506 battery: unreadable: On refused");
	CHECK(!ur_demand_set(&d, 1, 0, 0, UR_BAT_MIN_MV + UR_BAT_STEP_MV - 1), "y3506 battery: just under: On refused");
	CHECK(ur_demand_set(&d, 1, 0, 0, UR_BAT_MIN_MV + UR_BAT_STEP_MV) && d.wanted, "y3506 battery: enough: On");
	/* Falling while on: kept down to the limit, off under it, and it does
	 * not come back by itself as the voltage does */
	CHECK(!strcmp(y3506(&d, 0, 1, 1, UR_BAT_MIN_MV, 0, "host", &why), "host"), "y3506 battery: at the limit: kept");
	CHECK(!strcmp(y3506(&d, 0, 1, 1, UR_BAT_MIN_MV - 1, 0, "host", &why), "device") && !d.wanted && !d.seen_dev,
	      "y3506 battery: under it: the 5 V off (%s)", why ? why : "");
	CHECK(ur_demand_low(&d, UR_BAT_MIN_MV - 1), "y3506 battery: and said to be low");
	CHECK(!strcmp(y3506(&d, 0, 0, 0, FULL, 0, "device", &why), "device") && !d.wanted,
	      "y3506 battery: the voltage back up: still off");
	CHECK(!ur_demand_low(&d, FULL), "y3506 battery: and no longer low");
	/* The launcher's message says to charge, through the pin the port's own
	 * 5 V is on: it hears of a low battery only once that is off. As the
	 * battery falls: the role goes first, then nothing while the switch is
	 * on, then both at once */
	CHECK(ur_demand_set(&d, 1, 0, 0, FULL) && ur_demand_tell(&d, "host", FULL, 1) == UR_TELL_ROLE,
	      "y3506 battery: on, and said");
	CHECK(!strcmp(y3506(&d, 0, 1, 1, 3700, 0, "host", &why), "device") &&
	      ur_demand_tell(&d, "device", 3700, 1) == UR_TELL_NOTHING,
	      "y3506 battery: low with the 5 V still on: the launcher hears nothing yet");
	CHECK(ur_demand_tell(&d, "device", 3700, 0) == UR_TELL_LOW, "y3506 battery: the 5 V off: now it is said");
	CHECK(ur_demand_tell(&d, "device", 3700, -1) == UR_TELL_ROLE, "y3506 battery: the 5 V unreadable: no word to charge");
	CHECK(ur_demand_tell(&d, "device", FULL, 0) == UR_TELL_ROLE, "y3506 battery: enough: only the role");
	CHECK(ur_demand_tell(&(ur_demand){ 0 }, "none", 3000, 1) == UR_TELL_ROLE, "no limit (the G350): the role at once");
	/* the battery no longer read while on */
	CHECK(ur_demand_set(&d, 1, 0, 0, FULL) && !strcmp(y3506(&d, 0, 1, 1, -1, 0, "host", &why), "device") && !d.wanted,
	      "y3506 battery: unreadable while on: the 5 V off (%s)", why ? why : "");

	/* USB Accessories On, then a charger in: a device, the demand gone */
	CHECK(ur_demand_set(&d, 1, 0, 0, FULL) && !strcmp(y3506(&d, 0, 0, 0, FULL, 0, "device", &why), "host"),
	      "y3506: USB Accessories On: a host");
	CHECK(!strcmp(y3506(&d, 1, 0, 0, FULL, 0, "host", &why), "device") && !d.wanted,
	      "y3506: a charger in: a device, its OTG 5 V off so the battery charges");
	/* A Mac on the bus: a device at once, which is what it is looking for */
	CHECK(ur_demand_set(&d, 1, 0, 0, FULL) &&
	      !strcmp(ur_demand_want(&d, &(ur_demand_in){ .vbus = 0, .computer = 1, .bus_any = 1, .bat_mv = FULL,
	                                                  .role_now = "host" }, &why), "device"),
	      "y3506: a computer on the host bus: a device");
}

/* What the RK817 keeps of a moment a second's average hides */
static void power_flags(void)
{
	ur_power a = { .bat_mv = 4000, .bat_ma = -900, .sys_mv = 3900, .port_mv = 4700, .cpu_c = 50 }, b = a;
	char line[200];

	ur_power_flags(0x00, 0x7f, 0x7f, &b);
	CHECK(!b.low && !b.limit && !b.plug, "the other bits are not the flags");
	CHECK(!ur_power_due(&a, &b, 1, 1, 1000), "nothing moved: no line");
	ur_power_line(&b, 1, line, sizeof line);
	CHECK(!strcmp(line, "usbrole: power: battery 4000 mV -900 mA, system 3900 mV, port 4700 mV, CPU 50 C, host\n"),
	      "a quiet line: %s", line);
	ur_power_flags(0x40, 0x80, 0x80, &b);
	CHECK(b.low && b.limit && b.plug, "the three flags");
	CHECK(ur_power_due(&a, &b, 0, 0, 1000), "a flag is a line at once, on a device too");
	ur_power_line(&b, 1, line, sizeof line);
	CHECK(strstr(line, "host, a cable's power seen, system low once, discharge limit once\n") != NULL, "said: %s", line);
}

/* The battery at rest, from the readings of the first card's log: unit A 81 s
 * into a start, 3319 mV at 1906 mA out */
static void battery_rest(void)
{
	CHECK(ur_bat_rest(&(ur_power){ .bat_mv = 3319, .bat_ma = -1906 }) == 3534, "3319 mV at -1906 mA: %d mV at rest",
	      ur_bat_rest(&(ur_power){ .bat_mv = 3319, .bat_ma = -1906 }));
	CHECK(ur_bat_rest(&(ur_power){ .bat_mv = 4123, .bat_ma = 0 }) == 4123, "no load: the voltage itself");
	CHECK(ur_bat_rest(&(ur_power){ .bat_mv = 4000, .bat_ma = 1300 }) < 4000, "charging: under the voltage read");
	CHECK(ur_bat_rest(&(ur_power){ .bat_mv = 0 }) == -1 && ur_bat_rest(&(ur_power){ .bat_mv = 5400 }) == -1,
	      "no battery's voltage: unreadable");
}

/* The battery's meter, from the RK817's own registers: an R36S's of
 * 2026-12-23, whose kernel read 4126700 uV and 4994000 uV from the same */
static void power_meter(void)
{
	static const unsigned char vcal[4] = { 0x7f, 0xdc, 0xdf, 0xb7 };
	static const unsigned char bat[4] = { 0xe5, 0x56, 0xff, 0x75 };
	static const unsigned char rails[4] = { 0xd4, 0x9f, 0xad, 0x52 };
	static const unsigned char off[4] = { 0x00, 0x01, 0xad, 0x52 };
	static const unsigned char none[4] = { 0 };
	ur_power a, b;
	char line[160];

	CHECK(ur_power_read(vcal, bat, rails, &a) && a.bat_mv == 4126 && a.bat_ma == -23 && a.port_mv == 4991 &&
	      a.sys_mv == 4072, "power: %d mV %d mA, port %d, system %d", a.bat_mv, a.bat_ma, a.port_mv, a.sys_mv);
	CHECK(ur_power_read(vcal, bat, off, &b) && b.port_mv == 0, "power: a port with nothing on it is 0 (%d)", b.port_mv);
	CHECK(!ur_power_read(none, bat, rails, &b), "power: no calibration, no reading");
	a.cpu_c = 47;
	ur_power_line(&a, 1, line, sizeof line);
	CHECK(!strcmp(line, "usbrole: power: battery 4126 mV -23 mA, system 4072 mV, port 4991 mV, CPU 47 C, host\n"),
	      "power line: %s", line);
	/* A host's: said when it moved, and each 10 s; a device's each minute */
	b = a;
	CHECK(ur_power_due(NULL, &a, 1, 1, 0), "power: the first is said");
	CHECK(!ur_power_due(&a, &b, 1, 1, 1000), "power: the same again a second later is not");
	CHECK(ur_power_due(&a, &b, 1, 1, 10000), "power: a host's said again after 10 s");
	CHECK(!ur_power_due(&a, &b, 0, 0, 10000) && ur_power_due(&a, &b, 0, 0, 60000), "power: a device's after 60 s");
	CHECK(ur_power_due(&a, &b, 0, 1, 1000), "power: said as the role turns");
	b.bat_mv -= 20;
	CHECK(ur_power_due(&a, &b, 1, 1, 1000), "power: 20 mV down on a host is said");
	CHECK(!ur_power_due(&a, &b, 0, 0, 1000), "power: 20 mV down on a device is not");
	b = a;
	b.bat_ma -= 100;
	CHECK(ur_power_due(&a, &b, 1, 1, 1000), "power: 100 mA more on a host is said");
	b = a;
	b.port_mv -= 100;
	CHECK(ur_power_due(&a, &b, 1, 1, 1000), "power: the port 100 mV down is said");
}

int main(void)
{
	demand_y3506();
	power_flags();
	battery_rest();
	power_meter();
	fixed_and_facts();
	host_for_good();
	r36s_facts();
	diag_facts();
	mac_replugs();
	quick_swap();
	plugged_in_a_game();
	mac_power_it_by_mistake();
	dac();
	dac_at_boot();
	automatic();
	computer_then_dac();
	automatic_mac_loop();
	power_after_grant();
	never();
	fed_guest();
	fed_computer_charger();
	fed_word();
	fed_link_cable();
	otg_sense();
	otg_role();
	otg_plugs();
	otg_writes();
	otg_board();
	module_aliases();
	demand_host();
	if (fails) {
		fprintf(stderr, "usbrole rule-check: %d failed\n", fails);
		return 1;
	}
	printf("usbrole rule-check: the Mac's plugs of 2026-11-10 never host unanswered; the quick swap and a "
	       "game's plug asked and powered on the answer; Power Automatically after its settle, fed to the Mac's dropping port at most once; never with "
	       "power in, a detection, a failed reading or a computer on the bus; a port that is a host for good a device only while the launcher holds it or a computer's session lasts, and a host again when its launcher is gone; the facts one line each, the R36S's regulators and PHY in words; a handheld fed by another one's port bound at each data port's power, capped once a cable on UR_FED_CONFIG and never on a computer's, a charger never bound, fed= for the launcher never \"computer\" on the Link Cable and \"computer\" for a computer only once configured, the boards' FED_ keys; a driver loaded for a USB device's alias and an SDIO card's, nothing else; the A133's otg manager's port never a host with a source on its CC, power in or a failed reading, the other end's sink asked about and powered on the answer, its role written only to change it and never over the manager's start, the Brick's defaults its AXP2202's supply and Type-C state\n");
	return 0;
}
