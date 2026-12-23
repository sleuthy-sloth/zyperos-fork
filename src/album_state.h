/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_ALBUM_STATE_H
#define ZYPEROS_ALBUM_STATE_H

/* What Album's page and its viewer share (DESIGN.md 11.68): the card's
 * pictures as src/album.h read them, the ones in sight, where each sits
 * (src/albumgrid.h), and their textures. The page is src/album_screen.c's,
 * the viewer src/album_view.c's; nothing else includes this. */
#include "album.h"
#include "album_read.h"
#include "albumgrid.h"
#include "albumkeys.h"
#include "app.h"

#include <SDL.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

/* Favorites, Pictures, the games and Recently Deleted, at most */
#define ALBUM_ALBUMS 1024

/* The third is there only with an Immich server (album_tabs, src/album_immich.h) */
enum { ALBUM_TAB_LIBRARY, ALBUM_TAB_ALBUMS, ALBUM_TAB_IMMICH, ALBUM_TABS };

/* A picture as a texture: asked of the art workers, then here or not */
typedef struct {
	SDL_Texture *t;
	int w, h;
	int side;                     /* the longer side it was read at, at most: smaller, and it is the picture's own size */
	bool asked, failed;
} album_tex;

/* Whether it was made smaller as it was read, so a larger read shows more */
static inline bool album_tex_cut(const album_tex *x)
{
	return x->w >= x->side || x->h >= x->side;
}

typedef struct album_state {
	app *a;
	album_reader *rd;             /* the card, while it is read (src/album_read.h); NULL after */
	unsigned rd_at;
	alb_item *it;                 /* the card's pictures, the newest first */
	int n;
	alb_item *del;                /* Recently Deleted */
	int ndel;
	alb_album al[ALBUM_ALBUMS];
	char al_name[ALBUM_ALBUMS][128];
	int nal;

	int tab;                      /* ALBUM_TAB_* */
	int open;                     /* the album that is open: its place in al; -1 for none */
	/* What is in sight. Pictures: each a place in `it` (in `del` when
	 * list_del). The Albums tab: nothing here, the albums are al's. */
	int *list;
	int nlist;
	bool list_del;
	unsigned list_no;             /* another each time a list under the viewer was made again (imm_pass) */
	bool list_imm;                /* each a place in the server's list (src/album_immich.h) */
	char focus_id[256];           /* the photo in focus as the server's news came (imm_pass) */
	struct album_immich *im;      /* the Immich tab's own, NULL until it was opened */
	alb_layout lay;
	album_tex *tex;               /* one a cell of the layout */
	int ntex;
	unsigned asked_gen;           /* the workers' texload_gen the asked ones were asked under */
	album_tex *cov;               /* the Albums tab: a game's cover for its album's corner, one an album */
	SDL_Texture *art[4];          /* the pixel art of Favorites, Pictures, Recently Deleted and All Photos, made when first drawn */
	int win_first, win_last;      /* the cells that had a texture's turn last frame */
	bool said_read;               /* "in sight read" was logged for this list */

	int cur;                      /* the focused cell */
	int top_from, top_to;         /* the scroll, gliding */
	unsigned top_at;
	float ring_from[4], ring_to[4];
	unsigned ring_at;
	int keep_cur[ALBUM_TABS], keep_top[ALBUM_TABS];   /* each tab's place while another is up */
	bool oldest;                  /* Sort By: Oldest First */
	int zoom;                     /* the grid's (src/albumgrid.h's ALB_ZOOMS) */
	int tile_side;                /* what a cell's picture is read at in this list */
	/* A zoom's move: the cells grow or shrink about the focused one, from
	 * `zoom_s` times their size, its middle going from here (the window's
	 * units) to its place */
	float zoom_s, zoom_x, zoom_y;
	unsigned zoom_at;
	abk_keys keys;                /* the shortcuts */
	bool show_asked;              /* Play Slideshow, picked in the menu */
	/* The focused picture's words, made when the focus moves */
	int words_for;
	char name[192], facts[224];
	unsigned name_at;             /* when it took the focus: a long name's slide starts there */
	/* The viewer's picture (src/album_view.c), read at the panel's size:
	 * the place it is of, -1 for none */
	album_tex view;
	int view_for;
	int view_side;                /* what it was last asked at */
	/* Play Game, picked in the viewer: the page closes and starts it */
	int play_shelf, play_game;
	/* Use as Cover wrote one: the shelves' cards are made again at the end */
	bool covers_changed;
} album_state;

/* The picture at place `i` of what is in sight */
alb_item *album_imm_item(const album_state *st, int i);
static inline alb_item *album_at(const album_state *st, int i)
{
#ifdef ZYPEROS_DESK
	/* A place outside the list is a mistake wherever it comes from, and on
	 * a computer it stops there, for every walk and shot to find */
	if (i < 0 || i >= st->nlist) {
		fprintf(stderr, "album: place %d of a list of %d\n", i, st->nlist);
		abort();
	}
#endif
	if (st->list_imm) return album_imm_item(st, st->list[i]);
	return st->list_del ? &st->del[st->list[i]] : &st->it[st->list[i]];
}

/* Shared by the two screens (src/album_screen.c has them) */
void album_words(album_state *st, const alb_item *it, char *name, size_t nn, char *facts, size_t fn);
void album_path(const alb_item *it, char *out, size_t n);
/* A picture read now, on this thread, no larger than `max_side`, or below 0
 * for a tile of that side (albumfit_tile): for a shot, where no worker runs. NULL when it cannot be read. */
SDL_Texture *album_load_now(SDL_Renderer *r, const char *path, int max_side, int *w, int *h);

/* How the headings of the list in sight group: the zoom's, but a month
 * each for the server's photos as it ships (a library of years) */
static inline alb_group album_group(const album_state *st)
{
	return st->tab == ALBUM_TAB_IMMICH && st->zoom == ALB_ZOOM_SHIPS ? ALB_G_MONTHS : (alb_group)st->zoom;
}

/* The page's own, for its viewer */
bool pictures_in_sight(const album_state *st);
/* The art workers' finished pictures, taken */
void album_tick(album_state *st);
/* Before a picture is asked for: what was asked under a texload_bump since is
 * asked for again */
void album_ask_again(album_state *st);
/* The page's focus on place `to`, at rest */
void album_focus(album_state *st, int to);
/* The page drawn, and where place `i` is on the screen then */
void album_draw_page(album_state *st);
SDL_Rect album_cell_on_screen(const album_state *st, int i);
/* Place `i`'s picture cut to `dst`, or its plate while it is not read */
void album_tile_draw(album_state *st, int i, const SDL_Rect *dst);
/* The play mark, a triangle `h` units tall from `x`, its middle at `cy` */
void album_play_mark(SDL_Renderer *r, float x, float cy, float h, SDL_Color c);
/* The game a screenshot or a recording is of, where it is on the card: its shelf and
 * its place among the shelf's games. False when it is not there. */
bool album_game_of(album_state *st, const alb_item *it, int *shelf, int *game);
/* What X, Y and the sheet's rows do to the picture at place `at`. Each is
 * heard and says what it did or why it could not; the list changes in
 * memory and the card is not read again. True when it was done. album_do_forever asks first. */
bool album_do_delete(album_state *st, int at);
bool album_do_restore(album_state *st, int at);
bool album_do_forever(album_state *st, int at);
bool album_do_fav(album_state *st, int at);
bool album_do_cover(album_state *st, int at, int shelf, int game);

#endif
