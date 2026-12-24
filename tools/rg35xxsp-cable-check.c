/* SPDX-License-Identifier: GPL-3.0-only */
/* The RG35XX SP's cable, from the board's real files to the three ways the
 * launcher opens File Transfer over it:
 *
 *     make check-rg35xxsp-cable
 *
 * No hand-fed booleans: src/device/rg35xxsp_usb.c is linked as it is, its
 * paths pointed at a stub sysfs tree and a stub owner's folder here, and the
 * plug is told apart through the real rg35xxsp_owner_peer(), which reads the
 * link owner's state line (usbrole's /run/usbrole/link, src/linkowner.c,
 * linked too) as usbrole writes it at each step of its probe. The real
 * plat_cable_way() then feeds the empty home's A (eh_words,
 * src/emptyhome.c) and the MENU row (sys_menu_build, src/sys_menu.c), and
 * plat_cable_link() is the gate Developer Mode's cable SSH asks
 * (src/devmode_screen.c; the screen itself is the desktop stack and is not
 * linked here). No SDL device, no renderer. */
#include "../src/device/rg35xxsp_usb.h"
#include "../src/emptyhome.h"
#include "../src/sys_menu.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define SYS        "build-native/rg35xxsp-usb-sys"
#define SYS_ONLINE SYS "/online"
#define SYS_CARRIER SYS "/carrier"
#define SYS_OWNER  SYS "/usbrole"

static int fails;

/* The unit's own place on its cable's network, as the launcher's
 * plat_cable_id makes it (src/cableid.c), on the test serial */
static cable_id own;
const cable_id *plat_cable_id(void) { return &own; }

static void ck(int cond, const char *what)
{
	printf("  %s %s\n", cond ? "ok  " : "FAIL", what);
	if (!cond) fails++;
}

static void put(const char *path, const char *text)
{
	FILE *f = fopen(path, "w");

	if (f) {
		fputs(text, f);
		fclose(f);
	}
}

static void stub_make(void)
{
	mkdir(SYS, 0700);
	mkdir(SYS_OWNER, 0700);
}

/* The owner's state line as usbrole writes it (link.h's ul_line) */
static void owner(unsigned plug, const char *peer, int bound)
{
	char line[200];

	snprintf(line, sizeof line, "plug=%u peer=%s want=off bound=%d job=none late=0 done=0 result=none dev=0\n",
	         plug, peer, bound);
	put(SYS_OWNER "/link", line);
}

/* What the launcher's plat_usb_peer answers, from the real files */
static usb_peer peer_now(void)
{
	linkowner_state st;
	bool have;

	return rg35xxsp_owner_peer(&st, &have);
}

/* The stub as a computer from the board's point of view: VBUS, its link, and
 * the owner's probe found a computer. */
static void stub_computer(void)
{
	put(SYS_ONLINE, "1\n");
	put(SYS_CARRIER, "1\n");
	owner(1, "computer", 1);
}

/* A charger: VBUS, no carrier, the owner's probe found none. */
static void stub_charger(void)
{
	put(SYS_ONLINE, "1\n");
	put(SYS_CARRIER, "0\n");
	owner(2, "charger", 0);
}

/* A computer's plug, as usbrole probes it: the power first and the gadget
 * bound for the probe, no host yet, then the host configures it and its link
 * comes up. The way is the computer, before its link and with the link let
 * go (Charge Only). Returns what the real plat_cable_way() says then. */
static bool computer(void)
{
	char addr[32] = "";

	unlink(SYS_OWNER "/link");
	put(SYS_ONLINE, "1\n");
	put(SYS_CARRIER, "0\n");
	ck(peer_now() == USB_PEER_NONE, "no owner's word yet (usbrole not started): nothing on the port, "
	   "never the power alone");
	owner(1, "probe", 1);
	ck(peer_now() == USB_PEER_NONE, "the owner's probe running: nothing said yet");
	ck(!plat_cable_link(NULL, 0), "and the link is not up before the host enumerates");
	owner(1, "computer", 1);
	ck(peer_now() == USB_PEER_COMPUTER, "the owner's probe found a computer: a computer");
	ck(plat_cable_way(addr, sizeof addr) && !strcmp(addr, own.addr) && !plat_cable_link(NULL, 0),
	   "a computer, its link not up yet: the cable is the way, at the unit's own address");
	addr[0] = '\0';
	put(SYS_CARRIER, "1\n");
	ck(plat_cable_link(addr, sizeof addr) && !strcmp(addr, own.addr),
	   "the real plat_cable_link: carrier and VBUS -> the unit's own address");
	put(SYS_CARRIER, "0\n");
	owner(1, "computer", 0);
	ck(!plat_cable_link(NULL, 0) && plat_cable_way(NULL, 0),
	   "Charge Only, the computer's link let go: the cable is still the way");
	return plat_cable_way(NULL, 0);
}

