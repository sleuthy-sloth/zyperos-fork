/* SPDX-License-Identifier: GPL-3.0-only */
/* USB charges only until asked (src/usblink.h).
 *
 *     make check-usblink
 *
 * The port and the link are stubs here; the rule is the real one, with a
 * real device database in /tmp. What must hold: a computer is asked about
 * once per plug and a charger never; unplugging ends every choice; File
 * Transfer's link goes when its screen closes and Developer (SSH)'s when the
 * cable does; Developer Mode keeps the link on with no question, is on by
 * default on a development image and absent on a release one (which writes
 * neither it nor its file), and its file on the card says what a development
 * image's S40usbgadget will do at the next boot. USB File Transfer's watch
 * (usblink_transfer_watch): a computer that comes onto the cable after the
 * open, or whose session comes back after the port was a host, has its link
 * made fresh once if it did not take it in 3 s (my Pixel 2's Mac, 1.1.1-rc.10,
 * replayed), a link it took is left alone, one fresh link per plug and never
 * a loop, nothing where the controller cannot tell, and with Developer Mode's
 * look running too, still one.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../src/usblink.h"
#include "../src/usbpeer.h"
#include "../src/usbport.h"

static int failures;

#define CHECK(cond, ...)                                                      \
	do {                                                                      \
		if (!(cond)) {                                                        \
			printf("  FAIL: ");                                               \
			printf(__VA_ARGS__);                                              \
			printf("\n        at %s:%d: %s\n", __FILE__, __LINE__, #cond);    \
			failures++;                                                       \
		}                                                                     \
	} while (0)

/* ---- the hardware, as stubs ------------------------------------------- */

static usb_peer g_port = USB_PEER_NONE;
static bool     g_bound;
static int      g_binds;

/* The port's policy (src/usbport.h): the default's, or one that is a host
 * by default, whose peer while held is g_port. plat_usb_peer goes through
 * usbport_peer for a policy with a peer, as the device files do. */
static usb_peer held_peer(void) { return g_port; }
static const usb_port k_default = { false, NULL, 0, false };
static const usb_port k_host = { true, held_peer, 0, false };
static const usb_port *g_policy = &k_default;
const usb_port *plat_usb_port(void) { return g_policy; }

usb_peer plat_usb_peer(void) { return g_policy->peer ? usbport_peer() : g_port; }

/* At each bind: whether the port was held, and its request for usbrole
 * written, before the link was asked for */
static char g_request[300];
static bool g_held_at_bind, g_request_at_bind;
/* At each unbind: whether the hold's request was still there (the link off
 * first, then the hold let go), and whose it was */
static bool g_request_at_unbind;
static long g_request_pid_at_unbind;

/* The controller's say on the link: -1 cannot tell (the Brick), 0, 1 */
static int g_configured = -1;
int plat_usb_configured(void) { return g_configured; }

/* usbrole's state (usbpower.h): none by default (no usbrole), as for the
 * scenarios written before fed=; set by the fed= scenarios */
static bool g_power_read;
static int  g_fed = USBPOWER_FED_UNTOLD;
static bool g_host;                         /* usbrole made the port a host */
bool plat_usb_power(usb_power *out)
{
	memset(out, 0, sizeof *out);
	if (!g_power_read) return false;
	out->known = true;
	out->fed = g_fed;
	out->host = g_host;
	return true;
}

/* Developer Mode as the link's owner was last told (plat_usb_developer):
 * -1 never */
static int g_dev_told = -1;
void plat_usb_developer(bool on) { g_dev_told = on; }

/* Fresh links (op 2) asked for; and, for a port whose computer is read from
 * the controller's own state (the R36S's udcpeer.h), the computer gone at
 * each one, as the controller lets go of the bus */
static int  g_fresh;
static bool g_peer_follows_link;

bool plat_usb_link(int op)
{
	if (op == 2) {
		g_bound = false;                     /* a fresh link: off, then on */
		g_fresh++;
		if (g_peer_follows_link) g_port = USB_PEER_NONE;
	}
	if ((op == 1 || op == 2) && !g_bound) {
		g_bound = true;
		g_binds++;
		g_held_at_bind = usbport_held();
		g_request_at_bind = access(g_request, F_OK) == 0;
	}
	if (op == 0) {
		if (g_bound) {
			FILE *f = fopen(g_request, "r");
			char line[32];

			g_request_at_unbind = f != NULL;
			g_request_pid_at_unbind = f && fgets(line, sizeof line, f) ? atol(line) : 0;
			if (f) fclose(f);
		}
		g_bound = false;
	}
	return g_bound;
}

static unsigned t;
static bool step(void) { t += 600; return usblink_follow(db_dev(), t); }
/* The menus' look: the question waiting, not taken */
static bool wants(void) { t += 600; return usblink_wants_ask(db_dev(), t); }
/* USB File Transfer's loop for `ms`: the screen's watch every 200 ms (its
 * five looks a second); behind the shelf, whose loop looks at the cable too
 * (usblink_follow), after the watch in each pass (XW_SHELF) or before it
 * (XW_SHELF_FIRST) */
