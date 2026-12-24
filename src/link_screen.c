/* SPDX-License-Identifier: GPL-3.0-only */
#include "link_screen.h"
#include "wipe.h"

#include "aout_route.h"
#include "app.h"
#include "card2_shelf.h"
#include "ctl_channel.h"
#include "platform.h"
#include "fileio.h"
#include "hotspot.h"
#include "ingame_screen.h"
#include "keyhints.h"
#include "levels.h"
#include "linknet.h"
#include "linkpanel.h"
#include "panel.h"
#include "uisound.h"
#include "wifi.h"
#include "db.h"
#include "usbpeer.h"
#include "usblink.h"
#include "zyperdraw.h"
#ifdef ZYPEROS_DESK
#include "device/desk.h"
#endif

#include <SDL.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#ifdef ZYPEROS_DESK
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdlib.h>
#include <sys/socket.h>
#endif

/* ---------- the Game Boy's Link Cable --------------------------------------
 *
 * The in-game menu's Link Cable row on a Game Boy or Game Boy Color game on
 * Gambatte opens this page over the paused game (src/link.h, DESIGN.md
 * 11.72). Off, it asks Host or Join in tiles, as the USB question does. Host
 * makes this handheld's own network and waits for the other one; Join looks
 * for a host and lists what it finds. Linked, the page closes and the game
 * goes on, and a notice says so on both. B stops what it started and goes
 * back to the tiles; B on the tiles closes the page. Every end of the game
 * ends the link (link_game_end). */

#define WLAN_ADDRESS "/sys/class/net/wlan0/address"

/* --link KIND: the page as a shot draws it, and the row's value with
 * --gamemenu */
bool      g_shot_link;
link_shot g_shot_link_kind;
const char *g_shot_link_peer;

static const char *const SHOT_NAMES[LINK_SHOT_KINDS] = {
	"tiles", "no-adapter", "starting", "waiting", "looking", "found", "joining",
	"linked", "lost", "failed", "stopping",
	"failed-network", "failed-join", "failed-busy", "failed-game", "failed-code",
	"cable-tiles", "cable-waiting", "cable-joining", "failed-cable",
	"cable-tiles-host", "failed-cable-join", "held", "lost-ask",
};

bool link_shot_parse(const char *kind)
{
	int i;

	for (i = 0; kind && i < LINK_SHOT_KINDS; i++)
		if (!strcmp(kind, SHOT_NAMES[i])) {
			g_shot_link = true;
			g_shot_link_kind = (link_shot)i;
			return true;
		}
	return false;
}

/* What the page shows, gathered from src/link.c or made up by a shot */
typedef struct {
	link_state   st;
	link_failure why;
	bool         stopping;     /* the Wi-Fi coming back */
	const char  *self, *peer, *joining;
	const char  *code;         /* the host's, while it hosts */
	const char  *hosts[LINKPANEL_HOSTS];
	int          nhosts;
	bool         scanned;
	link_medium  medium;       /* what it is on, or what a start would take */
	link_side    side;         /* on the cable: this end gives power or takes it */
	bool         held;         /* this game held while the other's menu is open */
} link_view;

#ifdef ZYPEROS_DESK
/* Desk mode as the cable's joiner, for a test with one Pixel 2: with
 * ZYPEROS_DESK_LINK_CABLE=1 this computer, on the Pixel 2's cable network
 * (USB File Transfer's, this end the lease beside the Pixel 2's address),
 * is the other end of the cable. Its port is no USB host and has no
 * usbrole: the join takes this computer's address on that network and the
 * Pixel 2's as the other end of it, and the rest is src/link.c's own, the
 * hello, the beat, the options to Diatom. It cannot host (it has no
 * gadget). */
static bool desk_cable(void)
{
	const char *e = getenv("ZYPEROS_DESK_LINK_CABLE");

	return e && *e == '1';
}

/* Desk mode as the Wi-Fi's joiner, for a check of the Join page and the
 * code typed on its number pad (tools/link-code-check.py): with
 * ZYPEROS_DESK_LINK_WIFI naming hosts ("Pixel 2 0C11,Brick B3E4") a scan
 * finds their networks at once, and a join says in the log the network and
 * the password it would join with, and waits, never joined. This
 * computer's own Wi-Fi is never touched. */
static const char *desk_wifi(void)
{
	const char *e = getenv("ZYPEROS_DESK_LINK_WIFI");

	return e && *e ? e : NULL;
}

/* The host it meets: ZYPEROS_DESK_LINK_HOST (a stand-in, or one handheld
 * of two), or NULL for the other end of this computer's cable network */
static const char *desk_cable_host(void)
{
	const char *e = getenv("ZYPEROS_DESK_LINK_HOST");

	return e && *e ? e : NULL;
}

/* The joiner's beat socket, on ZYPEROS_DESK_LINK_PORT instead of 56399 for
 * a stand-in host on this same computer (two sockets cannot both have one
 * address's 56399); the stand-in answers there. Never on a handheld. */
static int lop_udp_open(const char *addr, int port)
{
	const char *e = getenv("ZYPEROS_DESK_LINK_PORT");

	/* Desk mode never hosts (lop_cable_host_up): a 56399 here is the joiner's */
	if (desk_cable() && e && *e && port == LINK_BEAT_PORT)
		port = atoi(e);
	return linknet_open(addr, port);
}

/* A stand-in host's own ports, on this same computer: its beat socket
 * (ZYPEROS_DESK_LINK_HOST_PORT, where the hello goes in place of 56399) and
 * its core's (ZYPEROS_DESK_LINK_GAME_PORT in place of 56400). A check picks
 * free ones for each run, so two runs at once (two worktrees' gates) never
 * meet each other's host: with the handheld's own numbers one run's joiner
 * linked with the other run's host, and its own host could not bind.
 * Never on a handheld, where each end has its own address. */
static int desk_port(const char *name, int port)
{
	const char *e = getenv(name);

	return desk_cable() && e && *e ? atoi(e) : port;
}

static bool lop_udp_send(int s, const char *addr, int port, const char *buf, unsigned len)
{
	/* Desk mode only joins: every datagram to 56399 is to its host */
	if (port == LINK_BEAT_PORT) port = desk_port("ZYPEROS_DESK_LINK_HOST_PORT", port);
	return linknet_send(s, addr, port, buf, len);
}

static bool lop_resident(const char *line)
{
	static const char PORT_KEY[] = "SETOPT\tkey=gambatte_gb_link_network_port\tvalue=";
	char moved[96];

	if (!strncmp(line, PORT_KEY, sizeof PORT_KEY - 1)) {
		int port = desk_port("ZYPEROS_DESK_LINK_GAME_PORT", atoi(line + sizeof PORT_KEY - 1));

		snprintf(moved, sizeof moved, "%s%d", PORT_KEY, port);
		line = moved;
	}
	return plat_resident_line("%s", line);
}

