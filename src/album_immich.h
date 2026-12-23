/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_ALBUM_IMMICH_H
#define ZYPEROS_ALBUM_IMMICH_H

/* Album's third tab, Immich, and the marks of the backup on the other two
 * (DESIGN.md 11.68). The page and its viewer (src/album_screen.c,
 * src/album_view.c) draw and move as they do for the card's pictures; this
 * says what is in sight when it is the server's, and what a press there may
 * do. src/immichpics.h brings the photos, src/immichd.h knows the backup.
 *
 * The tab is there only while the handheld is connected and shows
 * something. With Some Albums there are those albums and nothing else: no
 * All Photos and no Favorites, which would show the rest. */
#include "album_state.h"
#include "ds/glyph.h"
#include "immich.h"

#include <SDL.h>
#include <stdbool.h>

/* How many tabs the page has now */
int album_tabs(void);

/* The tab's albums in st->al, as the card's are; and whether they are still
 * asked for with nothing to show meanwhile */
void album_imm_albums(album_state *st);
bool album_imm_waits(const album_state *st);

/* The list of the album that is open, begun where it is not the one there
 * is; how many of its photos are here, and the key of the heading each is
 * under (src/album.h), never going back, the caller's array */
int  album_imm_begin(album_state *st);
/* A on an album, before it is laid out */
void album_imm_opened(album_state *st);
void album_imm_keys(const album_state *st, long *key, long now);
/* Every photo in one stream, with headings: All Photos */
bool album_imm_headed(const album_state *st);
/* The place `i` of the list as an item: its path is "immich/<its id>" */
alb_item *album_imm_item(const album_state *st, int i);
/* A video's length in ms, 0 for a picture */
int album_imm_ms(const album_state *st, int i);

/* Every pass: true when more of the list came, and the page is to take it */
bool album_imm_pass(album_state *st);
/* What came took the place of what there was, since the last call */
bool album_imm_another(album_state *st);
/* The page closes */
void album_imm_close(album_state *st);

/* The picture of cell `i` (an album's cover on the tab itself): its file
 * once it is here; false while it is not, and it is asked for with the rest
 * of the frame's (album_imm_asked) */
bool album_imm_tile(album_state *st, int i, char *path, size_t n);
void album_imm_asked(album_state *st);
/* What a cell shows before its picture: its color */
SDL_Color album_imm_color(const album_state *st, int i);
/* The viewer's: the larger copy, as album_imm_tile */
bool album_imm_large(album_state *st, int i, char *path, size_t n);
/* The slideshow's: the same, or the small copy with no network; *none for one
 * it passes over: a video, or a photo there is no picture of */
bool album_imm_show(album_state *st, int i, char *path, size_t n, bool *none);

/* The words of a photo, for the line under the grid and the viewer's card */
void album_imm_words(const album_state *st, const alb_item *it, char *name, size_t nn, char *facts, size_t fn);
/* How many the album has, for its heading: "312", or "250+" while more are
 * on their way */
void album_imm_count(const album_state *st, char *out, size_t n);
/* "3 / 312", or "3 / 250+" while there are more than are here */
void album_imm_place(const album_state *st, int i, char *out, size_t n);
/* The middle of a page with nothing in it: why */
const char *album_imm_nothing(const album_state *st);
/* The pill over the grid with no network; NULL for none */
const char *album_imm_pill(const album_state *st);
void album_imm_video_mark(SDL_Renderer *r, const SDL_Rect *q, int ms);

/* Save to Handheld: a copy into Pictures/, under its date, over nothing */
bool album_imm_save(album_state *st, int i);

/* ---- the backup's marks on the card's pictures ----------------------------- */

/* The cloud a picture wears: going, or waiting with no way to; UI_GLYPH_COUNT
 * for none */
ui_glyph album_backup_mark(const alb_item *it);
void album_backup_mark_draw(SDL_Renderer *r, const SDL_Rect *q, ui_glyph g);
/* Where a picture of the card is, for its menu */
const char *album_backup_where(const alb_item *it);
/* The words at the right end of the Library's first heading */
void album_backup_words_draw(SDL_Renderer *r, int right, int cy, Uint8 alpha);

/* A shot's photos (--immich tab-...), with no server */
void album_imm_shot(album_state *st, const char *kind);

#endif
