/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_R36HPROMAX_MEASURES_H
#define ZYPEROS_R36HPROMAX_MEASURES_H

/* The R36H Pro Max's measures, in millimetres from the body's middle (x
 * right, z up; a depth from the middle of its thickness between the grips,
 * the front negative): the one place its drawing (r36hpromax_model.c), its
 * art (src/tourdevice.c, LAND_R36HPROMAX) and its 3D model
 * (tools/build-r36hpromax-model.py) take them from. No unit has been
 * measured with calipers yet: every number here is an ESTIMATE from the
 * maker's six straight views of the white one with red keys, and a
 * volunteer with calipers replaces one and says so beside it.
 *
 * The scale: the six views are all to one scale (the front's height is the
 * sides', its width the top's and the bottom's), 3.552 pixels a mm by the
 * listings' width, 172 mm. Its listings: "about 172 x 83 mm" on two, "about
 * 17.5 x 8 x 3 cm" on a third, 213 to 215 g. The views make the body 79.8
 * tall and, from the sticks' caps to the grips' backs, 27.8 deep. */

/* ---- The body ------------------------------------------------------------ */
/* 172 across (the listings), 79.8 tall, 17.0 deep between the grips and
 * 24.4 at them (the top's and the bottom's views agree) */
#define R36HPROMAX_BODY_W     172.0f
#define R36HPROMAX_BODY_H      79.8f
#define R36HPROMAX_DEPTH       17.0f
#define R36HPROMAX_GRIP_DEPTH  24.4f
/* Its corners, wide at the top and rounder at the bottom; the sides bow out
 * a little between them, which the launcher's drawing leaves out */
#define R36HPROMAX_CORNER      27.0f
#define R36HPROMAX_GRIP_CORNER 21.0f

/* ---- Front --------------------------------------------------------------- */
/* The glass, 90.6 x 70.1, its middle on the body's and 1.7 over it */
#define R36HPROMAX_GLASS_W     90.6f
#define R36HPROMAX_GLASS_H     70.1f
#define R36HPROMAX_GLASS_Z      1.7f
/* The lit screen: the listings' 4.2 in at 4:3, 85.3 x 64.0, centred in the
 * glass. A photo of a purple one held straight on makes it 84.5 across by
 * the body's 172 */
#define R36HPROMAX_SCREEN_W    85.3f
#define R36HPROMAX_SCREEN_H    64.0f
/* The keys' columns 64.0 out (the d-pad -64.1, A B X Y's middle 64.0, the
 * sticks -64.1 and 64.0); the d-pad level with A B X Y, 11.8 up, the sticks
 * under them, 15.2 down */
#define R36HPROMAX_KEYS_X      64.0f
#define R36HPROMAX_ROW_HI_Z    11.8f
#define R36HPROMAX_ROW_LO_Z   -15.2f
/* The d-pad, 22.8 across, its arms 7.3 wide */
#define R36HPROMAX_DPAD_R      11.4f
#define R36HPROMAX_DPAD_ARM     3.65f
/* A B X Y about their middle, each 8.2 from it; their caps 7.5 across */
#define R36HPROMAX_FACE_D       8.2f
#define R36HPROMAX_FACE_R       3.75f
/* SELECT and START, round keys 6.2 across beside the glass's top corners,
 * at -57.5 and 57.7, 29.3 up. On the clear ones they are near-square, with
 * their words printed outside them; the white one's are round and bear a
 * mark */
#define R36HPROMAX_SELSTART_X  57.6f
#define R36HPROMAX_SELSTART_Z  29.3f
#define R36HPROMAX_SELSTART_R   3.1f
/* The sticks' wells, 22.2 across; their caps 15.4, 3.4 out of the face */
#define R36HPROMAX_STICK_WELL  11.1f
#define R36HPROMAX_STICK_CAP    7.7f
#define R36HPROMAX_STICK_OUT    3.4f
/* The two speakers, five slots each under the sticks, 60.4 either side and
 * 32.5 down: 2.56 apart, 3.9 tall and 0.8 wide, their feet 1.7 nearer the
 * middle than their heads */
#define R36HPROMAX_SLOTS_X     60.4f
#define R36HPROMAX_SLOTS_Z    -32.5f
#define R36HPROMAX_SLOT_STEP    2.56f
#define R36HPROMAX_SLOT_H       3.9f
#define R36HPROMAX_SLOT_W       0.8f
#define R36HPROMAX_SLOT_LEAN    1.7f
/* The light, 1.4 across, between the glass and the right stick */
#define R36HPROMAX_LIGHT_X     49.1f
#define R36HPROMAX_LIGHT_Z     -2.0f
#define R36HPROMAX_LIGHT_R      0.7f

/* ---- Top edge (as the front faces you, left to right) --------------------- */
/* L1 and R1 round the corners, from 54.2 out to 81.6, 0.9 proud of them, L2
 * and R2 right behind them: L1 2.2 to 7.4 behind the face, L2 10.1 to 20.6,
 * past the thin part's back */
#define R36HPROMAX_SHOULDER_X  67.9f
#define R36HPROMAX_SHOULDER_R  13.7f
#define R36HPROMAX_L1_Y0        2.2f
#define R36HPROMAX_L1_Y1        7.4f
#define R36HPROMAX_L2_Y0       10.1f
#define R36HPROMAX_L2_Y1       20.6f
#define R36HPROMAX_SHOULDER_RISE 0.9f
/* POWER and the reset key left of the middle, pills 7.8 long; VOL- and VOL+
 * right of it, 5.4 long; FN right of them, round, 3.6 across (the purple
 * one's marks: the power sign on the outer left key, - and + on the volume
 * keys, none on FN) */
#define R36HPROMAX_POWER_X    -38.5f
#define R36HPROMAX_POWER_R      3.9f
#define R36HPROMAX_RESET_X    -27.3f
#define R36HPROMAX_RESET_R      3.9f
#define R36HPROMAX_VOLDN_X     15.4f
#define R36HPROMAX_VOLUP_X     26.3f
#define R36HPROMAX_VOL_R        2.7f
#define R36HPROMAX_FN_X        39.3f
#define R36HPROMAX_FN_R         1.8f
/* The keys 3.8 deep, about the middle of the edge's depth */
#define R36HPROMAX_PILL_D       3.8f

/* ---- Bottom edge (as the front faces you, left to right) ------------------ */
/* DC, TF1-OS, the headphone jack, TF2-GAME, OTG, on a plate of their own;
 * DC and OTG stand the other way round from the R36H's and the R46H's */
#define R36HPROMAX_DC_X       -37.3f
#define R36HPROMAX_OTG_X       37.2f
#define R36HPROMAX_USBC_W       9.0f
#define R36HPROMAX_USBC_H       3.2f
#define R36HPROMAX_TF1_X      -18.2f
#define R36HPROMAX_TF2_X       17.3f
#define R36HPROMAX_TF_W        12.0f
#define R36HPROMAX_TF_H         1.4f
#define R36HPROMAX_JACK_X      -0.2f
#define R36HPROMAX_JACK_D       5.0f

/* ---- GUESSED -------------------------------------------------------------- */
/* No view shows it well enough: how far the top edge's keys stand out of it
 * (the R36H's guess) */
#define R36HPROMAX_PILL_RISE    0.8f

#endif