static int desk_cable_addr(char *addr, unsigned n, char *host, unsigned hn)
{
	struct sockaddr_in a, me;
	socklen_t ml = sizeof me;
	int s, ok;

	/* No host named: the first /30 here is a handheld's cable network */
	if (!desk_cable_host()) return cableid_if_peer(NULL, addr, n, host, hn) ? 1 : 0;
	snprintf(host, hn, "%s", desk_cable_host());
	if ((s = socket(AF_INET, SOCK_DGRAM, 0)) < 0) return -1;
	memset(&a, 0, sizeof a);
	a.sin_family = AF_INET;
	a.sin_port = htons(LINK_BEAT_PORT);
	inet_pton(AF_INET, desk_cable_host(), &a.sin_addr);
	/* No datagram goes: a connect only picks the route and its address */
	ok = connect(s, (struct sockaddr *)&a, sizeof a) == 0 &&
	     getsockname(s, (struct sockaddr *)&me, &ml) == 0 &&
	     inet_ntop(AF_INET, &me.sin_addr, addr, n) != NULL;
	close(s);
	return ok ? 1 : 0;
}
#else
#define lop_udp_open linknet_open
#define lop_udp_send linknet_send
static bool lop_resident(const char *line) { return plat_resident_line("%s", line); }
static bool desk_cable(void) { return false; }
static const char *desk_wifi(void) { return NULL; }
static int desk_cable_addr(char *addr, unsigned n, char *host, unsigned hn)
{
	(void)addr; (void)n; (void)host; (void)hn;
	return -1;
}
#endif

bool link_desk_holds_idle(void) { return desk_cable(); }

/* This end of the USB-C cable (link_cable_side): a plug that wants power
 * and gives none (usbrole may make the port its host) or the port a host
 * already gives the power, and joins; a port that powers this one with
 * data takes it, and hosts; a Pixel 2 waiting to be fed sees nothing.
 * Looked at five times a second at most: two small files. Each change is
 * said in the log with usbrole's state, for a test on two Pixel 2s. Desk
 * mode is the cable's joiner, so it gives. */
static link_side cable_side(void)
{
	static unsigned at;
	static link_side was;
	static char said[96];
	unsigned now = plat_now_ms();
	usb_power p;
	usb_peer peer;
	bool known;
	char line[96];

	if (desk_cable()) return LINK_SIDE_GIVES;
	if (at && now - at < 200u) return was;
	at = now ? now : 1;
	known = plat_usb_power(&p) && p.known;
	peer = plat_usb_peer();
	was = link_cable_side(known && p.plug && p.ask, known && p.host, peer == USB_PEER_COMPUTER);
	if (known)
		snprintf(line, sizeof line, "plug %u ask=%d host=%d pin=%d vbus=%d computer=%d, the PHY's %s", p.plug,
		         p.ask, p.host, p.pin, p.vbus, p.computer,
		         peer == USB_PEER_COMPUTER ? "computer" : peer == USB_PEER_CHARGER ? "charger" : "nothing");
	else
		snprintf(line, sizeof line, "no usbrole state, the PHY's %s",
		         peer == USB_PEER_COMPUTER ? "computer" : peer == USB_PEER_CHARGER ? "charger" : "nothing");
	if (strcmp(line, said)) {
		snprintf(said, sizeof said, "%s", line);
		fprintf(stderr, "link: the cable: %s (usbrole %s)\n",
		        was == LINK_SIDE_GIVES ? "this port gives the power, so this one joins"
		        : was == LINK_SIDE_TAKES ? "this port is fed with data, so this one hosts"
		        : "nothing on the port (a Pixel 2 that waits for power looks so)", line);
	}
	return was;
}

/* What a start takes now: the adapter's Wi-Fi, else the cable */
static link_medium medium_now(void)
{
	link_medium m = link_medium_now();

	/* The cable only where this device can link on one (plat_link_cable):
	 * the G350's port is never read for it */
	return m != LINK_NONE ? m
	     : link_medium_of(hotspot_available() || desk_wifi(),
	                      plat_link_cable() && cable_side() != LINK_SIDE_NONE);
}

static void view_now(link_view *v, bool stopping)
{
	int i;

	memset(v, 0, sizeof *v);
	v->st = link_state_now();
	v->why = link_failure_now();
	v->stopping = stopping;
	v->self = link_self_name();
	v->code = link_code();
	v->peer = link_peer_name();
	v->joining = link_joining_name();
	v->nhosts = link_host_count();
	if (v->nhosts > LINKPANEL_HOSTS) v->nhosts = LINKPANEL_HOSTS;
	for (i = 0; i < v->nhosts; i++) v->hosts[i] = link_host_name(i);
	v->scanned = link_scanned();
	v->medium = medium_now();
	v->side = v->medium == LINK_CABLE ? cable_side() : LINK_SIDE_NONE;
}

/* The shot's names as link_setup makes them: this handheld by its profile's
 * model ("Brick 7F2A"), the other one and the two hosts by --link-peer's
 * model, else by this one's too ("Smart Pro 0C11", "Smart Pro B3E4") */
static void view_shot(link_view *v)
{
	static char self[LINK_NAME_MAX], hosts[2][LINK_NAME_MAX];
	const char *own = plat_profile()->short_name;
	const char *peer = g_shot_link_peer ? g_shot_link_peer : own;

	link_name(own, "7F2A", self, sizeof self);
	link_name(peer, "0C11", hosts[0], sizeof hosts[0]);
	link_name(peer, "B3E4", hosts[1], sizeof hosts[1]);
	memset(v, 0, sizeof *v);
	v->medium = LINK_WIFI;
	v->self = self;
	v->code = "4821";
	v->peer = v->joining = hosts[0];
	switch (g_shot_link_kind) {
	case LINK_SHOT_STARTING: v->st = LINK_HOST_STARTING; break;
	case LINK_SHOT_WAITING:  v->st = LINK_HOST_WAITING; break;
	case LINK_SHOT_LOOKING:  v->st = LINK_JOIN_LOOKING; break;
	case LINK_SHOT_FOUND:
		v->st = LINK_JOIN_LOOKING;
		v->hosts[0] = hosts[0];
		v->hosts[1] = hosts[1];
		v->nhosts = 2;
		v->scanned = true;
		break;
	case LINK_SHOT_JOINING:  v->st = LINK_JOIN_ASKING; break;
	case LINK_SHOT_LINKED:   v->st = LINK_LINKED; break;
	case LINK_SHOT_LOST:     v->st = LINK_LOST; break;
	case LINK_SHOT_FAILED:   v->st = LINK_FAILED; v->why = LINK_FAIL_ANSWER; break;
	case LINK_SHOT_STOPPING: v->st = LINK_HOST_WAITING; v->stopping = true; break;
	case LINK_SHOT_FAILED_NETWORK: v->st = LINK_FAILED; v->why = LINK_FAIL_NETWORK; break;
	case LINK_SHOT_FAILED_JOIN:    v->st = LINK_FAILED; v->why = LINK_FAIL_JOIN; break;
	case LINK_SHOT_FAILED_CODE:    v->st = LINK_FAILED; v->why = LINK_FAIL_CODE; break;
	case LINK_SHOT_FAILED_BUSY:    v->st = LINK_FAILED; v->why = LINK_FAIL_BUSY; break;
	case LINK_SHOT_FAILED_GAME:    v->st = LINK_FAILED; v->why = LINK_FAIL_GAME; break;
	case LINK_SHOT_CABLE_TILES:    v->medium = LINK_CABLE; v->side = LINK_SIDE_GIVES; v->st = LINK_OFF; break;
	case LINK_SHOT_CABLE_WAITING:  v->medium = LINK_CABLE; v->st = LINK_HOST_WAITING; v->code = ""; break;
	case LINK_SHOT_CABLE_JOINING:  v->medium = LINK_CABLE; v->st = LINK_JOIN_JOINING; break;
	case LINK_SHOT_FAILED_CABLE:   v->medium = LINK_CABLE; v->side = LINK_SIDE_TAKES; v->st = LINK_FAILED; v->why = LINK_FAIL_CABLE; break;
	case LINK_SHOT_CABLE_TILES_HOST: v->medium = LINK_CABLE; v->side = LINK_SIDE_TAKES; v->st = LINK_OFF; break;
	case LINK_SHOT_FAILED_CABLE_JOIN:
		v->medium = LINK_CABLE; v->side = LINK_SIDE_GIVES; v->st = LINK_FAILED; v->why = LINK_FAIL_CABLE;
		break;
	case LINK_SHOT_HELD:     v->st = LINK_LINKED; v->held = true; break;
	case LINK_SHOT_LOST_ASK: v->st = LINK_LOST; break;
	default:                 v->st = LINK_OFF; break;
	}
}

