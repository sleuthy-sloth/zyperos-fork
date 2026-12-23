/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_HOTPANEL_H
#define ZYPEROS_HOTPANEL_H

#include <SDL.h>

/* Wi-Fi File Transfer's screen while the handheld is its own network
 * (src/hotspot.h), DESIGN.md 11.16: a screen of its own rather than a panel
 * over the shelf - the title, the QR code a phone joins by, the network, its
 * password and the transfer's PIN beside it, the phones and the news under
 * them. src/main.c opens and closes it as it does every panel (the whole
 * screen is the panel); this draws it. */

typedef struct {
	const char *heading;   /* the screen's name */
	const char *qr;        /* the code's text (captive_wifi_qr) */
	const char *ssid;
	const char *pass;
	const char *pin;
	const char *phones;    /* "starting", "waiting", "1 joined" */
	const char *now;       /* the transfer's last news, as the rows say it */
	const char *legend;    /* the key legend at the foot; NULL: "B: close" */
} hotpanel;

/* The whole screen, in the launcher's 1024x768, ground and all, at rest
 * (the caller's pass takes care of the motion). `now_ms` runs a value too
 * long for its line. */
void hotpanel_draw(SDL_Renderer *r, const hotpanel *p, unsigned now_ms);

/* The code for `qr` on its tile with its top-left at (x, y), `module` units
 * a module and four modules of light around it, as this screen draws it:
 * ink on Beard's surface in both themes, framed in **edge**. Returns the
 * tile's side; hotpanel_code_side says it without drawing. The Player 2
 * page (src/p2panel.c) draws its code with it too.
 *
 * A code is a secret (src/private.h): it lets whoever scans it in, and a
 * recording of the system is scanned as well as the panel. One that anybody
 * may have, a page of the website, is drawn by the two that end in _open,
 * and tools/private-check.py has the list of who may call them. */
int hotpanel_code(SDL_Renderer *r, int x, int y, int module, const char *qr);
int hotpanel_code_side(const char *qr, int module);
/* The code's own squares across, its light around it left out: where its
 * first and last rows are on a tile (src/reportpanel.c lines words up with
 * them) */
int hotpanel_code_modules(const char *qr);
/* The same on a tile `side` units across (no smaller than the code's own),
 * the code centred in it: two codes of different sizes in tiles of one size
 * (About's last page) */
int hotpanel_code_in(SDL_Renderer *r, int x, int y, int side, int module, const char *qr);
int hotpanel_code_in_open(SDL_Renderer *r, int x, int y, int side, int module, const char *qr);
/* The code filling a tile `side` units across: whole units a module, one
 * module of light round it inside the frame (About's last page) */
void hotpanel_code_fill_open(SDL_Renderer *r, int x, int y, int side, const char *qr);

#endif
