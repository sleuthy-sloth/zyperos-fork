/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_ALBUM_VIEW_H
#define ZYPEROS_ALBUM_VIEW_H

/* Album's viewer (DESIGN.md 11.68): a picture on the whole screen, on ink,
 * a screenshot at a whole number of times its size and a file of the
 * player's own fitted. A card at the top left with its name and when, its
 * place at the top right, and at the foot a band with a strip of the
 * pictures either side over the keys.
 *
 * My picks in the Album lab (2026-12-22):
 * 1. A hides the card and the band at once, and A or any other key brings
 *    them back. No zoom.
 * 2. Delete is done at once (Recently Deleted keeps it 30 days).
 * 3. X opens Details, the picture's sheet, as X opens a game's details on a
 *    shelf (2026-12-23; X had deleted and Y made a favorite until then):
 *    where it is, and what can be done with it (Play Game, Use as Cover,
 *    favorites, Delete; Restore and Delete Forever in Recently Deleted).
 * A recording (2026-12-22) shows its still with a play mark: A plays it
 * through MP4's player (src/mp4c.h, mp4c_aside), and holds it. The card and
 * the band go **hold-controls** after the last press while it plays. */
#include "album_state.h"

#include <SDL.h>

/* What the viewer came back with */
enum {
	ALBUM_VIEW_EMPTY = -1,   /* the last picture in sight was deleted or restored */
	ALBUM_VIEW_PLAY = -2     /* Play Game: st->play_shelf and st->play_game say which */
};

/* The viewer on place `at` of the pictures in sight, growing out of `from`
 * (its tile on the screen). Returns the place to stand on when it closes,
 * or one of the two above. `more`: with its sheet up, and closed with it. */
int album_view(album_state *st, int at, SDL_Rect from, bool more);

/* --album viewer, viewer-bars-off, viewer-photo, viewer-broken,
 * viewer-video, viewer-video-playing, sheet, sheet-page, sheet-video,
 * sheet-deleted: one frame of it, for a shot */
void album_view_shot(album_state *st, const char *name);

#endif