link_state link_row_state(void)
{
	link_view v;

	if (!g_shot_link) return link_state_now();
	view_shot(&v);
	return v.st;
}

bool link_row_adapter(void)
{
	if (g_shot_link) return g_shot_link_kind != LINK_SHOT_NO_ADAPTER;
	return medium_now() != LINK_NONE;
}

static bool view_tiles(const link_view *v)
{
	return !v->stopping && (v->st == LINK_OFF || v->st == LINK_FAILED || v->st == LINK_LOST);
}

/* ---- the page's rows ------------------------------------------------------- */

typedef struct {
	char big[128], line[2][160];
	char legend[256];
} link_bufs;

/* The line under the tiles: what went wrong, or what both need */
static const char *tiles_line(const link_view *v)
{
	if (v->st == LINK_LOST) return T(S_LINK_LOST_LINE);
	if (v->st == LINK_FAILED) {
		switch (v->why) {
		case LINK_FAIL_JOIN:   return T(S_LINK_FAIL_JOIN);
		case LINK_FAIL_CODE:   return T(S_LINK_FAIL_CODE);
		case LINK_FAIL_ANSWER: return T(S_LINK_FAIL_ANSWER);
		case LINK_FAIL_BUSY:   return T(S_LINK_FAIL_BUSY);
		case LINK_FAIL_GAME:   return T(S_LINK_FAIL_GAME);
		/* The order again, as this end of the cable needs it */
		case LINK_FAIL_CABLE:  return T(v->side == LINK_SIDE_GIVES ? S_LINK_FAIL_CABLE_JOIN : S_LINK_FAIL_CABLE);
		default:               return T(S_LINK_FAIL_NETWORK);
		}
	}
	/* On the cable: no adapter and no code, and which of the two this one
	 * must choose: Join where the port gives power, Host where it is fed */
	if (v->medium == LINK_CABLE)
		return T(v->side == LINK_SIDE_TAKES ? S_LINK_CABLE_LINE_HOST : S_LINK_CABLE_LINE);
	return T(S_LINK_ADAPTERS);
}

/* Host and Join, as the tiles take them: the two, a line under the heading
 * (none), the line under the tiles, the legend */
static int tiles_rows(const link_view *v, menu_row *rows, link_bufs *b)
{
	key_hint hh[3] = { { KEYHINT_LEFT_RIGHT, T(S_KEYHINT_MOVE) }, { "A", T(S_KEYHINT_CHOOSE) },
	                   { "B", T(S_KEYHINT_CLOSE_TILES) } };

	keyhints_pack(hh, 3, b->legend, sizeof b->legend);
	rows[0] = (menu_row){ T(S_LINK_HOST), T(S_LINK_HOST_LINE), true };
	rows[1] = (menu_row){ T(S_LINK_JOIN), T(S_LINK_JOIN_LINE), true };
	rows[2] = MENU_NOTE(NULL);
	rows[3] = MENU_NOTE(tiles_line(v));
	rows[4] = MENU_NOTE(b->legend);
	return 5;
}

/* The panel's rows (PANEL_LINK, link_panel reads them back): the large
 * line, three lines under it, the dots (any label for on), the host's code
 * (NULL for none), the hosts, and the legend last */
static int panel_rows(const link_view *v, menu_row *rows, link_bufs *b)
{
	const char *lines[3] = { NULL, NULL, NULL }, *code = NULL;
	bool dots = false;
	int n = 0, i;

	b->big[0] = b->legend[0] = '\0';
	if (v->stopping) {
		snprintf(b->big, sizeof b->big, "%s", T(S_LINK_STOPPING));
		dots = true;
	} else if (v->st == LINK_HOST_STARTING || v->st == LINK_HOST_WAITING) {
		snprintf(b->big, sizeof b->big, "%s",
		         T(v->st == LINK_HOST_STARTING ? S_LINK_STARTING : S_LINK_WAITING));
		snprintf(b->line[0], sizeof b->line[0], T(S_LINK_THIS_ONE), v->self);
		lines[0] = b->line[0];
		lines[1] = T(v->medium == LINK_CABLE ? S_LINK_THEN_JOIN_CABLE : S_LINK_THEN_JOIN);
		/* The code the other one types, once there is one */
		code = v->code && *v->code ? v->code : NULL;
		dots = true;
		snprintf(b->legend, sizeof b->legend, "%s", b_legend(S_KEYHINT_STOP));
	} else if (v->st == LINK_JOIN_LOOKING && v->nhosts) {
		key_hint hh[3] = { { "^ v", T(S_KEYHINT_MOVE) }, { "A", T(S_KEYHINT_CHOOSE) },
		                   { "B", T(S_KEYHINT_STOP) } };

		snprintf(b->big, sizeof b->big, "%s", T(S_LINK_PICK));
		keyhints_pack(hh, 3, b->legend, sizeof b->legend);
	} else if (v->st == LINK_JOIN_LOOKING) {
		snprintf(b->big, sizeof b->big, "%s", T(S_LINK_LOOKING));
		lines[0] = T(S_LINK_THEN_HOST);
		dots = true;
		snprintf(b->legend, sizeof b->legend, "%s", b_legend(S_KEYHINT_STOP));
	} else if ((v->st == LINK_JOIN_JOINING || v->st == LINK_JOIN_ASKING) && v->medium == LINK_CABLE) {
		/* The cable: no list and no name yet, this one gives power, and
		 * the other one hosts now (it saw nothing before this one fed it) */
		snprintf(b->big, sizeof b->big, "%s", T(S_LINK_JOINING_CABLE));
		lines[0] = T(S_LINK_POWER_LINE);
		lines[1] = T(S_LINK_THEN_HOST);
		dots = true;
		snprintf(b->legend, sizeof b->legend, "%s", b_legend(S_KEYHINT_STOP));
	} else if (v->st == LINK_JOIN_JOINING || v->st == LINK_JOIN_ASKING) {
		snprintf(b->big, sizeof b->big, T(S_LINK_JOINING), v->joining);
		dots = true;
		snprintf(b->legend, sizeof b->legend, "%s", b_legend(S_KEYHINT_STOP));
	} else if (v->held) {
		/* The other one's menu is open: this game is held until that one
		 * goes on (link_held); X quits it meanwhile */
		key_hint hh[1] = { { "X", T(S_GAMEMENU_QUIT) } };

		snprintf(b->big, sizeof b->big, T(S_LINK_HELD), v->peer);
		lines[0] = T(S_LINK_HELD_LINE);
		dots = true;
		keyhints_pack(hh, 1, b->legend, sizeof b->legend);
	} else if (v->st == LINK_LINKED) {
		key_hint hh[2] = { { "A", T(S_KEYHINT_STOP) }, { "B", T(S_KEYHINT_CLOSE) } };

		snprintf(b->big, sizeof b->big, T(S_LINK_LINKED_WITH), v->peer);
		lines[0] = T(S_LINK_PAUSE_LINE);
		keyhints_pack(hh, 2, b->legend, sizeof b->legend);
	}
	rows[n++] = (menu_row){ b->big, NULL, false };
	for (i = 0; i < 3; i++) rows[n++] = (menu_row){ lines[i], NULL, false };
	rows[n++] = (menu_row){ dots ? "..." : NULL, NULL, false };
	rows[n++] = (menu_row){ code, NULL, false };
	for (i = 0; i < v->nhosts && v->st == LINK_JOIN_LOOKING && !v->stopping; i++)
		rows[n++] = (menu_row){ v->hosts[i], NULL, true };
	rows[n++] = MENU_NOTE(b->legend);
	return n;
}

