/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_PIXVINYL_H
#define ZYPEROS_PIXVINYL_H

/* MP4's Vinyl in pixel art (DESIGN.md 11.64, 2026-12-22: every look in the
 * Cassette's hand): src/vinyl.h's turntable, its millimetres and its
 * tonearm's geometry, drawn on the Cassette's grid of cells (src/pixtape.h)
 * by its rules: one dark outline cell round each part, a lighter tone along
 * its top and left and a darker one along its foot and right, flat tones,
 * an ordered dither where the smooth drawing has light, no soft edge.
 *
 * A cell is PV_CELL units, the design's grid, and a unit of vinyl.h's
 * drawing is a unit here, so the record is 53 cells across on its platter
 * of 56.
 *
 * What does not turn is made once, a cell a texel: the platter, the
 * record's face (its grooves as rings of two tones a cell wide, the gaps
 * between the album's songs dark, the light on it two wedges of a lighter
 * tone in a dither), the tonearm's base; and what goes over the label, its
 * edge and the spindle. The tonearm is a picture of cells turned on its
 * pivot. A frame is drawn into a stage of cells and the stage copied to the
 * screen a cell a block (nearest), so what turns - the label, which is the
 * cover, and the tonearm - lands on the grid as the rest is: nothing is
 * drawn on the CPU in a frame. */

#include <SDL.h>
#include <stdbool.h>

#include "design.h"

#define PV_CELL  DS_GRID
/* The stage, in cells, and the record's middle in it: the platter with a
 * cell round it, and the room the tonearm's base and its counterweight
 * take up and right of it */
#define PV_W     66
#define PV_H     62
#define PV_CX    29
#define PV_CY    33

typedef struct {
	SDL_Texture *still, *top, *arm, *stage;
	ds_rgb raised, edge, ground;     /* what it was drawn for */
	bool dark;
	unsigned vinyl;
	int tracks;
	bool made;
} pv_tex;

/* The textures for the theme and the record (`vinyl` its color, `tracks`
 * the album's songs), made again only when one of them changes */
bool pv_ready(SDL_Renderer *r, pv_tex *t, const ds_theme *th, bool dark, unsigned vinyl, int tracks);
void pv_free(pv_tex *t);

/* One frame, the record's middle at (cx, cy) units, which are on the grid:
 * `cover` the label (NULL: the vinyl's own), turned `ang` degrees
 * clockwise; the tonearm at `arm_deg` (src/vinyl.h's vin_arm_angle) */
void pv_draw(SDL_Renderer *r, pv_tex *t, int cx, int cy, SDL_Texture *cover, float ang, float arm_deg);

/* The still cells, for a check: PV_W x PV_H RGBA bytes */
bool pv_cells(const ds_theme *th, bool dark, unsigned vinyl, int tracks, unsigned char *out);

#endif
