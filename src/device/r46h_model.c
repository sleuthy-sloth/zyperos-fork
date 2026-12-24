/* SPDX-License-Identifier: GPL-3.0-only */
/* The R46H's 3D drawing as data (src/device/td_model.h), in millimetres,
 * from its measures (r46h_measures.h says where each comes from: published
 * photos of it beside an R36H, scaled by the R36H's taped measures; no
 * R46H has been measured yet).
 *
 * A landscape body, 162 x 78.5 and 21 deep, its top corners rounded and its
 * grips' rounder. On its front the glass close under the top edge; left of
 * it SELECT, a round key beside the glass's top corner, the d-pad, the left
 * stick under it; right of it START, A B X Y (A right, B bottom, X top, Y
 * left), the right stick under them. No FN key: its MENU is another key
 * (src/device/r46h_buttons.h). On the top edge, as the front faces you: L1
 * round the left corner, L2, POWER, the reset key (art only), the volume
 * rocker (VOL- and VOL+, its halves), R2, R1 round the right corner. Nothing
 * on its sides or its back, so every view but the top's is its front. The
 * sticks are keys: pressed, they are L3 and R3. Drawn by src/tourdevice.c's
 * landscape art, LAND_R46H. No SDL. */
#include "td_model.h"
#include "r46h_measures.h"

/* The top keys' tops: the edge and how far each stands out of it */
#define TOP_EDGE   (R46H_BODY_H / 2.0f)
#define SHOULDER_Z (TOP_EDGE + R46H_SHOULDER_RISE)
#define PILL_Z     (TOP_EDGE + R46H_PILL_RISE)

static const td_part r46h_parts[] = {
	{ TD_DPAD,   TD_FACE_FRONT, -R46H_KEYS_X, R46H_ROW_HI_Z, R46H_DPAD_R },
	{ TD_A,      TD_FACE_FRONT,  R46H_KEYS_X + R46H_FACE_D, R46H_ROW_HI_Z, R46H_FACE_R },
	{ TD_B,      TD_FACE_FRONT,  R46H_KEYS_X, R46H_ROW_HI_Z - R46H_FACE_D, R46H_FACE_R },
	{ TD_X,      TD_FACE_FRONT,  R46H_KEYS_X, R46H_ROW_HI_Z + R46H_FACE_D, R46H_FACE_R },
	{ TD_Y,      TD_FACE_FRONT,  R46H_KEYS_X - R46H_FACE_D, R46H_ROW_HI_Z, R46H_FACE_R },
	{ TD_SELECT, TD_FACE_FRONT, -R46H_SELSTART_X, R46H_SELSTART_Z, R46H_SELSTART_R },
	{ TD_START,  TD_FACE_FRONT,  R46H_SELSTART_X, R46H_SELSTART_Z, R46H_SELSTART_R },
	/* The sticks' caps, pressed as L3 and R3 (and the left one moving as
	 * the d-pad, src/device/pixel2.c) */
	{ TD_L3,     TD_FACE_FRONT, -R46H_KEYS_X, R46H_ROW_LO_Z, R46H_STICK_CAP },
	{ TD_R3,     TD_FACE_FRONT,  R46H_KEYS_X, R46H_ROW_LO_Z, R46H_STICK_CAP },
	/* On the top edge, up to their tops: their half widths */
	{ TD_L1,     TD_FACE_TOP,   -R46H_L1_X, SHOULDER_Z, R46H_L1_R },
	{ TD_L2,     TD_FACE_TOP,   -R46H_L2_X, SHOULDER_Z, R46H_L2_R },
	{ TD_POWER,  TD_FACE_TOP,    R46H_POWER_X, PILL_Z, R46H_POWER_R },
	{ TD_VOLDN,  TD_FACE_TOP,    R46H_VOLDN_X, PILL_Z, R46H_VOL_R },
	{ TD_VOLUP,  TD_FACE_TOP,    R46H_VOLUP_X, PILL_Z, R46H_VOL_R },
	{ TD_R2,     TD_FACE_TOP,    R46H_L2_X, SHOULDER_Z, R46H_L2_R },
	{ TD_R1,     TD_FACE_TOP,    R46H_L1_X, SHOULDER_Z, R46H_L1_R },
};

/* Drawn flat (td_model.h): desk mode's window and the Simulator's. A white
 * body as the R36S's, black keys, A B X Y's letters on their caps, SELECT
 * and START printed on the body beside their keys, the shoulders, POWER and
 * the volume over the top edge, the two sticks, their caps keys. Its
 * outline is a rounded box at the grips' height: the flat drawing has one
 * corner for all four. */