void link_panel(app *a, const char *heading, const menu_row *rows, int n, int sel,
                unsigned accent, mm_pose pose)
{
	bool posed = pose.scale != 1.0f || pose.alpha != 1.0f, lifted = false;
	linkpanel p;
	SDL_Rect q;
	int i;

	if (n < 7) return;
	memset(&p, 0, sizeof p);
	p.heading = heading;
	p.big = rows[0].label;
	for (i = 0; i < LINKPANEL_LINES; i++) p.lines[i] = rows[1 + i].label;
	p.dots = rows[4].label != NULL;
	p.code = rows[5].label;
	p.secret = rows[5].live;
	if (p.code && !strncmp(p.code, LINKPANEL_QR_MARK, 2)) {
		p.qr = p.code + 2;
		p.code = NULL;
	}
	for (i = 6; i < n - 1 && p.nhosts < LINKPANEL_HOSTS; i++) p.hosts[p.nhosts++] = rows[i].label;
	p.sel = sel;
	p.legend = rows[n - 1].label ? rows[n - 1].label : "";
	q = linkpanel_rect(&p);
	if (posed) {
		SDL_FRect f = panel_scaled(&q, pose.scale);
		SDL_Rect fq = { (int)(f.x + 0.5f), (int)(f.y + 0.5f), (int)(f.w + 0.5f), (int)(f.h + 0.5f) };

		ui_lift_k(a->r, &fq, accent, UI_LIFT_PANEL, pose.alpha);
		lifted = true;
		posed = panel_pass_begin(a);
	}
	linkpanel_draw(a->r, &p, !lifted, anim_now());
	if (posed) panel_pass_end(a, &q, pose);
}

static const int MARKS[2] = { UI_GLYPH_BEACON, UI_GLYPH_SEARCH };

/* The page as the view says, through panel_show: the tiles or the panel */
static void show(app *a, const link_view *v, int sel)
{
	menu_row rows[6 + LINKPANEL_HOSTS + 1];
	link_bufs b;
	int n;

	if (view_tiles(v)) {
		n = tiles_rows(v, rows, &b);
		tiles_show(a, PANEL_TILES, T(S_LINK_ROW), rows, n, MARKS, 2, sel);
	} else {
		n = panel_rows(v, rows, &b);
		panel_show(a, PANEL_LINK, T(S_LINK_ROW), rows, n, sel, 0, a->tint, NULL, false, 0, NULL);
	}
}

static void lost_show(app *a, int sel);

void link_shot_draw(app *a, SDL_Texture *bg)
{
	link_view v;

	view_shot(&v);
	paused_backdrop(a, bg, 1.0f);
	if (g_shot_link_kind == LINK_SHOT_LOST_ASK) lost_show(a, 0);
	else show(a, &v, 0);
}

/* One frame of the page, shown before something that blocks: the
 * hotspot's start (the supplicant stops), and a stop that brings the Wi-Fi
 * back */
static void page_frame(app *a, SDL_Texture *bg, const link_view *v, int sel)
{
	paused_backdrop(a, bg, 1.0f);
	show(a, v, sel);
	plat_present();
}

/* Everything the link has up, off; the Wi-Fi back said on the page while it
 * comes */
static void stop_shown(app *a, SDL_Texture *bg)
{
	if (link_owes_wifi()) {
		link_view v;

		view_now(&v, true);
		page_frame(a, bg, &v, 0);
	}
	link_stop();
}

/* The title of the game playing, for the other one's log */
static const char *game_title(app *a)
{
	sysview *sv = &a->view[a->sys_cursor];

	if (sv->list.count <= 0 || sv->cursor < 0 || sv->cursor >= sv->list.count) return "";
	return sv->list.items[sv->cursor].title;
}

/* This handheld's address for its names: the adapter's, else one made from
 * the four hex digits that end its own name on the cable (plat_cable_id,
 * "pixel2-4f2a": "Pixel 2 4F2A", link_mac_or_serial), so the cable's host is
 * no "Pixel 2 0000", two handhelds never one name, and no digit of the
 * chip's serial is shown (cableid.h) */
static void self_address(char *mac, unsigned n)
{
	char got[32] = "";

	file_head(WLAN_ADDRESS, got, sizeof got);
	if (link_mac_or_serial(got, NULL, mac, n)) return;
	mac[0] = '\0';
	/* Desk mode as the cable's joiner: "Pixel 2 DE5C" on the other one */
	if (desk_cable()) {
		link_mac_or_serial(NULL, "de5c", mac, n);
		return;
	}
#ifndef ZYPEROS_DESK
	link_mac_or_serial(NULL, plat_cable_id()->name, mac, n);
#endif
}

/* This handheld's adapter names it and its network: read as the page
 * opens, since an adapter can be plugged in at any time */
static void name_from_adapter(void)
{
	char mac[32] = "";

	if (link_state_now() != LINK_OFF) return;
	self_address(mac, sizeof mac);
	link_use(NULL, mac);
}

