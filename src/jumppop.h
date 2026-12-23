/* SPDX-License-Identifier: GPL-3.0-only */
/* A jump's letter (DESIGN.md 11.39; my pick in the All Games lab, "the
 * letter shows as it jumps", and on every shelf since 2026-12-22): the
 * initial a letter jump lands on, big on a **surface** slab over the shelf's
 * art (the List's picture, the covers), never over the names, for
 * letter-hold, then gone in fade-out. A jump held, or the next one while it
 * is up, changes its letter where it stands. On All Games
 * (11.88) also the initial a held list runs through once it goes faster than
 * its first pace, and in its System order, where a jump goes a system at a
 * time, the system's short name instead. Nothing per frame once it has
 * gone. */
#ifndef ZYPEROS_JUMPPOP_H
#define ZYPEROS_JUMPPOP_H

#include <SDL.h>
#include <stdbool.h>
#include <stdint.h>

#include "design.h"

/* The slab's side for a letter, and its height for a system's name, with
 * the words' sizes: the title face at JP_LETTER_PT, or at JP_NAME_PT */
#define JP_SIDE      176
#define JP_NAME_H    (DS_GRID * 16)
#define JP_LETTER_PT 112
#define JP_NAME_PT   DS_TYPE_TITLE
#define JP_NAME_PAD  (DS_GRID * 4)
/* Its size as it comes in, of its own: a panel's opening (DESIGN.md 8.2) */
#define JP_FROM      0.96f

/* `text` shown from `now`, in the place of the one that is up if one is; a
 * system's name with `name` */
void jumppop_show(const char *text, bool name, uint32_t now);
/* Shown from `now` instead, when it is on: a shot's clock starts after the
 * presses it is given (src/shots.c) */
void jumppop_again(uint32_t now);
/* Gone at once: the shelf left, a menu over it */
void jumppop_hide(void);
/* Whether it is on the screen at `now` */
bool jumppop_on(uint32_t now);
/* Drawn with its middle at (cx, cy); the ms until it next changes, or
 * UINT32_MAX when it is not on */
uint32_t jumppop_draw(SDL_Renderer *r, int cx, int cy, uint32_t now);

#endif
