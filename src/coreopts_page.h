/* SPDX-License-Identifier: GPL-3.0-only */
/* Core Settings (in-game only): every (or whitelisted) option of the running
 * core, from Diatom's live OPTIONS. A on the Game-tab row opens the page over
 * the paused frame; values are kept as coreopt.<TAG>.<key> in the library and
 * sent to the resident with SETOPT. There is no shelf row: without a running
 * core there is nothing to ask. */
#ifndef ZYPEROS_COREOPTS_PAGE_H
#define ZYPEROS_COREOPTS_PAGE_H

#include <SDL.h>
#include <stdbool.h>

#include "app.h"
#include "coreopt_defs.h"
#include "coreopts.h"
#include "menu.h"

/* The list's state: gather once from the resident, then build rows / handle
 * Left-Right. */
typedef struct {
	char            tag[8];
	char            core[40];
	codefs          defs;
	int             sel;
	/* The options with a row, by row: those the core does not hide now
	 * (codefs_rows), as the last build had them */
	int             opt[CODEFS_MAX];
	int             nopt;
	/* A value was sent since the core was last asked what it hides, and the
	 * option it was, which keeps the cursor; -1 for Reset Core Settings */
	bool            sent;
	int             sent_at;
	unsigned char   sound[CODEFS_MAX + 4];
	menu_choice     choice[CODEFS_MAX + 4];
	const char     *labels[CODEFS_MAX][CODEFS_VALUES_MAX];
	char            cur[CODEFS_MAX][CODEFS_VAL_MAX];
	bool            empty;
	/* Some option has a row of the player's for this system: Reset Core
	 * Settings, the last row, is live */
	bool            own;
} coreopts_ui;

/* Load definitions for `tag` / `core` from the resident's OPTIONS. */
void coreopts_ui_init(coreopts_ui *ui, const char *tag, const char *core);

/* Free the defs blob heap held by `ui`. */
void coreopts_ui_finish(coreopts_ui *ui);

/* Fill `rows` (option lines and Reset Core Settings after them, or the
 * empty-state note). The count. */
int coreopts_ui_rows(coreopts_ui *ui, menu_row *rows, int max);

/* How many option rows the cursor can rest on (0 when empty). */
int coreopts_ui_count(const coreopts_ui *ui);

/* Left / Right cycles the value at `sel` and saves. True if handled. */
bool coreopts_ui_key(coreopts_ui *ui, in_button key, int sel);

/* Whether `sel` is Reset Core Settings' row */
bool coreopts_ui_is_reset(const coreopts_ui *ui, int sel);

/* Reset Core Settings, once asked (DESIGN.md 11.65): this system's rows of
 * the player's for the core's options forgotten, and each option that was
 * not already there sent to the running core at the value the game gets
 * with no row. How many rows went. */
int coreopts_ui_reset(coreopts_ui *ui);

/* Open as a full page over the paused game (`bg`). True when X closed it:
 * X is Quit from the page as from the in-game menu's rows, and the caller,
 * the menu, quits the game as its Quit row does. */
bool coreopts_page(app *a, const system_cfg *s, SDL_Texture *bg);

/* ---- with no game running (DESIGN.md 11.65) ---------------------------- */

/* `s`'s picks of the player's for the core its games run on now (its Core
 * row's, or the game's own during its launch), as coreopts_core_picks finds
 * them, into `picks`; how many. None for a program of its own ("run:"),
 * which has no core options. */
int coreopts_shelf_picks(const system_cfg *s, char (*picks)[COREOPTS_KEY], int max);

/* A system's menu's Reset Core Settings, A on it: while `s`'s core has picks
 * of the player's, asks first (Cancel first, Reset in warning), then forgets
 * them, as the in-game row does with no game to send them to. True when it
 * did. */
bool coreopts_shelf_reset(app *a, const system_cfg *s);

/* A game of `s` (on `s->core`) ended before its first frame, not by the
 * player's hand: when that core has picks of the player's for `s`, and they
 * are not the very picks kept after this question last time, the shelf asks
 * once whether to put them back. True when it asked. */
bool coreopts_start_failed(app *a, const system_cfg *s);

/* Host shot: Core Settings drawn as the in-game page, definitions from the
 * userdata cache fixture (tools/i18n-shots.py), focus on `row`. */
void coreopts_shot_draw(app *a, int row);

#endif