/* A charger: the power, and no host ever configures the bound gadget. */
static bool charger(void)
{
	put(SYS_ONLINE, "1\n");
	put(SYS_CARRIER, "0\n");
	owner(2, "probe", 1);
	ck(peer_now() == USB_PEER_NONE, "a charger's probe still runs: nothing said yet");
	owner(2, "charger", 0);
	ck(peer_now() == USB_PEER_CHARGER, "no host in the probe's time: a charger, the gadget let go");
	ck(!plat_cable_link(NULL, 0), "the real plat_cable_link: VBUS without carrier -> no link");
	ck(!plat_cable_way(NULL, 0), "a charger is no way");
	owner(2, "none", 0);
	put(SYS_ONLINE, "0\n");
	ck(peer_now() == USB_PEER_NONE, "the cable out: nothing on the port");
	return plat_cable_way(NULL, 0);
}

int main(void)
{
	bool comp, chg;
	eh_state s;
	eh_text t;
	char buf[64];
	sys_ui u;
	menu_row rows[MENU_MAX_ROWS];
	menu_bufs b;
	const char *heading;

	stub_make();
	ck(cableid_make("rg35xxsp", CABLEID_TEST_SERIAL, &own) && strcmp(own.addr, "10.42.0.1"),
	   "the unit has an address of its own on the cable, not the old fixed one");
	rg35xxsp_usb_paths(SYS_CARRIER, SYS_ONLINE, SYS_OWNER);
	ck(!strcmp(RG35XXSP_LINK_OWNER, "/run/usbrole"), "the launcher asks the owner in usbrole's folder");

	comp = computer();
	chg = charger();
	stub_make();                                   /* no cable: neither file says 1 */
	put(SYS_ONLINE, "0\n");
	put(SYS_CARRIER, "0\n");
	owner(3, "none", 0);
	ck(!plat_cable_link(NULL, 0), "no cable: the real link is off");
	ck(!plat_cable_way(NULL, 0), "no cable: the cable is no way");
	ck(comp && !chg, "a computer is a way and a charger is not");

	/* The empty home's A press: g_eh.ok[EH_USB] is plat_cable_way
	 * (src/shelf_draw.c, eh_poll); A refuses when it is false. The SP's port
	 * is its own (usb_shared_port false: no adapter to unplug). */
	memset(&s, 0, sizeof s);
	s.shared_port = false;
	snprintf(s.cable_addr, sizeof s.cable_addr, "%s", own.addr);
	s.ok[EH_USB] = comp;
	eh_words(&s, EH_USB, &t, buf, sizeof buf);
	ck(!t.why && !strcmp(t.step[1], "Press A"),
	   "empty home, a computer: A opens USB File Transfer");
	s.ok[EH_USB] = chg;
	eh_words(&s, EH_USB, &t, buf, sizeof buf);
	ck(t.why && !strcmp(t.why, "Plug into a computer first."),
	   "empty home, a charger: A is refused, the computer is not there");

	/* MENU's File Transfer row: u.cable_xfer is xfer_link_up(), which is
	 * plat_cable_way on this port (src/main.c's xfer_cable_first: a device
	 * first), so the same bool from the real read. */
	memset(&u, 0, sizeof u);
	u.tab = PT_TABS;
	u.cable_xfer = comp;
	sys_menu_build(&u, rows, &b, &heading);
	ck(!strcmp(rows[PM_XFER].label, "USB File Transfer"),
	   "MENU, a computer: the row is USB File Transfer");
	memset(&u, 0, sizeof u);
	u.tab = PT_TABS;
	u.cable_xfer = chg;
	sys_menu_build(&u, rows, &b, &heading);
	ck(!strcmp(rows[PM_XFER].label, "Wi-Fi File Transfer"),
	   "MENU, a charger: the cable row is not offered");

	/* Developer Mode's SSH over the cable: its gate is
	 * `if (!plat_cable_link(...)) return;` (src/devmode_screen.c), asked
	 * here of the real function with each stub. */
	stub_computer();
	ck(plat_cable_link(NULL, 0), "Developer Mode's cable SSH gate: open at a computer");
	stub_charger();
	ck(!plat_cable_link(NULL, 0), "Developer Mode's cable SSH gate: refused at a charger");

	if (fails) return 1;
	puts("ok: the SP's cable reaches File Transfer at a computer, not at a charger");
	return 0;
}
