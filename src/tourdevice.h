/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_TOURDEVICE_H
#define ZYPEROS_TOURDEVICE_H

/* The handheld beside each lesson of the tutorial (DESIGN.md 11.10, "The
 * handheld"): the handheld the tutorial is running on, drawn from its
 * model (src/device/td_model.h; the GKD Pixel 2's has the landing page's
 * millimetres, design/tools/build-pixel2-model.py's, the TrimUI Brick's its
 * published outline's), turned to the side its
 * lesson's key is on, with that key lit and pressing with the glyph. Drawn in code from the theme's roles, from the tutorial's
 * state and the clock alone, into a small texture kept while it does not
 * change (tourdev_make), where the renderer can.
 *
 * My pick in the tutorial-buttons lab, 2026-11-05: "Turns to the key"
 * (DESIGN.md 11.10). */

#include <SDL.h>
#include <stdbool.h>
#include <stdint.h>

#include "device/td_model.h"   /* td_model: the handheld drawn, its keys' places */
#include "tdkey.h"   /* td_key: the keys of the handheld a pose can light */
#include "tour.h"

/* The handheld as anyone can draw it: which (`model`, NULL draws nothing),
 * where (the middle, in screen units), how big (screen units a millimetre),
 * how far turned (degrees, 0 front, 52 the side), how far tilted back
 * (degrees, 0 level, more than 0 shows its top: the view from a little
 * above), at `op` of its opacity, with each key lit `on` and pressed `press`
 * from 0 to 1, the d-pad's arms pressed (up, down, left, right), whether the
 * side's tabs stand out of the edge, and their ring. Clear it whole before
 * filling it, so two poses compare as bytes. */
typedef struct {
	const td_model *model;
	float cx, cy, scale, deg, pitch, op;
	float on[TD_KEYS], press[TD_KEYS];
	float arm[4];
	bool tabs;
	float tab_ring;
	/* Where each stick is pushed, left then right: across (right more than
	 * 0) and down (more than 0), -1 to 1; its cap goes that way in its well
	 * (Developer Tools' button test). 0 for a stick at rest */
	float stick[2][2];
} td_pose;

/* A texture one place keeps the handheld in while its pose does not change.
 * Zero it before first use, then set `box`, the screen rectangle it covers
 * (its size is the texture's). `can` is 0 not tried yet, 1 the renderer can
 * keep, -1 it cannot. `look` is the theme's colors the texture holds. */
typedef struct {
	SDL_Texture *tex;
	SDL_Rect box;
	td_pose kept;
	bool ok;
	int can;
	unsigned look[15];
} td_keep;

/* Draws the handheld in pose `p`: copies `k`'s texture if it holds `p` in
 * the theme in force, else draws `p` into the texture (the render target,
 * color and blend come back after) and copies that, or, where the renderer
 * cannot keep, draws it straight to the screen. */
void td_draw(SDL_Renderer *r, td_keep *k, const td_pose *p);

/* Draws `p` into `k`'s texture if it holds something else, and nothing on
 * the screen: the render target's switch, without the copy. A caller about
 * to clip calls it first, so the td_draw after it only copies and the clip
 * holds (a switch of the render target drops the clip). */
void td_make(SDL_Renderer *r, td_keep *k, const td_pose *p);

/* Lets `k`'s texture go; `k` can be used again after */
void td_keep_free(td_keep *k);

/* The view of `m` that shows the keys `keys` (1u << td_key), as the
 * tutorial turns to a lesson's ("Turns to the key"): tilted back for the top
 * edge's, turned round for a back ledge's, to the side a side key is on,
 * front for the front's. Its turn and tilt; its size is the tutorial's */
td_view td_view_for(const td_model *m, unsigned keys);

/* Where key `k` of `p`'s model is on the screen, as `p` draws it: a box
 * about the key's face. A key on the front only, and only while the front
 * shows; false otherwise */
bool td_key_spot(const td_pose *p, td_key k, SDL_FRect *out);

/* The screen rectangle `p` reaches, measured without drawing: every vertex
 * of every shape, a halo's faint outer edge too. w and h are -1 when it
 * draws nothing (fully faded). */
void td_bounds(const td_pose *p, SDL_FRect *out);

/* Whether `p` stays inside `box`, a kept texture's, on the screen (off it
 * nothing shows); if not, says so on stderr ("HANDHELD-BOX: `what` ...")
 * for the shot checks. Grows `reach` (w -1 empty), when given, to what it
 * reaches, from the box's corner. */