link_page_end link_page(app *a, SDL_Texture *bg)
{
	int lv, sel = 0, host_sel = 0;
	bool done = false, linked = false, quit = false;
	link_state was = link_state_now();
	float k;

	name_from_adapter();
	/* On the end of the cable that gives power, Join is the one choice */
	if (link_state_now() == LINK_OFF) {
		link_medium m = medium_now();
		link_side side = m == LINK_CABLE ? cable_side() : LINK_SIDE_NONE;

		if (side == LINK_SIDE_GIVES) sel = 1;
		/* Which tile the page opens on, and why: the log a test reads
		 * (tools/gblink-desk.py) and a report from two Pixel 2s says */
		fprintf(stderr, "link: the page opens on %s (%s)\n", sel ? "Join" : "Host",
		        m == LINK_WIFI ? "the Wi-Fi" : m == LINK_NONE ? "no adapter and no cable"
		        : side == LINK_SIDE_GIVES ? "the cable, this end gives the power: Join"
		        : "the cable, this end is fed: Host");
	}
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	lv = panel_open();
	while (!done && !want_quit) {
		link_view v;
		link_state st;

		plat_input_poll(&a->in);
		ui_sounds_follow();
		/* MENU closes every screen. B is this page's own (below): it
		 * closes the tiles and a link that is up, and while the page hosts
		 * or joins it stops that and the tiles come back. Left to
		 * menu_leaving, B closed the page with the network still up, and
		 * the game's end stopped it */
		if (menu_leaving(a) && menu_closing()) done = true;
		levels_keys(&a->in, BOOST_HIDE);
		/* Power stops the game from here, as from the in-game menu's
		 * other pages; the game's end stops the link */
		if (a->in.pressed[IN_POWER] || idle_due(a)) {
			plat_note_power_pressed();
			plat_resident_line("STOP");
			done = true;
		}
		view_now(&v, false);
		st = v.st;
		/* Linked while the page waited: it closes, and the game goes on */
		if (st == LINK_LINKED && was != LINK_LINKED) {
			uisound_play(DS_SOUND_ACCEPT);
			linked = done = true;
			break;
		}
		was = st;
		/* X is Quit here too, in every state of the page, as from any row
		 * of the in-game menu it opened from (DESIGN.md 11.28, gm_x_row):
		 * heard as A is, and done by the menu's own Quit once the page has
		 * closed; the game's end stops the link (link_game_end) */
		if (!done && a->in.pressed[IN_X]) {
			uisound_play(DS_SOUND_ACCEPT);
			quit = done = true;
			break;
		}
		if (!done && view_tiles(&v)) {
			bool left = in_repeat(&a->in, IN_LEFT), right = in_repeat(&a->in, IN_RIGHT);

			if (left || right) {
				moved_sound(a, left ? IN_LEFT : IN_RIGHT);
				sel = !sel;
			}
			if (a->in.pressed[IN_ACCEPT]) {
				uisound_play(DS_SOUND_ACCEPT);
				/* What a lost link or a failure left goes first */
				if (st != LINK_OFF) stop_shown(a, bg);
				if (v.medium == LINK_CABLE && !link_cable_choice_ok(v.side, sel == 0)) {
					/* The other choice on this end of the cable can never
					 * meet a Pixel 2 (link.h): refused, and the line under
					 * the tiles says which one this end takes */
					fprintf(stderr, "link: %s refused on the cable: this port %s, so this one %s\n",
					        sel == 0 ? "Host" : "Join",
					        v.side == LINK_SIDE_GIVES ? "gives the power" : "is fed",
					        v.side == LINK_SIDE_GIVES ? "joins" : "hosts");
					uisound_play(DS_SOUND_DENY);
				} else if (v.medium == LINK_CABLE) {
					/* The cable: Host binds this end's network, Join makes
					 * this port the host and gives the other power */
					if (!(sel == 0 ? link_host_cable(game_title(a)) : link_join_cable(game_title(a))))
						uisound_play(DS_SOUND_DENY);
				} else if (v.medium == LINK_NONE) {
					uisound_play(DS_SOUND_DENY);
				} else if (sel == 0) {
					link_view s;

					view_now(&s, false);
					s.st = LINK_HOST_STARTING;
					page_frame(a, bg, &s, 0);
					if (!link_host(game_title(a))) uisound_play(DS_SOUND_DENY);
				} else if (!link_join_look(game_title(a))) {
					uisound_play(DS_SOUND_DENY);
				}
				host_sel = 0;
			} else if (a->in.pressed[IN_BACK]) {
				done = true;
			}
		} else if (!done) {
			if (st == LINK_JOIN_LOOKING && v.nhosts) {
				bool up = in_repeat(&a->in, IN_UP), down = in_repeat(&a->in, IN_DOWN);

				if (host_sel >= v.nhosts) host_sel = v.nhosts - 1;
				if (up || down) {
					moved_sound(a, up ? IN_UP : IN_DOWN);
					host_sel = (host_sel + (up ? -1 : 1) + v.nhosts) % v.nhosts;
				}
				if (a->in.pressed[IN_ACCEPT] && link_join_choose(host_sel)) {
					char title[128], typed[24] = "";
					kb_result r;

					uisound_play(DS_SOUND_ACCEPT);
					/* The code the host's page shows, typed here: the
					 * network's password, new each time it hosts. Four
					 * digits and nothing else, so the number pad, its four
					 * places shown (DESIGN.md 11.5, 11.72). The host is
					 * held as chosen: the list scanned again under the
					 * pad may move, and the code goes to this one. */
					snprintf(title, sizeof title, T(S_LINK_CODE_ASK), v.hosts[host_sel]);
					r = keyboard_prompt_digits(a, title, typed, (int)sizeof typed, LINK_CODE_LEN);
					if (r == KB_ACCEPT && a->running) {
						if (!link_join_pick(typed)) uisound_play(DS_SOUND_DENY);
					} else {
						link_join_choose(-1);
					}
					wipe(typed, sizeof typed);
					plat_input_flush();
					memset(&a->in, 0, sizeof a->in);
					continue;
				}
			} else if (st == LINK_LINKED && a->in.pressed[IN_ACCEPT]) {
				uisound_play(DS_SOUND_BACK);
				stop_shown(a, bg);
			} else if (a->in.pressed[IN_ACCEPT]) {
				/* Nothing to choose while it waits: heard, and said why by
				 * the page */
				uisound_play(DS_SOUND_DENY);
			}
			if (a->in.pressed[IN_BACK]) {
				/* Linked, B closes the page and the link stays; otherwise it
				 * stops what it started, back to the tiles */
				if (st == LINK_LINKED) done = true;
				else stop_shown(a, bg);   /* heard as back by menu_leaving */
			}
		}
		if (a->in.pressed[IN_ACCEPT] || a->in.pressed[IN_BACK]) {
			plat_input_flush();
			memset(&a->in, 0, sizeof a->in);
		}
		if (!panel_frame(a, lv, &k)) continue;
		/* The link's tick (link_tick) is in it, as in every screen's loop */
		tick_theme(a);
		paused_backdrop(a, bg, k);
		view_now(&v, false);
		show(a, &v, view_tiles(&v) ? sel : host_sel);
#ifdef ZYPEROS_DESK
		/* tools/desk's `state`: the page's heading, as a menu says its own */
		desk_note_focus(T(S_LINK_ROW), view_tiles(&v) ? sel : host_sel, "");
#endif
		plat_present();
		ui_frame_rest(8);
	}
	/* Closed after a failure or a lost link: what it left goes too, so the
	 * row says off and the Wi-Fi the player had is back */
	if (!linked && (link_state_now() == LINK_FAILED || link_state_now() == LINK_LOST))
		stop_shown(a, bg);
	panel_close(a, lv, false);
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	if (quit) fprintf(stderr, "link: X on the page, Quit\n");
	return quit ? LINK_PAGE_QUIT : linked ? LINK_PAGE_LINKED : LINK_PAGE_BACK;
}