enum { XW_ALONE, XW_SHELF, XW_SHELF_FIRST };
static void xwatch_ex(unsigned ms, int shelf)
{
	unsigned end = t + ms;

	while (t < end) {
		t += 200;
		if (shelf == XW_SHELF_FIRST) usblink_follow(db_dev(), t);
		usblink_transfer_watch(t);
		if (shelf == XW_SHELF) usblink_follow(db_dev(), t);
	}
}
static void xwatch(unsigned ms) { xwatch_ex(ms, XW_ALONE); }

static char flag_path[256];
static int flag(void)
{
	FILE *f = fopen(flag_path, "r");
	int c;

	if (!f) return -1;
	c = fgetc(f);
	fclose(f);
	return c == '1' ? 1 : c == '0' ? 0 : -2;
}

int main(void)
{
	char dir[] = "/tmp/usblink-checkXXXXXX", dev[300], lib[300], script[300];
	FILE *f;

	if (!mkdtemp(dir)) { perror("mkdtemp"); return 1; }
	snprintf(dev, sizeof dev, "%s/zyperos.db", dir);
	snprintf(lib, sizeof lib, "%s/library.db", dir);
	snprintf(flag_path, sizeof flag_path, "%s/developer", dir);
	/* The development image's marker, where the build pointed DEV_SCRIPT */
	snprintf(script, sizeof script, "%s", USBLINK_CHECK_SCRIPT);
	unlink(script);
	if (!db_init(dev, lib, NULL)) { printf("no database\n"); return 1; }

	printf("  a release image (no dropbear at boot):\n");
	CHECK(!usblink_dev_image(), "read as a development image");
	CHECK(!usblink_developer(db_dev()), "Developer Mode on a release image");
	usblink_sync(db_dev(), dir);
	CHECK(flag() == -1, "a release image wrote the card's file (%d)", flag());
	CHECK(g_dev_told == 0, "the link's owner not told Developer Mode is off at the start (%d)", g_dev_told);
	usblink_set_developer(db_dev(), dir, true);
	CHECK(!usblink_developer(db_dev()) && flag() == -1, "Developer Mode turned on in a release image");

	printf("  a charger is never asked about, and binds nothing:\n");
	g_port = USB_PEER_CHARGER;
	CHECK(!step() && !step(), "a charger was asked about");
	CHECK(!g_bound, "a charger bound the link");

	printf("  a computer is asked about once per plug:\n");
	g_port = USB_PEER_COMPUTER;
	CHECK(step(), "a computer was not asked about");
	CHECK(!g_bound, "the question bound the link before an answer");
	CHECK(!step() && !step(), "asked twice in one plug");
	g_port = USB_PEER_NONE;
	step();
	g_port = USB_PEER_COMPUTER;
	CHECK(step(), "a second plug was not asked about");

	printf("  a menu sees the question waiting and leaves it to the shelf (usblink_wants_ask):\n");
	g_port = USB_PEER_NONE;
	step();
	g_port = USB_PEER_COMPUTER;
	CHECK(wants() && wants(), "a menu did not see a computer waiting, or took its question");
	CHECK(usblink_wants_ask(db_dev(), t + 50), "between two looks, the last look did not stand");
	CHECK(step(), "the shelf did not ask after the menu saw it");
	CHECK(!wants() && !step(), "asked, but still waiting");
	/* Unplugged and plugged again while the menu is open (only the menu's
	 * looks see it): a new plug, asked about */
	g_port = USB_PEER_NONE;
	CHECK(!wants(), "the cable out, still waiting");
	g_port = USB_PEER_COMPUTER;
	CHECK(wants(), "a computer plugged in again under a menu was not seen");
	CHECK(step(), "and was not asked about");
	/* A charger is never waiting */
	g_port = USB_PEER_NONE;
	step();
	g_port = USB_PEER_CHARGER;
	CHECK(!wants() && !step(), "a charger waits for a question");
	g_port = USB_PEER_COMPUTER;
	CHECK(step(), "a computer after the charger was not asked about");

	printf("  Charge Only keeps the link off:\n");
	usblink_hold(false);
	CHECK(!g_bound && !step(), "Charge Only bound, or asked again");

	printf("  File Transfer: on with its screen, off as it closes:\n");
	usblink_for_transfer();
	CHECK(g_bound, "the screen opened with the link off");
	usblink_after_transfer(db_dev());
	CHECK(!g_bound, "the link outlived the screen");

	printf("  Developer (SSH): on until the cable comes out:\n");
	usblink_hold(true);
	CHECK(g_bound, "Developer (SSH) left the link off");
	usblink_for_transfer();
	usblink_after_transfer(db_dev());
	CHECK(g_bound, "closing USB File Transfer took Developer (SSH)'s link");
	step();
	CHECK(g_bound, "the link went with the cable still in");
	g_port = USB_PEER_NONE;
	step();
	CHECK(!g_bound, "the link stayed with the cable out");

	printf("  another ZyperOS handheld that feeds this one is no computer (usbrole's fed=):\n");
	g_power_read = true;
	/* The Link Cable: the PHY says SDP, as for a computer, then the
	 * feeding handheld's kernel configures the gadget, at once in its
	 * second configuration, "Fed by a handheld" */
	g_port = USB_PEER_COMPUTER;
	g_fed = USBPOWER_FED_NO;                 /* usbrole has not seen the power yet */
	CHECK(!step() && !wants(), "asked before usbrole saw the data port's power");
	g_fed = USBPOWER_FED_WAIT;
	CHECK(!step() && !wants(), "asked before the host configured the gadget");
	g_fed = USBPOWER_FED_HANDHELD;
	CHECK(!wants() && !step(), "asked about a ZyperOS handheld that feeds this one");
	CHECK(!g_bound, "a handheld's plug bound the link");
	g_fed = USBPOWER_FED_COMPUTER;           /* whatever it reads later in the plug */
	CHECK(!step() && !wants(), "asked later in a handheld's plug");
	g_port = USB_PEER_NONE;
	g_fed = USBPOWER_FED_NO;
	step();
	/* A computer: asked once it has configured the gadget (the first) */
	g_port = USB_PEER_COMPUTER;
	CHECK(!step(), "a computer asked before usbrole saw its power");
	g_fed = USBPOWER_FED_WAIT;
	CHECK(!step() && !wants(), "a computer asked before it configured the gadget");
	g_fed = USBPOWER_FED_COMPUTER;
	CHECK(wants(), "a menu did not see the computer waiting once it configured the gadget");
	CHECK(step(), "a computer that configured the gadget was not asked about");
	CHECK(!step(), "asked twice in one plug");
	/* Each plug its own: the handheld after the computer, the computer
	 * after the handheld */
	g_port = USB_PEER_NONE;
	g_fed = USBPOWER_FED_NO;
	step();
	g_port = USB_PEER_COMPUTER;
	g_fed = USBPOWER_FED_HANDHELD;
	CHECK(!step(), "the handheld after a computer was asked about");
	g_port = USB_PEER_NONE;
	g_fed = USBPOWER_FED_NO;
	step();
	g_port = USB_PEER_COMPUTER;
	g_fed = USBPOWER_FED_COMPUTER;
	CHECK(step(), "a computer after the handheld was not asked about");
	/* Where usbrole says nothing of the gadget (the R36S, an older usbrole)
	 * or there is no usbrole: asked at once, as ever */
	g_port = USB_PEER_NONE;
	step();
	g_fed = USBPOWER_FED_UNTOLD;
	g_port = USB_PEER_COMPUTER;
	CHECK(step(), "a computer not asked about where usbrole says nothing of the gadget");
	g_port = USB_PEER_NONE;
	step();
	g_power_read = false;
	g_port = USB_PEER_COMPUTER;
	CHECK(step(), "a computer not asked about with no usbrole");
	g_port = USB_PEER_NONE;
	step();

	printf("  Developer Mode on a release image (src/devmode.h): the link kept, the question at each plug, no file:\n");
	usblink_release_dev(true);
	CHECK(usblink_developer(db_dev()), "the launcher's Developer Mode is not Developer Mode");
	CHECK(g_dev_told == 1, "the link's owner not told Developer Mode is on (%d)", g_dev_told);
	g_port = USB_PEER_COMPUTER;
	CHECK(wants(), "a menu would not close for a computer in Developer Mode");
	CHECK(step(), "a computer in Developer Mode not asked about");
	CHECK(g_bound, "Developer Mode left the link off");
	CHECK(!step(), "a computer in Developer Mode asked about twice in one plug");
	usblink_hold(false);                  /* Charge Only */
	CHECK(g_bound, "Charge Only took Developer Mode's link (and its SSH)");
	usblink_for_transfer();
	usblink_after_transfer(db_dev());
	CHECK(g_bound, "closing USB File Transfer took Developer Mode's link");
	g_port = USB_PEER_CHARGER;
	step();
	CHECK(g_bound, "Developer Mode let the link go for a charger");
	g_port = USB_PEER_COMPUTER;
	CHECK(step(), "a computer plugged in again in Developer Mode not asked about");
	CHECK(g_bound, "Developer Mode's link off after its question");
	CHECK(flag() == -1, "Developer Mode wrote the card's file on a release image (%d)", flag());
	usblink_release_dev(false);
	CHECK(!usblink_developer(db_dev()) && !g_bound, "turned off, Developer Mode kept the link");
	CHECK(g_dev_told == 0, "the link's owner not told Developer Mode is off again (%d)", g_dev_told);
	g_port = USB_PEER_NONE;
	step();
	g_port = USB_PEER_COMPUTER;
	CHECK(step(), "a computer was not asked about once Developer Mode was off");
	g_port = USB_PEER_NONE;
	step();

	printf("  USB File Transfer's watch: a computer that comes after the open (usblink_transfer_watch):\n");
	{
		int was, k;

		/* My Pixel 2 and a Mac, 1.1.1-rc.10: the cable in, the Mac's port
		 * on its sink side, File Transfer opened a second later. usbrole
		 * made the port a host 1 s after the open (the open's fresh link
		 * went then), a device 6 s later, the PHY saw the computer 2.3 s
		 * after that, and the link stayed "computer 1 configured 0" */
		g_power_read = true;
		g_fed = USBPOWER_FED_UNTOLD;
		g_configured = 0;
		g_port = USB_PEER_NONE;
		g_host = false;
		usblink_for_transfer();
		CHECK(g_bound, "File Transfer opened with the link off");
		was = g_fresh;
		xwatch(1000);
		g_host = true;
		xwatch(6000);
		g_host = false;
		xwatch(2400);
		CHECK(g_fresh == was, "a fresh link with no computer on the cable (%d)", g_fresh - was);
		g_port = USB_PEER_COMPUTER;
		xwatch(2800);
		CHECK(g_fresh == was, "a fresh link before the computer had its %u s (%d)",
		      USBLINK_SETTLE_MS / 1000, g_fresh - was);
		xwatch(600);
		CHECK(g_fresh == was + 1 && g_bound,
		      "the computer that came after the open did not get its fresh link (%d, bound %d)",
		      g_fresh - was, g_bound);
		xwatch(12000);
		CHECK(g_fresh == was + 1, "the fresh link came again on the same plug (%d)", g_fresh - was);

		/* It took that one; then the port flapped as it did 26 s later on
		 * my Pixel 2 (a host for 2 s, the computer gone 4.5 s), and the
		 * computer came back with the link not taken: a new plug */
		g_configured = 1;
		xwatch(1000);
		g_host = true;
		g_port = USB_PEER_NONE;
		xwatch(2000);
		g_host = false;
		xwatch(2400);
		g_port = USB_PEER_COMPUTER;
		g_configured = 0;
		xwatch(2800);
		CHECK(g_fresh == was + 1, "a fresh link before the computer had its %u s after the flap",
		      USBLINK_SETTLE_MS / 1000);
		xwatch(600);
		CHECK(g_fresh == was + 2, "the computer back after the port was a host got no fresh link (%d)",
		      g_fresh - was - 1);

		/* The computer's session back after the port was a host, the PHY
		 * saying "computer" all through: a new plug too */
		g_configured = 1;
		xwatch(1000);
		g_host = true;
		xwatch(2000);
		g_host = false;
		g_configured = 0;
		xwatch(3400);
		CHECK(g_fresh == was + 3,
		      "a computer's session back after the port was a host (the PHY saying computer) got no fresh link (%d)",
		      g_fresh - was - 2);

		/* A link the computer took is left alone: taken within its 3 s,
		 * or from the plug on */
		g_configured = 1;
		xwatch(1000);
		g_port = USB_PEER_NONE;
		xwatch(1000);
		was = g_fresh;
		g_port = USB_PEER_COMPUTER;
		g_configured = 0;
		xwatch(1600);
		g_configured = 1;
		xwatch(8000);
		g_port = USB_PEER_NONE;
		xwatch(1000);
		g_port = USB_PEER_COMPUTER;
		xwatch(8000);
		CHECK(g_fresh == was, "a link the computer took was made fresh (%d)", g_fresh - was);

		/* A computer that leaves before its 3 s: no look at a link it left */
		g_port = USB_PEER_NONE;
		xwatch(1000);
		g_port = USB_PEER_COMPUTER;
		g_configured = 0;
		xwatch(2000);
		g_port = USB_PEER_NONE;
		xwatch(8000);
		CHECK(g_fresh == was, "a fresh link for a computer that had left (%d)", g_fresh - was);

		/* Never a loop: where the computer is read from the controller's
		 * own state (the R36S's), the fresh link makes it go and come back;
		 * one that never configures the link gets one fresh link, not one
		 * every few seconds, until it takes one */
		g_peer_follows_link = true;
		g_port = USB_PEER_COMPUTER;
		xwatch(3400);
		CHECK(g_fresh == was + 1 && g_port == USB_PEER_NONE,
		      "the computer did not get its fresh link, or did not go with it (%d)", g_fresh - was);
		for (k = 0; k < 6; k++) {
			xwatch(600);
			g_port = USB_PEER_COMPUTER;        /* it addressed the gadget again */
			xwatch(4000);
			g_port = USB_PEER_NONE;            /* and went to sleep: the bus idle */
		}
		CHECK(g_fresh == was + 1, "a computer that never took the link got fresh links in a loop (%d)",
		      g_fresh - was);
		/* Once it took one, its next plug is looked at again */
		g_port = USB_PEER_COMPUTER;
		g_configured = 1;
		xwatch(1000);
		g_port = USB_PEER_NONE;
		g_configured = 0;
		xwatch(1000);
		g_port = USB_PEER_COMPUTER;
		xwatch(3400);
		CHECK(g_fresh == was + 2, "a computer that took a link was not looked at at its next plug (%d)",
		      g_fresh - was - 1);
		g_peer_follows_link = false;
		g_configured = 1;
		xwatch(1000);

		/* A computer on the cable as the screen opens is the open's own
		 * (plat_cable_reconnect): the watch's first look is no plug */
		usblink_after_transfer(db_dev());
		CHECK(!g_bound, "File Transfer's close left the link on");
		g_port = USB_PEER_COMPUTER;
		g_configured = 0;
		was = g_fresh;
		usblink_for_transfer();
		xwatch(8000);
		CHECK(g_fresh == was, "the watch made a fresh link for the computer the screen opened on (%d)",
		      g_fresh - was);

		/* Where the controller cannot tell (the Brick, the Smart Pro: a
		 * computer is one that reset the bus), nothing is done */
		g_configured = -1;
		g_port = USB_PEER_NONE;
		xwatch(1000);
		g_port = USB_PEER_COMPUTER;
		xwatch(8000);
		CHECK(g_fresh == was && g_bound, "a fresh link where the controller cannot tell (%d)", g_fresh - was);

		/* A link let go (the cable out at the shelf's look) is not brought
		 * back by the watch */
		g_configured = 0;
		g_port = USB_PEER_NONE;
		xwatch(1000);
		plat_usb_link(0);
		g_port = USB_PEER_COMPUTER;
		xwatch(8000);
		CHECK(g_fresh == was && !g_bound, "the watch brought back a link that was let go (%d, bound %d)",
		      g_fresh - was, g_bound);
		usblink_after_transfer(db_dev());
		g_port = USB_PEER_NONE;
		step();
		g_power_read = false;
		g_configured = -1;
	}

	printf("  a development image (dropbear at boot) is in Developer Mode:\n");
	f = fopen(script, "w");
	if (f) fclose(f);
	CHECK(usblink_dev_image(), "not read as a development image");
	CHECK(usblink_developer(db_dev()), "Developer Mode is not the default there");
	usblink_sync(db_dev(), dir);
	CHECK(flag() == 1, "the card's file says %d, not 1", flag());
	g_port = USB_PEER_COMPUTER;
	CHECK(!wants(), "a menu would close for a computer in Developer Mode");
	CHECK(!step(), "asked about a computer in Developer Mode");
	CHECK(g_bound, "Developer Mode left the link off");
	usblink_after_transfer(db_dev());
	CHECK(g_bound, "closing USB File Transfer took Developer Mode's link");
	g_port = USB_PEER_NONE;
	step();
	CHECK(g_bound, "Developer Mode let the link go with the cable out");
	{
		int was = g_binds;

		g_port = USB_PEER_COMPUTER;
		CHECK(!step(), "asked about a computer in Developer Mode, plugged in again");
		CHECK(g_bound && g_binds == was + 1,
		      "a computer plugged in again in Developer Mode got no fresh link (%d binds)",
		      g_binds - was);
		CHECK(!step() && g_binds == was + 1, "the link was made fresh again with no new plug");
		g_port = USB_PEER_NONE;
		step();
	}
	/* Where the controller tells (the Pixel 2): a link the computer took is
	 * left alone, one it did not take in 3 s is made fresh (2026-11-24: a
	 * rebind at every plug, the computer meeting the handheld three times) */
	{
		int was = g_binds, k;

		g_configured = 1;
		g_port = USB_PEER_COMPUTER;
		for (k = 0; k < 8; k++) step();              /* 4.8 s */
		CHECK(g_bound && g_binds == was, "a link the computer took was bound again (%d binds)",
		      g_binds - was);
		g_port = USB_PEER_NONE;
		step();
		g_configured = 0;
		g_port = USB_PEER_COMPUTER;
		step();
		CHECK(g_binds == was, "a fresh link before the computer had its 3 s");
		for (k = 0; k < 6; k++) step();              /* 3.6 s more */
		CHECK(g_binds == was + 1, "a link the computer did not take in 3 s got no fresh one (%d binds)",
		      g_binds - was);
		for (k = 0; k < 6; k++) step();
		CHECK(g_binds == was + 1, "the fresh link came again on the same plug");
		g_port = USB_PEER_NONE;
		step();
		g_configured = -1;
	}
	/* USB File Transfer open behind the shelf: the shelf's look and the
	 * screen's watch both see the cable, and the plug is the watch's */
	printf("  Developer Mode with USB File Transfer behind the shelf: one look per plug, the watch's:\n");
	{
		int was, k;

		g_power_read = true;
		g_configured = 0;
		g_port = USB_PEER_NONE;
		step();
		usblink_for_transfer();
		was = g_fresh;
		xwatch_ex(1000, XW_SHELF);
		g_port = USB_PEER_COMPUTER;
		xwatch_ex(3400, XW_SHELF);
		xwatch_ex(8000, XW_SHELF);
		CHECK(g_fresh == was + 1, "a plug with File Transfer behind the shelf got %d fresh links, not 1",
		      g_fresh - was);
		/* the computer from the controller's own state, never taking the
		 * link: the shelf's look makes no plug of its comings and goings */
		g_peer_follows_link = true;
		for (k = 0; k < 5; k++) {
			g_port = USB_PEER_NONE;
			xwatch_ex(600, XW_SHELF);
			g_port = USB_PEER_COMPUTER;
			xwatch_ex(4000, XW_SHELF);
		}
		CHECK(g_fresh == was + 1, "with the shelf looking too, a computer that never took the link "
		      "got fresh links in a loop (%d)", g_fresh - was);
		g_peer_follows_link = false;
		/* the controller cannot tell (the Brick): Developer Mode's fresh
		 * link at once is left to the watch, which does nothing */
		g_configured = -1;
		g_port = USB_PEER_NONE;
		xwatch_ex(1000, XW_SHELF);
		g_port = USB_PEER_COMPUTER;
		xwatch_ex(5000, XW_SHELF);
		CHECK(g_fresh == was + 1, "Developer Mode made a fresh link at once with File Transfer's watch on (%d)",
		      g_fresh - was - 1);
		/* the port a host just as the look is due, the PHY still saying
		 * computer, the shelf's look first in that pass: no fresh link
		 * while the port is a host; the computer's session back after it
		 * gets its own look */
		g_configured = 1;                        /* it took the last one */
		xwatch_ex(1000, XW_SHELF_FIRST);
		g_configured = 0;
		g_port = USB_PEER_NONE;
		xwatch_ex(1000, XW_SHELF_FIRST);
		g_port = USB_PEER_COMPUTER;
		xwatch_ex(3000, XW_SHELF_FIRST);         /* its look due at the next pass */
		g_host = true;
		xwatch_ex(3000, XW_SHELF_FIRST);
		CHECK(g_fresh == was + 1, "a fresh link while the port was a host (%d)", g_fresh - was - 1);
		g_host = false;
		xwatch_ex(3400, XW_SHELF_FIRST);
		CHECK(g_fresh == was + 2, "the computer's session back after the port was a host got %d fresh links, not 1",
		      g_fresh - was - 1);
		g_configured = -1;
		/* closed: Developer Mode's link stays, and its own look takes the
		 * next plug again */
		usblink_after_transfer(db_dev());
		CHECK(g_bound, "closing File Transfer took Developer Mode's link");
		g_configured = 0;
		g_port = USB_PEER_NONE;
		step();
		g_port = USB_PEER_COMPUTER;
		for (k = 0; k < 7; k++) step();              /* 4.2 s */
		CHECK(g_fresh == was + 3, "after File Transfer closed, Developer Mode's look did not take the plug (%d)",
		      g_fresh - was - 2);
		g_port = USB_PEER_NONE;
		step();
		g_configured = -1;
		g_power_read = false;
	}

	printf("  Developer Mode off: the link goes, the next computer is asked:\n");
	usblink_set_developer(db_dev(), dir, false);
	CHECK(!usblink_developer(db_dev()) && flag() == 0, "it did not turn off, or its file says %d", flag());
	CHECK(!g_bound, "the link stayed on");
	g_port = USB_PEER_COMPUTER;
	CHECK(step(), "the next computer was not asked about");
	usblink_set_developer(db_dev(), dir, true);
	CHECK(g_bound && flag() == 1 && !step(), "on again did not bind, or asked");

	printf("  a port that is a host by default (usbport.h):\n");
	{
		char bus[320], line[32], roles[340], sw[350], role[360];
		FILE *rf;

		snprintf(bus, sizeof bus, "%s/bus", dir);
		mkdir(bus, 0700);
		snprintf(g_request, sizeof g_request, "%s/device", dir);
		/* the role switch, as usbrole leaves it once it takes the hold
		 * (check-usbhold walks the wait for it) */
		snprintf(roles, sizeof roles, "%s/usb_role", dir);
		snprintf(sw, sizeof sw, "%s/sw", roles);
		snprintf(role, sizeof role, "%s/role", sw);
		mkdir(roles, 0700);
		mkdir(sw, 0700);
		rf = fopen(role, "w");
		if (rf) { fputs("device\n", rf); fclose(rf); }
		usbport_set_dirs(dir, bus, roles, NULL);
		g_policy = &k_host;
		g_bound = false;
		/* Developer Mode on, a computer's cable in: nothing holds the port,
		 * so no question at the plug and no link bound */
		g_port = USB_PEER_COMPUTER;
		CHECK(usblink_developer(db_dev()), "Developer Mode was meant to be on here");
		plat_usb_link(0);
		g_bound = false;
		CHECK(!step() && !step() && !wants(), "a host port's plug was asked about");
		CHECK(!g_bound, "a host port's Developer Mode bound the link with nothing holding it");
		CHECK(access(g_request, F_OK) != 0, "a request for usbrole with nothing holding the port");
		/* MENU's File Transfer row on a free port nothing holds: the
		 * cable's with no network, Wi-Fi's while Wi-Fi of the board's own
		 * has one (an RK915 on the sdio leaves the port free), and never
		 * the cable's where the cable is no way */
		CHECK(usbport_cable_first(true, false), "a free host port with no network was not the cable's");
		CHECK(!usbport_cable_first(true, true),
		      "a free host port nothing holds, Wi-Fi on a network: the row was USB File Transfer");
		CHECK(!usbport_cable_first(false, false), "the cable's with the cable no way");
		/* File Transfer opens: held first, the request written with this
		 * process's id, then the link bound */
		usblink_for_transfer();
		CHECK(usbport_held(), "File Transfer did not hold the port");
		/* held over the cable, a network coming leaves it the cable's */
		CHECK(usbport_cable_first(true, true), "a port File Transfer holds turned Wi-Fi's on a network");
		CHECK(g_bound && g_held_at_bind && g_request_at_bind,
		      "the link bound before the port was held (bound %d, held %d, request %d)",
		      g_bound, g_held_at_bind, g_request_at_bind);
		rf = fopen(g_request, "r");
		CHECK(rf && fgets(line, sizeof line, rf) && atol(line) == (long)getpid(),
		      "the request does not name this launcher");
		if (rf) fclose(rf);
		/* while held, the computer is the port's own peer: no question */
		CHECK(plat_usb_peer() == USB_PEER_COMPUTER, "a held port did not read its computer");
		CHECK(!step(), "a held port's computer was asked about");
		/* File Transfer closes: the link off first, then the hold let go,
		 * Developer Mode on or not (its link lives only while held) */
		usblink_after_transfer(db_dev());
		CHECK(!usbport_held() && access(g_request, F_OK) != 0, "File Transfer's close did not let go");
		CHECK(!g_bound, "the link stayed bound after File Transfer closed");
		CHECK(g_request_at_unbind, "the hold went before the link did");
		CHECK(plat_usb_peer() == USB_PEER_UNKNOWN, "a let-go host port still read a peer");
		CHECK(!step() && !g_bound, "Developer Mode bound the link again after File Transfer closed");
		/* Flash Drive from File Transfer's way in (usbport_hand_over): the
		 * close lets the link go first, its own hold still there, then
		 * hands the hold on to the process that started this launcher
		 * (launch.sh, which becomes usbdrive), so the port stays a device */
		usblink_for_transfer();
		usbport_hand_over();
		g_request_pid_at_unbind = 0;
		usblink_after_transfer(db_dev());
		CHECK(!g_bound, "the link stayed bound after File Transfer handed the port on");
		CHECK(g_request_pid_at_unbind == (long)getpid(),
		      "the link went after the hold was handed on, or with none (%ld at the unbind)",
		      g_request_pid_at_unbind);
		rf = fopen(g_request, "r");
		line[0] = '\0';
		CHECK(rf && fgets(line, sizeof line, rf) && atol(line) == (long)getppid(),
		      "the hold not handed on to the launcher's parent (it reads \"%s\")", line);
		if (rf) fclose(rf);
		CHECK(!usbport_held(), "this launcher still holds the port after handing it on");
		/* once: the next close lets go as before */
		usblink_for_transfer();
		usblink_after_transfer(db_dev());
		CHECK(access(g_request, F_OK) != 0, "a second close handed the hold on again");
		/* asked with nothing held: nothing to hand on at the next close */
		usbport_hand_over();
		usblink_for_transfer();
		usblink_after_transfer(db_dev());
		CHECK(access(g_request, F_OK) != 0, "a hand-over asked with nothing held kept the next hold");
		/* a launcher that hands on and stays (no usbdrive to go to): its
		 * start drops it, as a crash's */
		usblink_for_transfer();
		usbport_hand_over();
		usblink_after_transfer(db_dev());
		CHECK(usbport_reset() && access(g_request, F_OK) != 0, "a hold handed on was not dropped");
		/* File Transfer asks Web Portal or Flash Drive in its way in's
		 * place: over the cable, with usbdrive's hold in the image, once a
		 * computer configured the link, before anyone came in */
		CHECK(usbport_xfer_ask(true, true, false, true), "File Transfer did not ask Web Portal or Flash Drive");
		CHECK(!usbport_xfer_ask(false, true, false, true), "asked with no usbdrive that holds the port");
		CHECK(!usbport_xfer_ask(true, false, false, true), "asked over the air");
		CHECK(!usbport_xfer_ask(true, true, true, true), "asked after someone came in");
		CHECK(!usbport_xfer_ask(true, true, false, false), "asked before a computer had the link");
		/* MENU > USB File Transfer opens File Transfer here, as before: File
		 * Transfer asks, and before the hold no computer can be seen on it */
		CHECK(!usbport_drive_ask(true, true, false),
		      "a port that is a host by default asked from MENU's row (File Transfer asks once it holds the port)");
		/* the next launcher's start: a hold and a link a crash left, dropped */
		rf = fopen(g_request, "w");
		if (rf) { fputs("1\n", rf); fclose(rf); }
		g_bound = true;
		usblink_port_start(false);
		CHECK(access(g_request, F_OK) != 0 && !g_bound && !usbport_held(),
		      "the launcher's start left the last one's hold or link");
		/* the bus's devices: free with only a root hub, not with a device */
		snprintf(line, sizeof line, "usb1");
		{
			char p[400], vf[420], pf[420];
			FILE *f;

			snprintf(p, sizeof p, "%s/usb1", bus); mkdir(p, 0700);
			snprintf(p, sizeof p, "%s/1-0:1.0", bus); mkdir(p, 0700);
			CHECK(usbport_free(), "a root hub alone read as a device on the port");
			snprintf(p, sizeof p, "%s/1-1", bus); mkdir(p, 0700);
			CHECK(!usbport_free(), "a Wi-Fi adapter on the port read as free");
			/* A Mac in UFP mode on 1-1 does not hide USB File Transfer, while
			 * an Apple USB-C DAC or iPhone still occupies the port */
			snprintf(vf, sizeof vf, "%s/idVendor", p);
			snprintf(pf, sizeof pf, "%s/product", p);
			f = fopen(vf, "w"); if (f) { fputs("05ac\n", f); fclose(f); }
			f = fopen(pf, "w"); if (f) { fputs("MacBook Pro\n", f); fclose(f); }
			CHECK(usbport_free(), "a MacBook Pro in UFP mode hid USB File Transfer");
			f = fopen(pf, "w"); if (f) { fputs("Mac\n", f); fclose(f); }
			CHECK(usbport_free(), "a Mac in UFP mode hid USB File Transfer");
			f = fopen(pf, "w"); if (f) { fputs("USB-C to 3.5mm Headphone Jack Adapter\n", f); fclose(f); }
			CHECK(!usbport_free(), "an Apple USB-C DAC read as free");
			f = fopen(pf, "w"); if (f) { fputs("iPhone\n", f); fclose(f); }
			CHECK(!usbport_free(), "an iPhone read as free");
			unlink(vf); unlink(pf);
			rmdir(p);
			snprintf(p, sizeof p, "%s/usb1", bus); rmdir(p);
			snprintf(p, sizeof p, "%s/1-0:1.0", bus); rmdir(p);
		}
		rmdir(bus);
		unlink(role); rmdir(sw); rmdir(roles);
		/* the default port: holding does nothing, as before, and its start
		 * touches nothing */
		g_policy = &k_default;
		usbport_hold(true);
		CHECK(!usbport_held() && access(g_request, F_OK) != 0, "the default port was held");
		/* a port that is a device first sees its computer: the cable's
		 * while it is a way, Wi-Fi up or not (the Brick's) */
		CHECK(usbport_cable_first(true, true), "a device-first port with a computer on it turned Wi-Fi's");
		usbport_hand_over();
		usbport_hold(false);
		CHECK(access(g_request, F_OK) != 0, "the default port's hold was handed on");
		CHECK(!usbport_xfer_ask(true, true, false, true),
		      "File Transfer asked on the default port (its plug question and MENU's row do)");
		/* MENU > USB File Transfer on it: Web Portal or Flash Drive first,
		 * only with a computer on the cable, usbdrive in the image and File
		 * Transfer not on behind the shelf; otherwise the row opens File
		 * Transfer, as it always did */
		CHECK(usbport_drive_ask(true, true, false),
		      "a computer on the cable, usbdrive in the image: File Transfer's row did not ask");
		CHECK(!usbport_drive_ask(false, true, false), "asked on an image with no usbdrive");
		CHECK(!usbport_drive_ask(true, false, false),
		      "asked with no computer on the cable (Wi-Fi, the hotspot, a charger, a phone's tethering)");
		CHECK(!usbport_drive_ask(true, true, true),
		      "asked with File Transfer on behind the shelf (its row opens it again)");
		g_bound = true;
		usblink_port_start(false);
		CHECK(g_bound, "the default port's start let its link go");
		g_bound = false;
	}

	db_shutdown();
	unlink(dev); unlink(lib); unlink(flag_path); unlink(script);
	{
		char wal[320];

		snprintf(wal, sizeof wal, "%s-wal", dev); unlink(wal);
		snprintf(wal, sizeof wal, "%s-shm", dev); unlink(wal);
		snprintf(wal, sizeof wal, "%s-wal", lib); unlink(wal);
		snprintf(wal, sizeof wal, "%s-shm", lib); unlink(wal);
	}
	rmdir(dir);
	if (failures) {
		printf("usblink: %d FAILED\n", failures);
		return 1;
	}
	printf("usblink: a computer is asked about once per plug, once it has configured the gadget where usbrole says, "
	       "and a charger and a ZyperOS handheld that feeds this one never; every choice ends "
	       "with its screen or its cable; Developer Mode keeps the link, by default only on a "
	       "development image, and its file says so for the next boot; a port that is a host by "
	       "default is never asked about, held before File Transfer binds, its link off and then let go at its close, "
	       "or handed on to the launcher's parent for Flash Drive, once, and dropped at the next launcher's start; "
	       "File Transfer's watch makes the link of a computer that comes after the open fresh once if it did not take it in 3 s, "
	       "leaves a link it took alone, once per plug and never in a loop; "
	       "File Transfer's Web Portal or Flash Drive only there, over the cable, once a computer has the link and before anyone came in\n");
	return 0;
}
