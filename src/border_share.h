/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_BORDER_SHARE_H
#define ZYPEROS_BORDER_SHARE_H

/* The pictures of Border's Your Own (src/border.h) for File Transfer's page
 * (src/hare.h's hare_set_borders, DESIGN.md 11.15 and 11.59): what each
 * system has, a picture to look at, one put in and one taken off.
 *
 * A picture goes in only when it fits this handheld's screen
 * (border_png_fit): the page looks first, and this again before the card is
 * written, since the page is only a browser. It is written as
 * Borders/<the system's folder>/Border.png, or over the file there is, so
 * the one put in is the one shown; NextUI's Overlays are read and never
 * changed. No SDL and no app: tools/portal-serve.c serves it too. */
#include "border.h"

typedef struct {
	char name[64], folder[64], tag[16], icon[32];   /* icon: /icons/<it>.png */
	int  x, y, w, h;    /* where its games stand on the screen; w 0 when none was played yet */
	bool room;          /* its display mode leaves room, so a border shows */
} border_sys;

/* The card, the screen's size and the systems, copied. `placed` hears a
 * system's border put in: it turns Your Own on for it. */
void border_share_begin(const char *card, int w, int h, const border_sys *sys, int n, void (*placed)(const char *tag));
void border_share_end(void);

/* hare_set_borders's four. The list: {"w":640,"h":480,"items":[{"f":"Game
 * Boy","n":"Game Boy","i":"GB","g":[160,96,320,288],"room":true,"pic":
 * "1766530000-48210","own":true}]}: "pic" only where there is a picture,
 * another word when it is another; "own" false for NextUI's. */
char *border_share_list(size_t *len, char *why, size_t wn);
int   border_share_open(const char *folder);
bool  border_share_place(const char *folder, const char *from, char *why, size_t wn);
bool  border_share_remove(const char *folder, char *why, size_t wn);

#endif