link_held_end link_held(app *a, SDL_Texture *bg)
{
	link_held_end end = LINK_HELD_ON;
	unsigned t0 = plat_now_ms();
	bool done = false;
	char said[32];
	int lv;
	float k;

	fprintf(stderr, "link: %s paused its game: this one is held\n", link_peer_name());
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	lv = panel_open();
	while (!done && !want_quit) {
		link_view v;

		plat_input_poll(&a->in);
		ui_sounds_follow();
		levels_keys(&a->in, BOOST_HIDE);
		/* The other one's game goes on, or the link ended (its socket
		 * cut, src/link.c's lost()): Diatom says so, and the game here
		 * goes on with it */
		if (plat_resident_sync_line("LINKBACK", said, sizeof said, 0)) {
			fprintf(stderr, "link: held %u ms, and the game goes on\n", plat_now_ms() - t0);
			done = true;
			break;
		}
		/* Power stops the game from here, as from the page */
		if (a->in.pressed[IN_POWER] || idle_due(a)) {
			plat_note_power_pressed();
			plat_resident_line("STOP");
			end = LINK_HELD_STOPPED;
			done = true;
			break;
		}
		/* X is Quit here too, as on the page and the menu's rows */
		if (a->in.pressed[IN_X]) {
			uisound_play(DS_SOUND_ACCEPT);
			end = LINK_HELD_QUIT;
			done = true;
			break;
		}
		if (!panel_frame(a, lv, &k)) continue;
		/* The link's tick (link_tick) is in it: the beats go on */
		tick_theme(a);
		paused_backdrop(a, bg, k);
		view_now(&v, false);
		v.held = true;
		show(a, &v, 0);
#ifdef ZYPEROS_DESK
		desk_note_focus(T(S_LINK_ROW), 0, "");
#endif
		plat_present();
		ui_frame_rest(8);
	}
	panel_close(a, lv, false);
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	if (end == LINK_HELD_QUIT) fprintf(stderr, "link: X while held, Quit\n");
	return end;
}

/* ---- the other one's game went: what next ---------------------------------
 *
 * A question with three answers, as 11.36's list: a row a choice, its mark,
 * its name and its small line. Link Again first, the cursor on it, and B's:
 * the one that loses nothing (the page's own B comes back here); Keep
 * Playing lets the game go on alone, where some games stop or go wrong, as
 * on a Game Boy whose cable is pulled; Quit ends it. */
enum { LOST_AGAIN, LOST_ALONE, LOST_QUIT, LOST_ROWS };
static const int LOST_MARKS[LOST_ROWS] = { UI_GLYPH_BEACON, UI_GLYPH_PLAY, UI_GLYPH_CANCEL };

static void lost_show(app *a, int sel)
{
	menu_row rows[LOST_ROWS + 1];

	/* A row's value is the small line under its name (tiles_panel) */
	rows[LOST_AGAIN] = (menu_row){ T(S_LINK_AGAIN), T(S_LINK_AGAIN_LINE), true };
	rows[LOST_ALONE] = (menu_row){ T(S_LINK_ALONE), T(S_LINK_ALONE_LINE), true };
	rows[LOST_QUIT] = (menu_row){ T(S_GAMEMENU_QUIT), T(S_LINK_QUIT_LINE), true };
	rows[LOST_ROWS] = MENU_NOTE(list_hints(T(S_LINK_AGAIN)));
	tiles_show(a, PANEL_LIST, T(S_LINK_LOST_HEADING), rows, LOST_ROWS + 1, LOST_MARKS, LOST_ROWS, sel);
}

link_lost_end link_lost_ask(app *a, SDL_Texture *bg)
{
	unsigned t0 = plat_now_ms();
	int sel = LOST_AGAIN;

	fprintf(stderr, "link: %s's game went (the link %s): this one is held, asking what next\n",
	        link_peer_name(), link_state_now() == LINK_LOST ? "lost" : "still up here");
	for (;;) {
		usbpower_guard guard;
		int choice = -1, lv;
		float k;

		plat_input_flush();
		memset(&a->in, 0, sizeof a->in);
		lv = panel_open();
		ask_guard_start(a, &guard);
		while (choice < 0) {
			int v, h;

			plat_input_poll(&a->in);
			ask_settle(a, &guard);
			ui_sounds_follow();
			levels_keys(&a->in, BOOST_HIDE);
			/* Power stops the game from here, as from the page */
			if (a->in.pressed[IN_POWER] || idle_due(a)) {
				plat_note_power_pressed();
				choice = LOST_ROWS;
				break;
			}
			if (want_quit) {
				choice = LOST_ROWS;
				break;
			}
			/* A list: Up and Down, and Left and Right as 11.36's */
			v = in_repeat_axis(&a->in, IN_UP, IN_DOWN);
			h = in_repeat_axis(&a->in, IN_LEFT, IN_RIGHT);
			if (v || h) {
				in_button b = v < 0 ? IN_UP : v > 0 ? IN_DOWN : h < 0 ? IN_LEFT : IN_RIGHT;

				moved_sound(a, b);
				sel = (sel + (b == IN_UP || b == IN_LEFT ? -1 : 1) + LOST_ROWS) % LOST_ROWS;
			}
			if (a->in.pressed[IN_ACCEPT]) {
				uisound_play(DS_SOUND_ACCEPT);
				choice = sel;
			} else if (a->in.pressed[IN_BACK]) {
				/* B gives the answer that loses nothing */
				uisound_play(DS_SOUND_BACK);
				choice = LOST_AGAIN;
			} else if (a->in.pressed[IN_X]) {
				/* X is Quit here too, as on the page and the menu's rows */
				uisound_play(DS_SOUND_ACCEPT);
				choice = LOST_QUIT;
			}
			if (choice >= 0 || !panel_frame(a, lv, &k)) continue;
			/* The link's tick (link_tick) is in it: the beats, a bye */
			tick_theme(a);
			paused_backdrop(a, bg, k);
			lost_show(a, sel);
#ifdef ZYPEROS_DESK
			desk_note_focus(T(S_LINK_LOST_HEADING), sel, "");
#endif
			plat_present();
			ui_frame_rest(8);
		}
		g_tiles_hints = true;
		panel_close(a, lv, false);
		plat_input_flush();
		memset(&a->in, 0, sizeof a->in);
		if (choice == LOST_ROWS) {
			fprintf(stderr, "link: the game stopped while held after %u ms\n", plat_now_ms() - t0);
			plat_resident_line("STOP");
			return LINK_LOST_STOPPED;
		}
		if (choice == LOST_QUIT) {
			fprintf(stderr, "link: Quit after the link was lost\n");
			return LINK_LOST_QUIT;
		}
		if (choice == LOST_ALONE) {
			fprintf(stderr, "link: Keep Playing: the link off, the game goes on alone\n");
			stop_shown(a, bg);
			return LINK_LOST_ALONE;
		}
		/* Link Again: at once while the link is still up here (the other
		 * one's game went, its launcher did not), else the page */
		if (link_state_now() == LINK_LINKED) {
			fprintf(stderr, "link: Link Again with the link up: the game goes on\n");
			return LINK_LOST_LINKED;
		}
		fprintf(stderr, "link: Link Again: the page\n");
		switch (link_page(a, bg)) {
		case LINK_PAGE_LINKED:
			return LINK_LOST_LINKED;
		case LINK_PAGE_QUIT:
			return LINK_LOST_QUIT;
		default:
			/* POWER on the page stopped the game (it said STOP) */
			if (plat_run_power_pressed() || want_quit || !a->running) return LINK_LOST_STOPPED;
			if (link_state_now() == LINK_LINKED) return LINK_LOST_LINKED;
			break;
		}
		/* B on the page: the question again */
	}
}