static const td_flat_key r46h_flat_keys[] = {
	{ .key = TD_L3, .hint = TD_HINT_ON },
	{ .key = TD_R3, .hint = TD_HINT_ON },
	{ .key = TD_X, .label = "X", .hint = TD_HINT_ABOVE },
	{ .key = TD_Y, .label = "Y", .hint = TD_HINT_LEFT },
	{ .key = TD_A, .label = "A", .hint = TD_HINT_RIGHT },
	{ .key = TD_B, .label = "B", .hint = TD_HINT_BELOW },
	{ .key = TD_SELECT, .hint = TD_HINT_BELOW },
	{ .key = TD_START, .hint = TD_HINT_BELOW },
	{ .key = TD_L1, .label = "L1", .hint = TD_HINT_ON },
	{ .key = TD_L2, .label = "L2", .hint = TD_HINT_ON },
	{ .key = TD_R2, .label = "R2", .hint = TD_HINT_ON },
	{ .key = TD_R1, .label = "R1", .hint = TD_HINT_ON },
	{ .key = TD_VOLUP, .label = "+", .hint = TD_HINT_ON },
	{ .key = TD_VOLDN, .label = "-", .hint = TD_HINT_ON },
	{ .key = TD_POWER, .hint = TD_HINT_ON },
};
/* The words beside SELECT and START, outside them, as the case prints them */
static const td_flat_label r46h_flat_labels[] = {
	{ "SELECT", -62.8f, R46H_SELSTART_Z, false }, { "START", 62.8f, R46H_SELSTART_Z, false },
};
/* The sticks in their wells, their caps L3 and R3 (stick_keys) */
static const td_flat_stick r46h_flat_sticks[] = {
	{ -R46H_KEYS_X, R46H_ROW_LO_Z, R46H_STICK_WELL, R46H_STICK_CAP },
	{ R46H_KEYS_X, R46H_ROW_LO_Z, R46H_STICK_WELL, R46H_STICK_CAP },
};
static const td_flat r46h_flat = {
	.corner = R46H_CORNER,
	.margin_x = 6.0f, .margin_top = 4.5f, .margin_bottom = 2.5f,
	.glass = { 0, R46H_GLASS_Z, R46H_GLASS_W, R46H_GLASS_H }, .glass_r = 2.0f,
	.screen = { 0, R46H_GLASS_Z, R46H_SCREEN_W, R46H_SCREEN_H },
	.dpad_arm = R46H_DPAD_ARM,
	.side_out = 0.8f, .side_w = 3.0f, .shoulder_rise = 0.65f, .shoulder_h = 3.6f,
	.body_hi = 0xF4F4F1, .body = 0xE5E5E1, .body_lo = 0xD0D0CB, .recess_c = 0xC6C6C1,
	.cap = 0x2A2B2E, .cap_down = 0x141517, .marking = 0x6A6D72, .glass_c = 0x0A0B0D, .light_off = 0xC6C6C1,
	.keys = r46h_flat_keys, .n_keys = (int)(sizeof r46h_flat_keys / sizeof r46h_flat_keys[0]),
	.labels = r46h_flat_labels, .n_labels = (int)(sizeof r46h_flat_labels / sizeof r46h_flat_labels[0]),
	.sticks = r46h_flat_sticks, .n_sticks = (int)(sizeof r46h_flat_sticks / sizeof r46h_flat_sticks[0]),
	/* Its MENU may be a stick's press (MENU > System > Hotkeys), so the caps
	 * press and light as keys */
	.stick_keys = true,
};

const td_model td_model_r46h = {
	.name = "R46H",
	.art = TD_ART_R46H,
	.body_w = R46H_BODY_W,
	.body_h = R46H_BODY_H,
	/* Every key is far out at one side or the other: none in the middle */
	.lean_centre = 20.0f,
	.parts = r46h_parts,
	.n_parts = (int)(sizeof r46h_parts / sizeof r46h_parts[0]),
	/* Wide and low, as the R36H, in the tutorial's column of a 4:3 canvas:
	 * 1.35 units a millimetre, 219 across (the R36H's 217), turned a
	 * little so its depth shows */
	.front = { 8.0f, 1.35f, 0.0f },
	/* No keys on its sides: a side's view is its front, but for how far
	 * it may turn (facing_of reads the right's) */
	.right = { 52.0f, 1.35f, 0.0f },
	.left = { -52.0f, 1.35f, 0.0f },
	.both = { 8.0f, 1.35f, 0.0f },
	/* Tilted back, so the top edge and its keys show */
	.top = { 0.0f, 1.35f, TD_PITCH_DEG },
	/* No back ledge: the front */
	.back = { 8.0f, 1.35f, 0.0f },
	/* The Controls tab's front pose, as wide as its column */
	.tab = { 8.0f, 1.35f, 0.0f },
	/* Every vertex of every pose and turn, a halo's faint edge too, as
	 * --handheld-box measures it under --device r46h (src/tourdevice.c,
	 * td_box_holds), with two units or more to spare: the tutorial's reaches
	 * x 3.2 to 272.8 and y 3.3 to 139.2 of its box, the Controls tab's x 2.9
	 * to 273.1 and y 5.6 to 184.7 of its */
	.keep_tour = { 0, 181, 276, 147 },
	.keep_tab = { 138, 96, 276, 191 },
	.flat = &r46h_flat,
};
