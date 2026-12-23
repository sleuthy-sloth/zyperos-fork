/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_KBNAV_H
#define ZYPEROS_KBNAV_H

/* The on-screen keyboard's keys: where each one is, where the d-pad goes from
 * it, and what the action keys say (DESIGN.md 11.5).
 *
 * Four rows of ten keys, and under them the action row: shift, symbols,
 * space, delete and done, keys that do what X, Y, B and START do, for a
 * player who has not learned the buttons yet. The d-pad reaches the action
 * row as row 4 and leaves it by the column under a key's center, so where a
 * press goes depends on the layout - which is why the layout is here, beside
 * the moves, and src/keyboard.c draws from these numbers rather than its own.
 *
 * Split out of keyboard.c, the way sys_menu.c is out of main.c: no SDL here,
 * so tools/kbnav-check.c can hold every move without a window. */

#include <stdbool.h>

/* One key's press pop. Zero initialization is at rest. A fresh press starts
 * at 92%; a repeat during its return starts from the current scale. Each
 * press replaces the DS_MS_PRESS return on ds_out, never queues it. Times
 * use unsigned millisecond differences, so a wrapping monotonic clock is
 * valid. Sampling a completed pop clears it to rest. */
typedef struct {
	float from;
	unsigned started;
	bool active;
} kb_pop;

void kb_pop_press(kb_pop *p, unsigned now);
float kb_pop_scale(kb_pop *p, unsigned now);

#define KB_COLS 10
#define KB_ROWS 4                /* the grid: the digits and three more */
#define KB_ROW_ACTIONS KB_ROWS   /* the action row, under the grid */

/* The action row, left to right. Its column (in kb_move's `col`) is this. */
typedef enum {
	KB_ACT_SHIFT,     /* X */
	KB_ACT_SYMBOLS,   /* Y */
	KB_ACT_SPACE,
	KB_ACT_DELETE,    /* B */
	KB_ACT_DONE,      /* START */
	KB_ACTIONS
} kb_action;

/* The layout, in units, all of it on DESIGN.md 5's grid of 8: ten 72-unit
 * keys with 8 between them, 45 and 5 whole pixels on the Pixel 2, and the
 * action row the same width under them, a step further down so it reads as a
 * row of its own. An action key is two letters wide, so its edges are theirs. */
#define KB_KEY_W   72
#define KB_KEY_H   56
#define KB_KEY_GAP 8
#define KB_ACT_COLS 2            /* the letters an action key is as wide as */
#define KB_ACT_DROP 16           /* the grid's foot to the action row */
#define KB_KEYS_H  (KB_ROWS * KB_KEY_H + (KB_ROWS - 1) * KB_KEY_GAP + KB_ACT_DROP + KB_KEY_H)
#define KB_GRID_W  (KB_COLS * KB_KEY_W + (KB_COLS - 1) * KB_KEY_GAP)

/* Where action key `a` is: `x` from the grid's left edge, `w` wide. */
void kb_action_span(int a, int *x, int *w);

/* The grid column, and the action key, under `x` (from the grid's left
 * edge). A point in a gap belongs to the nearer of the two keys beside it,
 * and one off either end to the key at that end. */
int kb_col_under(int x);
int kb_action_under(int x);

/* (row, col) brought onto a key: a row above the digits or below the action
 * row to the nearer of the two, and a column to the nearest key of its row,
 * which in the action row is one of its five. kb_move does this first, and
 * the shot harness's selection comes through it. */
void kb_clamp(int *row, int *col);

typedef enum { KB_UP, KB_DOWN, KB_LEFT, KB_RIGHT } kb_dir;

/* One press of the d-pad from (row, col). Every edge wraps. In the action row
 * `col` is the kb_action; going up or down out of it lands on the grid column
 * under that key's center, and coming down into it (or up, round the wrap
 * from the digits) lands on the key under the column's center. */
void kb_move(int *row, int *col, kb_dir d);

