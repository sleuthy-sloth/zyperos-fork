/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_VIDEOVIEW_H
#define ZYPEROS_VIDEOVIEW_H

/* A shelf as its video snaps (MENU > View > Video, DESIGN.md 11.57): the
 * focused game's snap on the whole screen, its name in a card at the top
 * left, and its covers in a band at the foot with the keys. The fourth View,
 * after Covers, Grid and List; my pick in the Library lab, 2026-11-19: the
 * snap starts at once on every move, with no rest first. The Screenshots
 * viewer (DESIGN.md 11.68) is this view, a shot where the snap goes.
 *
 * After **hold-band** on a game whose snap plays, with no press, nothing
 * covers it: the band slides down off the screen in **move**, and the
 * name's card goes up off the top with it (2026-11-20, the viewer's: the
 * top card goes away too, so the whole image shows, and the collapsed
 * footer is nothing; 2026-11-22, the Video view's too: the title goes as
 * on Screenshots, and the bottom bar too). Any press brings them back in
 * **quick**, and does what it does. A game with no snap shows its card
 * whole above the band, which stays up.
 *
 * Left and Right step along the covers as the cover row's do, and the row
 * glides as the cover row does (games_row, the same motion). No I/O: the
 * caller hands it its facts and the snap's picture (src/snapshelf.h), as
 * games_draw's are handed. */
#include "coverflow.h"
#include "games.h"
#include "snaprest.h"

#include "ds/layout.h"

#include <SDL.h>
#include <stdbool.h>
#include <stdint.h>

/* The band's top while it is up (a layout token, design/tools/designdef.py) */
#define VV_BAND_TOP  DS_VIDEO_BAND_TOP



typedef struct {
	const char *heading;          /* the system, and the folder it is in */
	const char *title;            /* the focused game's name */
	/* ...a favorite: a heart before it, as the cover row has (DESIGN.md
	 * 11.70: on a shelf with Favorites First on, it is what shows where
	 * the favorites end) */
	bool favorite;
	int count, cursor;
	unsigned accent;              /* the shelf's color, for the card's dot */
	/* The focused entry's facts, as the cover row has them */
	const char *played, *origin;
	bool has_achievements, resumable, install, inside;
	/* The focused game is a second card's while its card is out (DESIGN.md
	 * "A second card"): A says "Play (card out)" */
	bool grey;
	const char *cheats;   /* "2 cheats on" (src/cheats_screen.h), NULL or "" for none */
	/* Splore's entries (src/games.h): the offer to add PICO-8, and one that
	 * opens rather than plays; A says so and there is no Y, as on the others */
	bool howto, opens;
	int earned, total;
	int folder;                   /* the focused entry is a folder of this many */
	/* The word by START: the View it turns to (Covers) */
	const char *start_word;
	/* The focused game's snap (src/snapshelf.h): its picture, its shape,
	 * the part of its texture it is in, and how far the card has turned
	 * into it, 0 to 1; `playing` once it has, which starts the rest */
	SDL_Texture *snap;
	int snap_w, snap_h;
	SDL_Rect snap_src;
	float snap_k;
	bool playing;
	/* A shot's band, 0 up to 1 down; below 0 the band's own */
	float band;
	/* A shelf's own keys at the foot, A's among them (the Screenshots
	 * shelf's, DESIGN.md 11.68); NULL and 0 for a games shelf's */
	const key_hint *foot;
	int nfoot;
} vv_info;

/* The band's rest is src/snaprest.h's (snaprest_reset, snaprest_touch,
 * snaprest_rest), the List view's details' too: the caller keeps one a
 * shelf and touches it at a press */

/* One frame, the covers placed by `row` (the cover row's motion, which the
 * caller steps as for the cover row). What it returns is when to draw
 * again, as games_draw's: the band's slide, or the end of its rest. */
uint32_t vv_draw(snaprest *m, const games_row *row, SDL_Renderer *r, const vv_info *in,
                 cf_tex_fn texture, void *ctx, uint32_t now, uint32_t phase);

#endif
