/* SPDX-License-Identifier: GPL-3.0-only */
/* The top bar, DESIGN.md 11.12: the one header every screen that has one
 * draws, in one layout. The clock at the left end, from x 64, in **topbar-clock**
 * **text** with tabular digits (2026-11-05: the time in the top left, where
 * the ZyperOS wordmark was); at the right end, ending at x 960, the
 * marks (src/status.h), the battery with its charge in its cell (Lexend
 * SemiBold at **cell**), and the time left left of the battery in **topbar**
 * with tabular digits. One row 30 units tall, centered on y 64. The bar, its
 * marks and its text are a quarter larger than until 1.1.2-rc.1 (the row 24,
 * **action** and **chrome**, **cell** 18); the roles are the bar's own, so the
 * screens that share action and chrome stay as they were.
 *
 * Who draws it: the home and the games shelves, and the menus over them; every
 * screen over a paused game (#40); and every MP4 screen - its shelf, an
 * album's tracks, Now Playing, a video with its controls, and the lock screen
 * over them (2026-11-09: the same top bar component as the home screen and
 * the in-game menu). Each in its own theme and with its own colour for the
 * time left: the theme's text-soft, or text over a paused game, where a
 * white frame under scrim.game leaves text-soft at 4.4:1.
 *
 * There was a second layout until 2026-11-09, the clock beside the marks at
 * the right, which Now Playing, a video's controls and MP4's shelf used: two
 * top bars a screen apart. It is gone, and this file holds the one there is.
 *
 * What it shows is gathered by the caller (src/main.c's draw_topbar: the
 * radios, the battery, the clock's setting, a shot's fixed values); this file
 * places and draws it, and says where it drew. */
#ifndef ZYPEROS_TOPBAR_H
#define ZYPEROS_TOPBAR_H

#include <SDL.h>
#include <stdbool.h>
#include <stdint.h>

#include "design.h"
#include "status.h"

#define TOPBAR_CLOCK_X DS_TOPBAR_IN             /* the clock's left edge */
#define TOPBAR_RIGHT   (canvas_w - TOPBAR_CLOCK_X) /* the battery's right edge, as far in as the clock */
#define TOPBAR_DY      (DS_TOPBAR_MID - STATUS_MID) /* 25: the row under status.h's */
#define TOPBAR_TOP     (STATUS_TOP + TOPBAR_DY) /* 49 */
#define TOPBAR_MID     (STATUS_MID + TOPBAR_DY) /* 64: the capitals' middle */

typedef struct {
	int          theme;     /* an index into DS_THEME, DS_LIGHT or DS_DARK */
	SDL_Color    soft;      /* the time left, when the battery is not low */
	status_marks marks;     /* what the marks show; num and pct_w are set here */
	const char  *clock;     /* "10:08", or NULL for none (a clock nobody set) */
	/* MENU > Battery Icon > Percentage or Both: the charge in the cell */
	bool         num;
	/* The words left of the battery, the time left ("2h 15m"), "On hold" or
	 * "Charged", or NULL for none: MENU > Battery Icon on Bars or
	 * Percentage, no reading, or no time yet */
	const char  *batt;
	/* The corner's glide (topbar.c): what it shows now has changed at
	 * `start`, and is drawn at `now`, in ms; `still` puts everything where
	 * it rests at once, as a shot of one state wants */
	uint32_t     start, now;
	bool         still;
	/* The corner's right end where something stands at its place, a
	 * recording's pill (src/recsign.h); 0 for TOPBAR_RIGHT */
	int          right;
} topbar;

/* Where it drew, for the screens that place a line in its row
 * (topbar_half) and for a shot's checks */
typedef struct {
	SDL_Rect clock;         /* the clock's text; zero width for none */
	SDL_Rect marks;         /* the marks, the battery and its words */
	int      marks_w;       /* status_marks_width's */
	int      batt_natural;  /* the battery's words as wide as they are, before
	                         * STATUS_PCT_MAX held them to their room */
	int      batt_w;        /* the battery's own width (status_batt_width) */
	/* When the corner changes by itself next, in ms: 0, every frame, while
	 * it glides; UINT32_MAX when it rests */
	uint32_t glide_wait;
} topbar_drawn;

void topbar_draw(SDL_Renderer *r, topbar *t, topbar_drawn *out);

/* The clock alone, where and as the bar draws it (at the left end, from
 * x 64, in **topbar-clock** **text**), faded to `k`: for a screen with no marks in
 * its row, the charging screen's (11.25), whose clock is in the same corner
 * as every other screen's. Its width, 0 for none. */
int topbar_clock(SDL_Renderer *r, const char *clock, int theme, float k);

/* How far either side of the screen's middle a line in the bar's row can
 * reach, clear of the clock and the marks by DS_GRID * 3 as they were drawn:
 * MP4's album title on its shelf and a video's title over its frame. The
 * screen's half where neither was drawn. */
int topbar_half(const topbar_drawn *d);

/* The song's mark (status_note_render), STATUS_NOTE wide from x, in the
 * bar's row: two eighth notes while the song plays, a pause's two bars
 * while it is paused. Before the song's name on the home (home_header). */
void topbar_song_mark(SDL_Renderer *r, int x, int theme, bool paused);

#endif
