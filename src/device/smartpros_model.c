/* SPDX-License-Identifier: GPL-3.0-only */
/* The TrimUI Smart Pro S's 3D drawing as data (src/device/td_model.h). It is
 * the Smart Pro's body and layout (smartpro_measures.h, the same numbers the
 * Smart Pro's drawing reads), with what the S changes on the outside:
 *
 * - HOME, a round key of its own on the top edge between POWER and the
 *   USB-C port: TrimUI's key test picture in its firmware 1.0.1 (the Smart
 *   Pro's drawing with this one key added, at 4.24 of its pixels a
 *   millimetre) and TrimUI's six-view product image of the yellow Smart Pro
 *   S (5.54 of its pixels a millimetre) both put its middle 20.8 left of the
 *   body's; the six-view shows it 4.1 across, in the band POWER and the
 *   volume keys stand in, as proud as POWER.
 * - POWER, reworked: 9.0 long on the S's six-view, its middle 35.7 left of
 *   the body's (the Smart Pro's six-view shows its own 10.6 long).
 * - The sticks press, L3 and R3 (tools/sppad_smartpros.c): its caps are keys,
 *   where the Smart Pro's art draws its sticks.
 *
 * The fan's vents are on its back, which no view of a handheld with no back
 * ledge turns to: the site's model has them (design/tools/build-smartpros-model.py),
 * this drawing has nothing to show them on. Drawn by src/tourdevice.c's Smart
 * Pro art. No SDL. */
#include "td_model.h"
#include "smartpro_measures.h"
#include "smartpros_measures.h"   /* POWER and HOME, the S's own */

#include <stddef.h>

static const td_part smartpros_parts[] = {
	{ TD_DPAD,   TD_FACE_FRONT, SMARTPRO_DPAD_X,   SMARTPRO_DPAD_Z,     SMARTPRO_DPAD_R },
	{ TD_A,      TD_FACE_FRONT, SMARTPRO_A_X,      SMARTPRO_AY_Z,       SMARTPRO_ABXY_R },
	{ TD_B,      TD_FACE_FRONT, SMARTPRO_BX_X,     SMARTPRO_B_Z,        SMARTPRO_ABXY_R },
	{ TD_X,      TD_FACE_FRONT, SMARTPRO_BX_X,     SMARTPRO_X_Z,        SMARTPRO_ABXY_R },
	{ TD_Y,      TD_FACE_FRONT, SMARTPRO_Y_X,      SMARTPRO_AY_Z,       SMARTPRO_ABXY_R },
	{ TD_MENU,   TD_FACE_FRONT, SMARTPRO_MENU_X,   SMARTPRO_MENU_Z,     SMARTPRO_ROUND_R },
	{ TD_SELECT, TD_FACE_FRONT, SMARTPRO_SELECT_X, SMARTPRO_SELSTART_Z, SMARTPRO_ROUND_R },
	{ TD_START,  TD_FACE_FRONT, SMARTPRO_START_X,  SMARTPRO_SELSTART_Z, SMARTPRO_ROUND_R },
	/* The sticks' caps, pressed as L3 and R3 (and the left one moving as
	 * the d-pad) */
	{ TD_L3,     TD_FACE_FRONT, SMARTPRO_STICK_LX, SMARTPRO_STICK_Z,    SMARTPRO_STICK_CAP },
	{ TD_R3,     TD_FACE_FRONT, SMARTPRO_STICK_RX, SMARTPRO_STICK_Z,    SMARTPRO_STICK_CAP },
	/* On the top edge (z 40), up to their tops: their half widths, HOME's
	 * radius */
	{ TD_L1,     TD_FACE_TOP,   -SMARTPRO_L1_X,    SMARTPRO_SHOULDER_Z, SMARTPRO_L1_R },
	{ TD_R1,     TD_FACE_TOP,   SMARTPRO_L1_X,     SMARTPRO_SHOULDER_Z, SMARTPRO_L1_R },
	{ TD_L2,     TD_FACE_TOP,   -SMARTPRO_L2_X,    SMARTPRO_SHOULDER_Z, SMARTPRO_L2_R },
	{ TD_R2,     TD_FACE_TOP,   SMARTPRO_L2_X,     SMARTPRO_SHOULDER_Z, SMARTPRO_L2_R },
	{ TD_POWER,  TD_FACE_TOP,   SMARTPROS_POWER_X, SMARTPRO_PILL_Z,     SMARTPROS_POWER_R },
	{ TD_HOME,   TD_FACE_TOP,   SMARTPROS_HOME_X,  SMARTPRO_PILL_Z,     SMARTPROS_HOME_R },
	{ TD_VOLDN,  TD_FACE_TOP,   SMARTPRO_VOLDN_X,  SMARTPRO_PILL_Z,     SMARTPRO_VOL_R },
	{ TD_VOLUP,  TD_FACE_TOP,   SMARTPRO_VOLUP_X,  SMARTPRO_PILL_Z,     SMARTPRO_VOL_R },
};

const td_model td_model_smartpros = {
	.name = "TrimUI Smart Pro S",
	.art = TD_ART_SMARTPRO,
	.body_w = SMARTPRO_BODY_W,
	.body_h = SMARTPRO_BODY_H,
	/* Every key is far out at one side or the other, HOME too: none in the
	 * middle */
	.lean_centre = 20.0f,
	.parts = smartpros_parts,
	.n_parts = (int)(sizeof smartpros_parts / sizeof smartpros_parts[0]),
	/* The Smart Pro's views: the same body in the same column */
	.front = { 8.0f, 2.85f, 0.0f },
	.right = { 52.0f, 2.85f, 0.0f },
	.left = { -52.0f, 2.85f, 0.0f },
	.both = { 8.0f, 2.85f, 0.0f },
	.top = { 0.0f, 2.85f, TD_PITCH_DEG },
	.back = { 8.0f, 2.85f, 0.0f },
	.tab = { 8.0f, 1.3f, 0.0f },
	/* The Smart Pro's boxes: every vertex of every pose and turn, a halo's
	 * faint edge too, as --handheld-box measures it under --device
	 * smartpros (src/tourdevice.c, td_box_holds), in the perspective every
	 * 3D handheld is drawn in, with about two units to spare: the
	 * tutorial's reaches x 2.0 to 576.0 and y 7.7 to 274.9 of its box, the
	 * Controls tab's x 1.9 to 288.1 and y 9.5 to 189.0 of its. The lit
	 * sticks' halos stay inside them */
	.keep_tour = { -151, 109, 578, 277 },
	.keep_tab = { 145, 101, 290, 191 },
	/* None, as the Smart Pro has none: its L and R wrap round the ends'
	 * 27 mm corners, which the flat drawing's shoulders (td_flat) do not
	 * draw. Desk mode shows its screen alone */
	.flat = NULL,
};
