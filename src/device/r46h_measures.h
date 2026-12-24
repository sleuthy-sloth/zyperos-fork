/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_R46H_MEASURES_H
#define ZYPEROS_R46H_MEASURES_H

/* The R46H's measures, in millimetres from the body's middle (x right, z
 * up; a depth from the middle of its thickness, the front negative): the
 * one place its drawing (r46h_model.c) and its art (src/tourdevice.c,
 * LAND_R46H) read them from. No R46H has been measured with calipers or a
 * tape yet: every number here is an ESTIMATE from published photos, each
 * says which, and a volunteer with calipers replaces one and says so
 * beside it.
 *
 * The front's places are from the maker's straight view of the front of a
 * clear black one, 936 px across, so 5.778 px a millimetre at the width
 * below: its outline, its glass, its keys and its sticks, each to a pixel or
 * two (0.3).
 *
 * The scale: two straight-down photos of an R46H beside an R36H, whose
 * measures are a tester's tape's (r36h_measures.h): their backs side by
 * side, and their fronts. The R36H's glass (74.5 x 58.8) maps the photo of
 * the fronts onto millimetres (a plane's perspective from its four
 * corners), and the R36H's body, 144.9 x 71.8, mapped the same way, says
 * how far that map is off (3 % narrow, 2 % tall), which the width is
 * corrected by. The photo of the backs gives the R46H's width again
 * (161.5) and its grips against its middle; a photo of its bottom edge
 * straight on gives its depth and its ports, scaled to its width; one of its
 * top edge its keys there. The maker's listings give no measures: a 4.0 in
 * 4:3 panel, 1024x768 (board HL-R46H-V20), and a 3000 mAh battery on the
 * label on its back. */

/* ---- The body ------------------------------------------------------------ */
/* 162 across (161.5 from the backs, 162.4 from the fronts, 165 from its
 * ports' spacing if they are the R36H's), 78.5 tall at the grips (78.3 in
 * the straight view), 74.4 between them, 21 deep (the bottom edge's photo, 20.4 at its middle, 22 at the
 * grips: one depth here) */
#define R46H_BODY_W     162.0f
#define R46H_BODY_H      78.5f
#define R46H_DEPTH       21.0f
/* Its corners: the top ones 16 round (17 with L1 and R1 on them); the
 * grips' at the bottom rounder, not one circle: 18, so the speaker's slots
 * under the grips stay on the flat of the bottom edge. Between the grips the
 * top edge is 1.0 lower than over them (50 each side of the middle) and the
 * bottom edge 2.9 higher (45 each side): not in the launcher's drawing, whose
 * outline stays one convex shape; tools/build-r46h-model.py has both */
#define R46H_CORNER      16.0f
#define R46H_GRIP_CORNER 18.0f

/* ---- Front, from the maker's straight view ------------------------------- */
/* The glass, the black of it: 87.9 x 67.3, 3.6 under the top edge, its
 * middle 1.0 over the body's */
#define R46H_GLASS_W     87.9f
#define R46H_GLASS_H     67.3f
#define R46H_GLASS_Z      1.0f
/* The keys' columns 62.8 out from the middle (the d-pad -62.6, A B X Y's
 * middle 62.7, the sticks -62.6 and 63.2); the d-pad level with A B X Y,
 * 10.1, the sticks under them, -16.6 */
#define R46H_KEYS_X      62.8f
#define R46H_ROW_HI_Z    10.1f
#define R46H_ROW_LO_Z   -16.6f
/* The d-pad, 22.2 across, its arms 7.2 wide */
#define R46H_DPAD_R      11.1f
#define R46H_DPAD_ARM     3.6f
/* A B X Y about their middle, each 7.8 from it; their caps 7.6 across */
#define R46H_FACE_D       7.8f
#define R46H_FACE_R       3.8f
/* SELECT and START, round keys 6.0 across beside the glass's top corners,
 * 54.1 out and 27.0 up; the words printed outside them */
#define R46H_SELSTART_X  54.1f
#define R46H_SELSTART_Z  27.0f
#define R46H_SELSTART_R   3.0f
/* The sticks' wells, 22.8 across; their caps 13.6 */
#define R46H_STICK_WELL  11.4f
#define R46H_STICK_CAP    6.8f

/* ---- Top (as the front faces you, left to right) ------------------------- */
/* L2 and R2 from the straight view, 50.8 to 60.0 out; L1 and R1 outside
 * them, from 61.2 round the corners to 80.4 */
#define R46H_L1_X        70.8f
#define R46H_L1_R         9.6f
#define R46H_L2_X        55.4f
#define R46H_L2_R         4.6f
/* The keys between them from one photo of the edge, scaled so that L2 and R2
 * in it stand where the straight view has them (0.937 of its scale at the
 * body's width, the corners being further from the camera). */
/* POWER and RESET left of the middle, pills 8.3 long; the volume a rocker
 * right of it, 17.2 long about 23.7: VOL- its left half, VOL+ its right,
 * each 8.6 long */
#define R46H_POWER_X    -28.8f
#define R46H_POWER_R      4.15f
#define R46H_RESET_X    -18.0f
#define R46H_RESET_R      4.15f
#define R46H_VOLDN_X     19.4f
#define R46H_VOLUP_X     28.0f
#define R46H_VOL_R        4.3f
/* The shoulders 9.1 deep across the edge, the pills 4.8, each about its
 * middle */
#define R46H_SHOULDER_D   9.1f
#define R46H_PILL_D       4.8f

/* ---- Bottom edge, from one photo of it straight on -------------------- */
/* As the front faces you, left to right: a speaker's slots at each end,
 * 13.6 long at -58 and +58, under the grips (their places in the
 * straight view); the OTG USB-C; the TF1-OS
 * slot; the headphone jack; the TF2-GAME slot; the DC USB-C. The ports
 * stand where the R36H's do, within 1 (the same board's) */
#define R46H_GRILLE_X    58.0f
#define R46H_GRILLE_W    13.6f
#define R46H_OTG_X      -32.5f
#define R46H_DC_X        31.8f
#define R46H_USBC_W       8.3f
#define R46H_USBC_H       3.2f
#define R46H_TF1_X      -15.8f
#define R46H_TF2_X       15.7f
#define R46H_TF_W        12.0f
#define R46H_TF_H         1.6f
#define R46H_JACK_X      -0.4f
#define R46H_JACK_D       5.0f

/* ---- GUESSED -------------------------------------------------------------- */
/* Not in any photo well enough: the lit screen (the 4.0 in 4:3 panel's
 * 81.3 x 61.0, centred in the glass), and how far the top keys stand out
 * of the edge (the R36H's guesses) */
#define R46H_SCREEN_W    81.3f
#define R46H_SCREEN_H    61.0f
#define R46H_SHOULDER_RISE 1.0f
#define R46H_PILL_RISE    0.8f

#endif