/* ---- on mGBA: the game again on Gambatte ----------------------------------
 *
 * My decision (2026-11-27): the row shows on a Game Boy or Game Boy
 * Color game whichever core it runs on; on mGBA it asks first
 * (CQ_LINK_GAMBATTE), and its yes gives this game Gambatte as its own core
 * (core_game_set: the shelf and its other games stay as they are, and the
 * Core row on its details page changes it back), stops the game and opens
 * it again on Gambatte,
 * from the shelf's turn as px2-open's open after a quit is (ctl_open_after),
 * and the Link Cable page opens over it at once (link_page_next_take). */
static bool g_page_next;
static char g_page_file[LIB_PATH];

bool link_page_next_take(const char *file)
{
	bool v = g_page_next && file && !strcmp(file, g_page_file);

	g_page_next = false;
	return v;
}

bool link_restart_on_core(app *a)
{
	sysview *sv = &a->view[a->sys_cursor];
	system_cfg *s;
	char rom[LIB_PATH * 2];
	int o;

	if (sv->list.count <= 0 || sv->cursor < 0 || sv->cursor >= sv->list.count) return false;
	o = shelf_owner(a, a->sys_cursor, sv->cursor);
	if (o < 0) return false;
	s = &a->sys.systems[o];
	if (!core_ready(s, LINK_CORE)) return false;
	snprintf(rom, sizeof rom, "%s/%s/%s", game_roms_root(s, &sv->list.items[sv->cursor]),
	         game_folder(s, &sv->list.items[sv->cursor]), sv->list.items[sv->cursor].file);
	/* This game's own core from now on (my pick, 2026-11-27): the
	 * shelf and its other games stay as they are; the game's details page
	 * steps it back (its Core row) */
	core_game_set(s, sv->list.items[sv->cursor].file, LINK_CORE);
	fprintf(stderr, "link: %s now runs on %s, starting again on it\n", sv->list.items[sv->cursor].file,
	        LINK_CORE);
	ctl_open_after(rom, LINK_CORE);
	snprintf(g_page_file, sizeof g_page_file, "%s", sv->list.items[sv->cursor].file);
	g_page_next = true;
	plat_resident_line("STOP");
	return true;
}

void link_game_end(app *a)
{
	link_game_over();
	if (link_owes_wifi()) wait_panel(a, T(S_LINK_ROW), T(S_LINK_STOPPING));
	link_stop();
}

/* ---- what the link is done with (link_ops) -------------------------------- */

static bool lop_hs_start(const char *ssid, const char *pass) { return hotspot_start_named(ssid, pass); }
static int  lop_hs_poll(void) { return (int)hotspot_poll(); }
static void lop_hs_stop(void) { hotspot_stop(); }
/* The radio as it was before the Join page's first scan: a scan brings the
 * supplicant up, and the end of the link puts it back down if it was */
static bool g_radio_known, g_radio_was_off;

static bool lop_scan_start(void)
{
	if (desk_wifi()) return true;
	if (!g_radio_known) {
		g_radio_was_off = wifi_status(NULL, 0, NULL, 0) == WIFI_OFF;
		g_radio_known = true;
	}
	return wifi_up() && wifi_scan_start();
}
static int  lop_scan_poll(void) { return desk_wifi() ? 1 : wifi_scan_poll(); }

static int lop_scan_take(link_heard *out, int max)
{
	wifi_net nets[WIFI_MAX_NETS];
	const char *p = desk_wifi();
	int n, i;

	/* Desk mode's hosts, each by its name's network, no radio named */
	if (p) {
		for (i = 0; *p && i < max; i++) {
			char name[LINK_NAME_MAX];
			size_t len = strcspn(p, ",");

			snprintf(name, sizeof name, "%.*s", (int)len, p);
			link_ssid(name, out[i].ssid, LINK_SSID_MAX);
			out[i].bssid[0] = '\0';
			p += len;
			if (*p == ',') p++;
		}
		return i;
	}
	/* The links' networks alone, one row a radio: two hosts under one
	 * name are two handhelds (src/wifi.h) */
	n = wifi_scan_take_named(LINK_SSID_PREFIX, nets, WIFI_MAX_NETS);
	for (i = 0; i < n && i < max; i++) {
		snprintf(out[i].ssid, LINK_SSID_MAX, "%s", nets[i].ssid);
		snprintf(out[i].bssid, LINK_BSSID_MAX, "%s", nets[i].bssid);
	}
	return i;
}

static bool lop_join_start(const char *ssid, const char *bssid, const char *pass)
{
	if (desk_wifi()) {
		fprintf(stderr, "link: desk mode joins %s with the password %s, and waits\n", ssid, pass);
		return true;
	}
	return wifi_join_temp(ssid, bssid, pass);
}

/* The supplicant asked at most twice a second: each ask is a fork of
 * wpa_cli out of the launcher */
static int lop_join_poll(char *addr, unsigned n)
{
	static unsigned at;
	unsigned now = plat_now_ms();

	if (desk_wifi()) return 0;
	if (at && now - at < 500u) return 0;
	at = now ? now : 1;
	return wifi_join_temp_poll(addr, (int)n);
}

static void lop_join_end(void)
{
	if (!desk_wifi()) wifi_join_temp_end();
	if (g_radio_known && g_radio_was_off) wifi_down();
	g_radio_known = g_radio_was_off = false;
}
static unsigned lop_now(void) { return plat_now_ms(); }

/* The cable's host end: its network gadget bound, as USB File Transfer
 * binds it, and this plug never asked about (Computer Connected) after:
 * the other Pixel 2 that powers it looks like a computer */
static bool lop_cable_host_up(void)
{
	if (desk_cable()) return false;
	usblink_for_transfer();
	usblink_skip_ask();
	return plat_usb_link(-1);
}

static void lop_cable_host_down(void) { usblink_after_transfer(db_dev()); }

/* The cable's joining end: the port the host for the plug on it, through
 * usbrole and every one of its safety rules (rule.h): it never gives power
 * while power comes in, so two that both chose Join cannot both */