/* Whether A, held, may repeat the action key it is on (delete, as B
 * repeats): only a hold that began with a press on that key. `armed` is the
 * answer from the frame before, `on` whether the selection is on the key this
 * frame, `pressed` and `down` A's state this frame. Moving off the key or
 * letting go ends it, and a thumb resting on A while the d-pad walks onto
 * delete never starts it. */
bool kb_hold_armed(bool armed, bool on, bool pressed, bool down);

/* Layers: 0 the letters, 1 the capitals, 2 the symbols. The layer X's key
 * (KB_ACT_SHIFT) or Y's (KB_ACT_SYMBOLS) goes to from `layer`; the other
 * actions keep it. */
int kb_layer_after(int layer, kb_action a);

/* A name's keyboard opens with Shift on for its first letter, as a phone's
 * does (a collection's name, 2026-11-19, the first): `*first` says that one-letter Shift is still waiting. The
 * layer after `c` is typed on `layer`: a letter typed under it goes back to
 * the letters, and the wait ends; anything else keeps both. A press of X or
 * Y ends the wait (kb_prompt), so a Shift chosen by hand stays, as always. */
int kb_layer_typed(int layer, bool *first, char c);

/* The word on action key `a` on `layer`: "OK", and what pressing Y does next,
 * so "abc" on the symbols. Shift, space and delete say "": each is drawn as a
 * mark (src/ds/glyph.h), the same in every language. */
const char *kb_action_label(kb_action a, int layer);

/* The button whose glyph the key carries, as printed on the handheld, or
 * NULL for space, which has none. */
const char *kb_action_button(kb_action a);

/* ---- the number pad (DESIGN.md 11.5) --------------------------------------
 *
 * A field that takes digits alone (the Link Cable's code) gets a phone's
 * keys instead of the whole keyboard: 1 2 3, 4 5 6, 7 8 9, and under them
 * delete, 0 and done, the two keys of the action row a number has. The same
 * panel, keys and buttons as the keyboard's, drawn by src/keyboard.c, in the
 * keyboard's own room: three keys a row across its width, so the title and
 * the field above them keep the room they have over the letters, and four
 * rows down the height of its five, so the panel is the keyboard's to the
 * unit. The keys are larger, so the gap is too: 12, which fills both ways.
 * Every edge wraps, as a list goes round. */
#define KP_COLS 3
#define KP_ROWS 4
#define KP_GRID_H KB_KEYS_H
#define KP_GAP (KB_KEY_GAP + KB_KEY_GAP / 2)
#define KP_KEY_W ((KB_GRID_W - (KP_COLS - 1) * KP_GAP) / KP_COLS)
#define KP_KEY_H ((KP_GRID_H - (KP_ROWS - 1) * KP_GAP) / KP_ROWS)
/* Where the pad opens: on 1, the first digit of every code */
#define KP_OPEN_ROW 0
#define KP_OPEN_COL 0

/* (row, col) brought onto the pad's four rows and three columns. */
void kp_clamp(int *row, int *col);

/* The key at (row, col), brought onto the pad: its digit, or '\0' for the
 * two action keys, with `*act` (when not NULL) KB_ACT_DELETE or
 * KB_ACT_DONE; KB_ACTIONS on a digit. */
char kp_key(int row, int col, kb_action *act);

/* One press of the d-pad: along a row and down a column, round at every
 * edge. */
void kp_move(int *row, int *col, kb_dir d);

/* Where key (row, col) is, from the pad's top-left corner. */
void kp_key_at(int row, int col, int *x, int *y);

/* Whether one more digit goes into a field of `places` digits (0: any
 * number) that holds `len`, in a buffer of `cap` bytes with its end. */
bool kp_room(int len, int cap, int places);

/* Whether done takes the field: every one of its places filled, or, with
 * none, whatever it holds. */
bool kp_done_ok(int len, int places);

/* The digits of `seed` alone, into `out` of `n` bytes, at most `places` of
 * them (0: as many as fit): what the pad opens on. Its length. */
int kp_digits(const char *seed, char *out, int n, int places);

#endif
