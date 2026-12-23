/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_IMMICH_SCREEN_H
#define ZYPEROS_IMMICH_SCREEN_H

/* Immich's screens (DESIGN.md 11.68; src/immichd.h is the account and the
 * backup): MENU > Connections > Immich, under Sync. Before it is connected,
 * pages of its own: what it is, the search for the server, the sign-in on
 * the keyboard, what Album shows, whether the card's screenshots are backed
 * up, and that it worked, or what went wrong and
 * that nothing was changed. Connected, its settings.
 *
 * My picks in the Album lab (2026-12-22): the sign-in is on the handheld's
 * keyboard; which photos show is asked at once (All Photos, Some Albums,
 * None), each choice with a picture of its own; and Album has no Immich tab
 * before there is a connection. */
#include "app.h"
#include "ds/glyph.h"

#include <stdbool.h>
#include <stddef.h>

/* Once at the start, and every pass of a screen (tick_theme) */
void immich_start(app *a);
void immich_tick(app *a, bool home);

/* MENU's row: its value, whether it is live, and A */
const char *immich_row_value(void);
bool immich_row_live(void);
void immich_row_open(app *a);

/* What the backup is doing, in few words, and the cloud before them: for
 * the settings' Status and Album's first heading. "" with nothing to say. */
void immich_status_words(char *out, size_t n, ui_glyph *mark);

/* --immich KIND, for a shot: intro, looking, found, keyboard, signing,
 * show, pick, pick-none, backup, backup-none, connected, fail-<no-answer, wrong, old, lock,
 * not-immich, refused>, settings, settings-<a state of immichd_shot's>;
 * said-<a message or a pop-up of its>; tab-... are Album's (src/album_immich.h); and row-<a state> is only the
 * state, for MENU's row (--menu Immich) */
extern const char *shot_immich;
bool immich_shot(app *a, const char *kind);

#endif