bool td_box_holds(const char *what, const td_pose *p, SDL_Rect box, SDL_FRect *reach);

/* How far right the lesson block - stage, check, glyph, title and lines -
 * moves to make room for the handheld, in units. */
#define TOURDEV_SHIFT 144

/* The handheld's column in the launcher's 1024x768 units: from 8 in from the
 * left edge to 16 short of the stage, and from under the progress strip to
 * over the lesson's title, as the longest titles start under it. A wider
 * canvas widens it by its whole difference.
 * Every handheld is drawn as large as its column holds (tourdev_fit): what
 * its views reach (its model's keep_tour) is scaled to fill it, one factor
 * for all its views, and stands in the column's middle. */
#define TOURDEV_COL_X 8
#define TOURDEV_COL_Y 52
#define TOURDEV_COL_W 352
#define TOURDEV_COL_H 464

/* The middle the models' keep_tour boxes are measured about */
#define TOURDEV_X 138
#define TOURDEV_Y 262

/* Whether `t`'s lessons show the handheld: where tour_start was given the
 * device's model (dev_tutorial_model: the Pixel 2's, the Brick's), and in
 * a lesson.
 * Elsewhere none, and the block stays in the middle. */
bool tourdev_shown(const tour *t);

/* Draws the handheld for `t` at `now`, at `op`, into its kept texture if it
 * changed since. Call it before anything is drawn to the screen in a frame:
 * it draws into a render target and gives the screen back after. */
void tourdev_make(SDL_Renderer *r, const tour *t, uint32_t now, float op);

/* The handheld for `t` at `now`, at `op` of its opacity (the first lesson's
 * fade; it stays on through the others): the kept texture if tourdev_make
 * made it for this view, else drawn. Nothing outside a lesson. */
void tourdev_draw(SDL_Renderer *r, const tour *t, uint32_t now, float op);

/* Lets the kept texture go, with the tutorial's (tour_draw_free) */
void tourdev_free(void);

/* Another device beside the handheld, drawn in the handheld's own art (the
 * same eye, faces, edges and theme roles): a friend's phone, or a computer
 * (a laptop, open), for Player 2's page (DESIGN.md 11.43). Where (the
 * middle), how big (screen units a millimetre), how far turned and tilted,
 * as a td_pose; `on`, its screen lit with the play page on it (res/web/play),
 * else dark. The phone is a small one's measures (64 x 131.5 mm); the
 * laptop is half a 13-inch one's. */
typedef enum { TD_PEER_PHONE, TD_PEER_LAPTOP } td_peer_kind;

typedef struct {
	td_peer_kind kind;
	float cx, cy, scale, deg, pitch;
	bool on;
} td_peer;

/* Draws it, straight to the render target: some 200 points, no kept texture */
void td_peer_draw(SDL_Renderer *r, const td_peer *o);

/* The screen rectangle it reaches, measured without drawing */
void td_peer_bounds(const td_peer *o, SDL_FRect *out);

/* The key that opens MENU on every drawing of the handheld (the tutorial's,
 * the Controls tab's): TD_MENU, or the player's MENU Button's (TD_R3, TD_L3,
 * TD_SELECT; src/menubutton.h). And `keys` (1u << TD_*) with MENU's bit
 * moved onto it. */
void tourdev_menu_key(td_key k);
unsigned tourdev_menu_bits(unsigned keys);

/* Measures model `m`'s handheld in every lesson of the tutorial and every
 * frame of the turn into it, with either brightness chord, against its kept
 * texture's box (td_box_holds): the count out of it, and in *measured how
 * many were measured (none for no model). For --handheld-box. */
int tourdev_box_check(const td_model *m, int *measured);

/* Where each key shows, as the drawing puts it, for the shot checks
 * (--tour-ids): with `on`, every key's own shapes are drawn in a color of
 * its own (td_id_color of its td_key), MENU's three dots in one each
 * (TD_ID_DOT up the key), and the rest of the handheld, the rings over it
 * all, in one more, opaque and with no halo. So in such a frame a key's
 * color is where its own face shows, whatever turned, hid or ringed it. */
enum { TD_ID_DOT = TD_KEYS, TD_ID_REST = TD_KEYS + 3, TD_IDS };
void td_ids(bool on);
unsigned td_id_color(int id);   /* 0xRRGGBB */

#endif
