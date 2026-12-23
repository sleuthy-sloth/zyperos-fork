/* SPDX-License-Identifier: GPL-3.0-only */
/* The R36H Pro Max's 3D drawing as data (src/device/td_model.h), in
 * millimetres, from its measures (r36hpromax_measures.h says where each
 * comes from: the maker's six straight views, scaled by the listings'
 * width; no unit has been measured yet).
 *
 * A landscape body, 172 x 79.8 and 17.0 deep between its grips, its top
 * corners wide and its grips' a little less. On its front the glass; left
 * of it SELECT, a round key beside the glass's top corner, the d-pad, the
 * left stick under it; right of it START, A B X Y (A right, B bottom, X
 * top, Y left), the right stick under them. On the top edge, as the front
 * faces you: L1 round the left corner with L2 behind it, POWER, the reset
 * key (art only), VOL- and VOL+, FN, its MENU, a small round key, R1 round
 * the right corner with R2 behind it. Nothing on its sides or its back, so
 * every view but the top's is its front. The sticks are keys: pressed, they
 * are L3 and R3. Drawn by src/tourdevice.c's landscape art,
 * LAND_R36HPROMAX. No SDL. */
#include "td_model.h"
#include "r36hpromax_measures.h"
#include <stddef.h>

/* The top keys' tops: the edge and how far each stands out of it */
#define TOP_EDGE   (R36HPROMAX_BODY_H / 2.0f)
#define SHOULDER_Z (TOP_EDGE + R36HPROMAX_SHOULDER_RISE)
#define PILL_Z     (TOP_EDGE + R36HPROMAX_PILL_RISE)

static const td_part r36hpromax_parts[] = {
	{ TD_DPAD,   TD_FACE_FRONT, -R36HPROMAX_KEYS_X, R36HPROMAX_ROW_HI_Z, R36HPROMAX_DPAD_R },
	{ TD_A,      TD_FACE_FRONT,  R36HPROMAX_KEYS_X + R36HPROMAX_FACE_D, R36HPROMAX_ROW_HI_Z, R36HPROMAX_FACE_R },
	{ TD_B,      TD_FACE_FRONT,  R36HPROMAX_KEYS_X, R36HPROMAX_ROW_HI_Z - R36HPROMAX_FACE_D, R36HPROMAX_FACE_R },
	{ TD_X,      TD_FACE_FRONT,  R36HPROMAX_KEYS_X, R36HPROMAX_ROW_HI_Z + R36HPROMAX_FACE_D, R36HPROMAX_FACE_R },
	{ TD_Y,      TD_FACE_FRONT,  R36HPROMAX_KEYS_X - R36HPROMAX_FACE_D, R36HPROMAX_ROW_HI_Z, R36HPROMAX_FACE_R },
	{ TD_SELECT, TD_FACE_FRONT, -R36HPROMAX_SELSTART_X, R36HPROMAX_SELSTART_Z, R36HPROMAX_SELSTART_R },
	{ TD_START,  TD_FACE_FRONT,  R36HPROMAX_SELSTART_X, R36HPROMAX_SELSTART_Z, R36HPROMAX_SELSTART_R },
	/* The sticks' caps, pressed as L3 and R3 (and the left one moving as
	 * the d-pad, src/device/pixel2.c) */
	{ TD_L3,     TD_FACE_FRONT, -R36HPROMAX_KEYS_X, R36HPROMAX_ROW_LO_Z, R36HPROMAX_STICK_CAP },
	{ TD_R3,     TD_FACE_FRONT,  R36HPROMAX_KEYS_X, R36HPROMAX_ROW_LO_Z, R36HPROMAX_STICK_CAP },
	/* On the top edge, up to their tops: their half widths. L2 and R2 are
	 * behind L1 and R1, across the same width */
	{ TD_L1,     TD_FACE_TOP,   -R36HPROMAX_SHOULDER_X, SHOULDER_Z, R36HPROMAX_SHOULDER_R },
	{ TD_L2,     TD_FACE_TOP,   -R36HPROMAX_SHOULDER_X, SHOULDER_Z, R36HPROMAX_SHOULDER_R },
	{ TD_POWER,  TD_FACE_TOP,    R36HPROMAX_POWER_X, PILL_Z, R36HPROMAX_POWER_R },
	{ TD_VOLDN,  TD_FACE_TOP,    R36HPROMAX_VOLDN_X, PILL_Z, R36HPROMAX_VOL_R },
	{ TD_VOLUP,  TD_FACE_TOP,    R36HPROMAX_VOLUP_X, PILL_Z, R36HPROMAX_VOL_R },
	{ TD_MENU,   TD_FACE_TOP,    R36HPROMAX_FN_X, PILL_Z, R36HPROMAX_FN_R },
	{ TD_R2,     TD_FACE_TOP,    R36HPROMAX_SHOULDER_X, SHOULDER_Z, R36HPROMAX_SHOULDER_R },
	{ TD_R1,     TD_FACE_TOP,    R36HPROMAX_SHOULDER_X, SHOULDER_Z, R36HPROMAX_SHOULDER_R },
};

const td_model td_model_r36hpromax = {
	.name = "R36H Pro Max",
	.art = TD_ART_R36HPROMAX,
	.body_w = R36HPROMAX_BODY_W,
	.body_h = R36HPROMAX_BODY_H,
	/* Every key is far out at one side or the other: none in the middle */
	.lean_centre = 20.0f,
	.parts = r36hpromax_parts,
	.n_parts = (int)(sizeof r36hpromax_parts / sizeof r36hpromax_parts[0]),
	/* Wide and low, as the R36H and the R46H, in the tutorial's column of a
	 * 4:3 canvas: 1.26 units a millimetre, 217 across, as wide as theirs,
	 * turned a little so its depth shows */
	.front = { 8.0f, 1.26f, 0.0f },
	/* No keys on its sides: a side's view is its front, but for how far
	 * it may turn (facing_of reads the right's) */
	.right = { 52.0f, 1.26f, 0.0f },
	.left = { -52.0f, 1.26f, 0.0f },
	.both = { 8.0f, 1.26f, 0.0f },
	/* Tilted back, so the top edge and its keys show */
	.top = { 0.0f, 1.26f, TD_PITCH_DEG },
	/* No back ledge: the front */
	.back = { 8.0f, 1.26f, 0.0f },
	/* The Controls tab's front pose, as wide as its column */
	.tab = { 8.0f, 1.26f, 0.0f },
	/* Every vertex of every pose and turn, a halo's faint edge too, as
	 * --handheld-box measures it under --device r36hpromax
	 * (src/tourdevice.c, td_box_holds) */
	.keep_tour = { 0, 181, 276, 147 },
	.keep_tab = { 138, 96, 276, 191 },
	/* Not drawn flat: its shoulders wrap round 27 mm corners, which the
	 * flat drawing's (td_flat) do not follow, as the Smart Pro's */
	.flat = NULL,
};
