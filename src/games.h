/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_GAMES_H
#define ZYPEROS_GAMES_H
#include "coverflow.h"
#include "keyhints.h"
#include "rowmotion.h"
#include <stdint.h>
#define GAMES_WINDOW ROW_SLOTS
#define GAMES_COVER_W 384
#define GAMES_COVER_H 328

typedef struct {
    row_motion motion;
    bool initialized;
    int count,cursor,direction;
    float from,target;
    uint32_t moved;
} games_row;
typedef struct { int item; float offset,alpha; } games_slot;
typedef struct {
    const char *system,*title,*played;
    /* The focused game's own system, on a shelf of many systems' games
     * (Favorites): first on the line under its name (2026-11-07: on
     * Favorites, the system under the game's name). NULL on a console's own shelf, where the heading says it. */
    const char *origin;
    /* The game under the cursor is a favorite: a heart before its name.
     * False on Favorites, where every game is one. */
    bool favorite;
    int count,cursor,earned,total;
    bool has_achievements,resumable;
    const char *cheats;  /* "2 cheats on" (src/cheats_screen.h), NULL or "" for none */
    /* The focused entry is PortMaster while it is not on the card
     * (src/pminstall.h): A says Install, and the line under its name
     * that it is not installed */
    bool install;
    /* The firmware the focused game needs and the card lacks, in
     * **warning** first on the line under its name ("Needs disksys.rom in
     * Bios"); NULL or "" for none */
    const char *needs;
    /* Splore's entry on the PICO-8 shelf (src/pico8.h): while your PICO-8 is
     * not on the card, A says How to Add and the line Not installed
     * (`howto`); once it is, A says Open (`opens`). Neither resumes. */
    bool howto, opens;
    /* The focused game's video snap (src/snapshelf.h), or NULL: its picture,
     * its shape, and how far the cover has turned into it, 0 to 1. */
    SDL_Texture *snap;
    int snap_w,snap_h;
    /* The part of its texture the picture is in (snapv_texture's src); none
     * drawn from the whole */
    SDL_Rect snap_src;
    float snap_k;
    /* How far the wait before that snap has gone, 0 to 1, drawn as a bar
     * under the focused cover (DESIGN.md 11.19). 0 or less draws none, so a
     * shelf that never asks about snaps leaves it out by saying nothing. */
    float snap_wait;
    /* The focused card with no art as the row stops on it (src/focusfx.h):
     * the light's way across it, 0 to 1 (0 or less none), and its sharp
     * card over it, `sharp_k` of the way in (NULL none) */
    float sheen;
    SDL_Texture *sharp;
    float sharp_k;
    /* Whether item `i` has a video snap, for the mark on its cover; NULL for
     * none at all. Asked with games_draw's ctx. */
    bool (*snap_of)(void *ctx,int i);
    /* The badge on item `i`'s cover (src/artbadge.h), or AB_NONE; NULL for
     * none on any. Asked with games_draw's ctx, for every cover drawn, every
     * frame, so a favorite set on the details page shows the next frame. */
    int (*badge_of)(void *ctx,int i);
    /* All Games (DESIGN.md 11.88): entry i's system's short name, its pill
     * on the card's art in the badge's place (src/artbadge_draw.h) and at
     * the List's row end; NULL, or NULL for i, for none */
    const char *(*label_of)(void *ctx, int i);
    /* The focused entry is a folder of games (src/shelfdir.h) holding this
     * many: A says Open, the line under its name its count, and there is
     * no X or Y. 0 for a game. */
    int folder;
    /* The shelf shows a folder of its games, not its top: B says Back */
    bool inside;
    /* A shelf of another kind's own words (MP4's albums, DESIGN.md 11.67):
     * A's word for the focused entry, and the foot's hints whole; NULL and
     * 0 for a games shelf's */
    const char *a_word;
    const key_hint *foot;
    int nfoot;
    /* The focused game is a second card's while its card is out (DESIGN.md
     * "A second card"): A's word is "Play (card out)", and its hint moves
     * left as far as the word needs to end at the page's margin */
    bool grey;
} games_info;
void games_reset(games_row *row,int cursor,int count,uint32_t now);
void games_select(games_row *row,int cursor,int count,int direction,uint32_t now);
float games_position(const games_row *row,uint32_t now);
bool games_moving(const games_row *row,uint32_t now);
int games_slots(const games_row *row,uint32_t now,games_slot slots[GAMES_WINDOW]);
SDL_FRect games_cover_rect(int width,int height,float offset);
/* A cover's four corners on screen at `offset`, turned as the row turns it
 * (top left, top right, bottom right, bottom left), and how much of it shows */
void games_cover_corners(int width,int height,float offset,SDL_FPoint q[4],float *alpha);
/* The shelf's page, laid out by rules (src/ds/flex.h): the system's line,
 * the covers' band, the name's block and the keys on every screen's foot,
 * between the page's margins. The list and the grid share its line and its
 * keys, so turning View over moves nothing but the middle. */
typedef struct { SDL_Rect sys, covers, title, keys; } shelf_frame;
shelf_frame games_frame(void);
/* No I/O: the caller supplies cached facts and its existing worker-backed textures. */
uint32_t games_draw(games_row *row,SDL_Renderer *r,const games_info *info,
                    cf_tex_fn texture,void *ctx,uint32_t now,uint32_t title_phase);
#endif