static bool lop_cable_join_start(void)
{
	usb_power p;
	bool ok;

	if (desk_cable()) return true;
	if (!plat_usb_power(&p) || !p.known) {
		fprintf(stderr, "link: no usbrole state: the port cannot be the host for the cable\n");
		return false;
	}
	if (p.host) {
		ok = true;
	} else if (!p.plug || !p.ask) {
		fprintf(stderr, "link: the port may not be the host (plug %u ask=%d vbus=%d): "
		        "power comes in, or nothing wants it\n", p.plug, p.ask, p.vbus);
		return false;
	} else {
		fprintf(stderr, "link: the port the host for plug %u, for the cable\n", p.plug);
		ok = plat_usb_power_grant(p.plug);
	}
	/* This one's own cable address (USB File Transfer's, Developer Mode's)
	 * goes while it joins: should the host's cable network be the same
	 * block as its own, the hello and the game's connection never leave it */
	if (ok) plat_cable_join(true);
	return ok;
}

/* The other one's network gadget, met as a phone's is (cdc_ncm,
 * plat_phone_link), the address its udhcpd gives, and the host as the other
 * end of that lease's /30 (each handheld's own, cableid.h); asked twice a
 * second. -1 once the port gives no power any more (the cable out): the
 * join waits without a limit otherwise. Each step said once in the log. */
static int lop_cable_join_poll(char *addr, unsigned n, char *host, unsigned hn)
{
	static unsigned at;
	static char said[64];
	unsigned now = plat_now_ms();
	char ifn[16] = "", ip[32] = "", line[64];
	usb_power p = { 0 };
	bool net;

	if (at && now - at < 500u) return 0;
	at = now ? now : 1;
	if (desk_cable()) return desk_cable_addr(addr, n, host, hn);
	if (plat_usb_power(&p) && p.known && !p.host && !(p.plug && p.ask)) {
		fprintf(stderr, "link: the port no longer gives power (plug %u ask=%d pin=%d vbus=%d)\n", p.plug, p.ask,
		        p.pin, p.vbus);
		said[0] = '\0';
		return -1;
	}
	net = plat_phone_link(true, ifn, sizeof ifn, ip, sizeof ip);
	snprintf(line, sizeof line, "%s %s %s", p.known && p.host ? "host" : "asked", net ? ifn : "-",
	         ip[0] ? ip : "-");
	if (strcmp(line, said)) {
		snprintf(said, sizeof said, "%s", line);
		fprintf(stderr, "link: the cable: the port %s, the other's network %s, this end's address %s\n",
		        p.known && p.host ? "the host" : "asked to be the host", net ? ifn : "not seen yet",
		        ip[0] ? ip : "none yet");
	}
	if (!net || !ip[0]) return 0;
	/* The lease's own address and its other end, from the interface: the
	 * address alone can be the last network's while the new lease comes */
	if (!cableid_if_peer(ifn, addr, n, host, hn)) return 0;
	return 1;
}

/* The port stays the host until the cable comes out: usbrole alone writes
 * the role, and ends it with the plug. This one's cable address back. */
static void lop_cable_join_end(void)
{
	if (!desk_cable()) plat_cable_join(false);
	fprintf(stderr, "link: the cable's link off; the port stays the host until the cable comes out\n");
}

/* While linked on the cable, the cable out (link_ops's cable_out), looked
 * at five times a second at most. The host's end: power no longer comes in
 * (vbus 0), so the gadget has nobody on it. The joiner's: the port no longer
 * gives power (a Pixel 2's usbrole ends the host with the plug), or the
 * other's network went (cdc_ncm's interface gone: an R36S's port is a host
 * from its start and stays one with nothing on it). Desk mode's cable is a
 * computer's network, never pulled. */
static bool lop_cable_out(bool host)
{
	static unsigned at;
	static bool was;
	unsigned now = plat_now_ms();
	usb_power p = { 0 };
	bool known;

	if (desk_cable()) return false;
	if (at && now - at < 200u) return was;
	at = now ? now : 1;
	known = plat_usb_power(&p) && p.known;
	if (host) {
		was = known && !p.vbus;
		if (was) fprintf(stderr, "link: no power comes in on the port any more (plug %u vbus=%d)\n", p.plug, p.vbus);
	} else if (known && !p.host && !(p.plug && p.ask)) {
		fprintf(stderr, "link: the port no longer gives power (plug %u ask=%d pin=%d vbus=%d)\n", p.plug, p.ask,
		        p.pin, p.vbus);
		was = true;
	} else {
		char ifn[16] = "", ip[32] = "";

		was = !plat_phone_link(false, ifn, sizeof ifn, ip, sizeof ip);
		if (was) fprintf(stderr, "link: the other's network on the cable went\n");
	}
	return was;
}

/* The game's own link socket cut (link_ops's cut): on Gambatte's port, or
 * desk mode's stand-in's, with the other handheld */
static int lop_cut(bool server, const char *peer)
{
#ifdef ZYPEROS_DESK
	int port = desk_port("ZYPEROS_DESK_LINK_GAME_PORT", atoi(LINK_GAME_PORT));
#else
	int port = atoi(LINK_GAME_PORT);
#endif
	int n = linknet_cut(port, server, peer);

	if (n < 0)
		fprintf(stderr, "link: the game's link on port %d with %s could not be cut: %s\n", port,
		        peer ? peer : "?", strerror(errno));
	return n;
}

/* "Linked with Pixel 2 0C11" over the game, in the queue with the other
 * pop-ups */
static void lop_notice(link_news what, const char *peer)
{
	char body[96];

	if (what == LINK_NEWS_LINKED) snprintf(body, sizeof body, T(S_LINK_LINKED_WITH), peer);
	else if (what == LINK_NEWS_LEFT) snprintf(body, sizeof body, T(S_LINK_LEFT), peer);
	else snprintf(body, sizeof body, "%s", T(S_LINK_LOST));
	notice_queue(NQ_SET, 0, 3000, T(S_LINK_ROW), body, NULL, 0, 0);
}

static const link_ops g_link_ops = {
	lop_resident, linknet_code, lop_hs_start, lop_hs_poll, lop_hs_stop,
	lop_scan_start, lop_scan_poll, lop_scan_take,
	lop_join_start, lop_join_poll, lop_join_end,
	lop_udp_open, lop_udp_send, linknet_recv, linknet_close,
	lop_cable_host_up, lop_cable_host_down, lop_cable_join_start, lop_cable_join_poll, lop_cable_join_end,
	lop_now, lop_notice, lop_cable_out, lop_cut,
};

void link_setup(void)
{
	char mac[32] = "";

	self_address(mac, sizeof mac);
	/* "Pixel 2 7F2A", "Brick 0C11": the model the other one lists */
	link_use_model(plat_profile()->short_name);
	link_use(&g_link_ops, mac);
	/* Its own address on the cable, where it hosts (plat_cable_id) */
	link_use_cable_self(plat_cable_addr());
#ifdef ZYPEROS_DESK
	if (desk_cable()) link_use_cable_host(desk_cable_host());
#endif
}
