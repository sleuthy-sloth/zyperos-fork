/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_MP4_SCREEN_H
#define ZYPEROS_MP4_SCREEN_H

/* MP4 (DESIGN.md 11.21): the covers asked for and loaded, the play mode,
 * what MP4 is open over, an album's tracks, MP4's shelf, Album Art, and
 * album covers sent from the web page. The screens are src/mp4_screen.c;
 * Now Playing is src/nowplaying_screen.c. */
#include "mp4art.h"
#include "app.h"
#include "panel.h"

/* What main.c uses of it; each is described where it is defined */
bool cover_file(int al, char *out, size_t n);
bool cover_none(int al);
void cover_recheck(int al);
void cover_shape(SDL_Surface **ps);
void mp4_card_want(app *a, int s, int i);
void mp4_shelf_screen(app *a, bool now);
/* MP4's screens are over one of its music pages (src/music_screen.h): SELECT
 * on Now Playing, or on a book's or a series' list, closes that screen
 * alone, back to the page; false, SELECT closes all of MP4, as it opened it */
extern bool g_mp4_paged;
/* MP4's shelf of one kind, opened from the Library (src/music_screen.h):
 * B goes back to it, and SELECT opens Now Playing as on the Library's pages */
mp4_exit mp4_shelf_kind(app *a, ml_kind kind);
char *albums_wanted(size_t *len, char *why, size_t wn);
char *album_pick(int id, const char *json, size_t n, size_t *len,
                 char *why, size_t wn);
void xfer_after_write(const char *abs);

/* Album Art's albums to ask about (every one with no cover, or one too
 * small), up to `max`: how many; and a cover that arrived for album `al`
 * from release group `rg`, remembered and shown. For Downloads' music lane
 * (src/musicdl.h). */
int  mp4_art_jobs(mp4art_job *jobs, int max);
void mp4_art_landed(app *a, int al, const char *rg);
/* Album Art's own panel is open, with its run or about to start it: the
 * lane starts no run of its own under it (there is one run, src/mp4art.h) */
bool mp4_art_panel(void);

#endif
