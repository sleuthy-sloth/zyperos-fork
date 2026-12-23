/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_IMMICHPICS_H
#define ZYPEROS_IMMICHPICS_H

/* The server's photos, for Album's third tab (DESIGN.md 11.68, "The
 * photos"): its albums, one list of photos at a time, and their pictures,
 * asked of the server on a thread of its own and kept in
 * src/immichcache.h. The account is src/immichd.h's.
 *
 * A LIST COMES A PAGE AT A TIME, IMP_PAGE photos, by Immich's stable search
 * and never by its timeline requests, which its makers mark internal. The
 * next page is asked for as the cursor nears the end of what is there, so a
 * library of a hundred thousand photos costs what was scrolled through: 64
 * bytes a photo, IMP_MAX of them at most, and the reply of one page (about
 * 400 KB) while it is read.
 *
 * THE PICTURES. A server has a small one of each photo, 250 pixels a side and
 * too few for a tile of the grid's largest zoom, and a larger one, 1440. So
 * the larger one is what is asked for, always, and the small one for the tile
 * is made of it here, on the thread, while curl brings the next. The larger
 * ones are JPEG, or WebP where the server is set to make them so: that one is
 * made a JPEG here before it is kept, so what is kept, shown and saved to
 * Pictures/ is one kind and opens anywhere.
 *
 * Everything is let go while a game runs. */
#include "immich.h"
#include "immichcache.h"

#include <stdbool.h>
#include <stdint.h>

#define IMP_PAGE  250
#define IMP_MAX   100000
/* The pictures of one request, the nearest to the cursor first: few, so
 * that a cursor that moved on is soon followed */
#define IMP_BATCH 6
/* The most one of them may weigh */
#define IMP_FILE_MAX (8L * 1024 * 1024)
#define IMP_WANT  64

typedef enum {
	IMP_LOADING,       /* asked, and not here yet */
	IMP_HERE,
	IMP_SAVED,         /* no network, or no answer: what was kept */
	IMP_NOTHING        /* ...and nothing was */
} imp_state;

/* The tab is on the screen: the cache read, and the albums asked for */
void imp_open(void);
/* It is not any more. The list that was open is kept (its newest
 * IMC_LIST_MAX), as is when each picture was seen. */
void imp_close(void);
/* The launcher ends */
void imp_quit(void);
/* The account goes: the tab's list and its pictures are let go of, nothing of
 * them kept, and when it returns nothing touches their folder */
void imp_drop(void);
/* A network came, or the player asks again: what had no answer is asked
 * once more */
void imp_again(void);

/* The albums the player lets show, in the server's order; how many. `*gen`
 * is another number each time they changed. */
imp_state imp_albums(imm_album *out, int max, int *n, unsigned *gen);

/* A list begun, in place of the one before it */
void imp_list(imm_list kind, const char *album, bool oldest);
/* What came of it since the last call, `max` at most, for the page to put
 * after what it has; the page keeps the list. */
int imp_take(imm_photo *out, int max);
imp_state imp_list_state(bool *more);
/* The next page: the cursor nears the end */
void imp_more(void);
/* The list as the page has it, for a time with no network. Called as it is
 * left, with what imp_list began it with. */
void imp_keep(imm_list kind, const char *album, const imm_photo *p, int n);

/* This frame's pictures, the nearest to the cursor first, those that are
 * here left out by the caller (imc_has): asked in that order, whatever was
 * asked before */
void imp_want(const uint8_t (*id)[16], int n);
/* The viewer's: its larger copy, before any other. NULL for none. */
void imp_want_large(const uint8_t *id);
/* The server has none to give of it, or none that can be read */
bool imp_none(const uint8_t id[16]);
/* A picture landed since the last call: a redraw */
bool imp_landed(void);
/* No network, or the server does not answer: only what was kept shows */
bool imp_offline(void);
/* The card has no room for a picture (src/immichcache.h): none is asked for
 * till a list or the tab is opened again */
bool imp_full(void);

/* A shot's made-up photos */
void imp_shot(bool offline);

#endif
