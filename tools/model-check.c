/* SPDX-License-Identifier: GPL-3.0-only */
/* The handhelds' models (src/device/td_model.h): every key once, the GKD
 * Pixel 2's places, views and kept boxes as src/tourdevice.c drew them
 * before they were data (its FACE[], DPAD_*, MENU_*, POWER_*, VOL*_Z,
 * SHOULDER[], SH_TOP, the FRONT/RIGHT/LEFT/BOTH/TOP poses, the tutorial's
 * 304 x 382 box and the Controls tab's 256 x 332, 3.15 units a millimetre
 * turned 10 degrees), so the drawing that reads them draws the same pixels;
 * and the TrimUI Brick's as src/device/brick_model.c measures them: its outline, its keys on their faces at
 * their places and sizes, the shoulders on the back ledge, and the back
 * view that shows them; the TrimUI Smart Pro's (src/device/smartpro_model.c);
 * the R36S's (src/device/r36s_model.c), the R36S Plus's
 * (src/device/r36splus_model.c), the R36H's (src/device/r36h_model.c), the
 * Powkiddy RGB20S's (src/device/rgb20s_model.c), the R46H's
 * (src/device/r46h_model.c), the TrimUI Brick Pro's
 * (src/device/brickpro_model.c), the TrimUI Smart Pro S's
 * (src/device/smartpros_model.c) and the Anbernic RG35XX SP's
 * (src/device/rg35xxsp_model.c). Built with every handheld's profile (config/handhelds): a handheld whose
 * profile has a model of its own and no row in FACTS fails, never passes
 * unlooked at. No SDL. */
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "../src/device/td_model.h"
#include "../src/device/profile.h"
#include "../src/device/r36splus_measures.h"   /* the thin part */
#include "../src/device/r36h_measures.h"
#include "../src/device/r46h_measures.h"
#include "../src/device/r36hpromax_measures.h"
#include "../src/device/brickpro_measures.h"   /* the Brick Pro's, from TrimUI's sheet and views */
#include "../src/device/rgb20s_measures.h"   /* the thin part */
#include "../src/device/rg35xxsp_measures.h"   /* the base and the hinge */
#include "../src/design.h"

static int fails, checks;

static void ck(int cond, const char *what)
{
	checks++;
	if (!cond) { printf("  FAIL %s\n", what); fails++; }
}

static int is(const td_model *m, td_key k, td_face f, float x, float z, float r)
{
	const td_part *p = td_part_of(m, k);

	return p && p->face == f && p->x == x && p->z == z && p->r == r;
}

static int view_is(td_view v, float deg, float s, float pitch)
{
	return v.deg == deg && v.s == s && v.pitch == pitch;
}

/* Every part of `m` a key of the handheld's, each once */
static void keys_once(const td_model *m)
{
	int i, j;

	for (i = 0; i < m->n_parts; i++) {
		ck(m->parts[i].key >= 0 && m->parts[i].key < TD_KEYS, "each part a key of the handheld");
		for (j = i + 1; j < m->n_parts; j++)
			ck(m->parts[j].key != m->parts[i].key, "no key twice");
	}
}

static int near(float a, float b)
{
	return a - b < 0.001f && b - a < 0.001f;
}

/* The plan's front-view millimetres (from the front's top left, y down) in
 * the model's (x right, z up, from the middle) */
static int at_front(const td_model *m, td_key k, float fx, float fy, float r)
{
	const td_part *p = td_part_of(m, k);

	return p && p->face == TD_FACE_FRONT && near(p->x, fx - 36.6f) && near(p->z, 54.95f - fy) && near(p->r, r);
}

static void brick(void)
{
	const td_model *m = &td_model_brick;
	const td_part *p;
	int i, on_top = 0, on_ledge = 0;

	keys_once(m);
	ck(m->art == TD_ART_BRICK && m->body_w == 73.2f && m->body_h == 109.9f,
	   "brick: its art, its 73.2 x 109.9 body");
	ck(at_front(m, TD_DPAD, 15.9f, 72.3f, 9.65f), "brick: the d-pad at (15.9, 72.3), 19.3 across");
	ck(at_front(m, TD_A, 63.9f, 72.1f, 3.85f) && at_front(m, TD_B, 56.3f, 79.7f, 3.85f) &&
	   at_front(m, TD_X, 56.3f, 64.5f, 3.85f) && at_front(m, TD_Y, 48.7f, 72.1f, 3.85f),
	   "brick: A B X Y 7.6 from (56.3, 72.1), A right, B bottom, X top, Y left, 7.7 across");
	ck(at_front(m, TD_F1, 30.9f, 63.6f, 3.55f) && at_front(m, TD_F2, 41.6f, 63.6f, 3.55f),
	   "brick: F1 and F2 at y 63.6, 7.1 long");
	ck(at_front(m, TD_MENU, 26.1f, 101.4f, 2.7f) && at_front(m, TD_SELECT, 36.1f, 101.4f, 2.7f) &&
	   at_front(m, TD_START, 46.2f, 101.4f, 2.7f), "brick: MENU, SELECT and START along the bottom, 5.4 across");
	p = td_part_of(m, TD_VOLUP);
	ck(p && p->face == TD_FACE_LEFT && near(p->z, 54.95f - 10.3f) && near(p->r, 3.85f), "brick: VOL+ on the left at y 10.3");
	p = td_part_of(m, TD_VOLDN);
	ck(p && p->face == TD_FACE_LEFT && near(p->z, 54.95f - 21.4f) && near(p->r, 3.85f), "brick: VOL- on the left at y 21.4");
	p = td_part_of(m, TD_POWER);
	ck(p && p->face == TD_FACE_RIGHT && near(p->z, 54.95f - 39.3f) && near(p->r, 3.55f),
	   "brick: POWER on the right at y 39.3, 7.1 across");
	/* The side keys on the thin part, across its middle: 11.8 deep from the
	 * front at -9.95 */
	for (i = 0; i < m->n_parts; i++)
		if (m->parts[i].face == TD_FACE_LEFT || m->parts[i].face == TD_FACE_RIGHT)
			ck(near(m->parts[i].x, -9.95f + 11.8f / 2.0f), "brick: a side key across the thin part's middle");
	/* The shoulders on the back ledge, standing up to 13.65 (y 41.3), left to
	 * right L1, L2, R2, R1; L1 and R1 from the body's edges */
	for (i = 0; i < m->n_parts; i++) {
		on_top += m->parts[i].face == TD_FACE_TOP;
		on_ledge += m->parts[i].face == TD_FACE_LEDGE;
	}
	ck(on_top == 0 && on_ledge == 4, "brick: four keys on the ledge, none on the top edge");
	{
		const td_part *l1 = td_part_of(m, TD_L1), *l2 = td_part_of(m, TD_L2);
		const td_part *r2 = td_part_of(m, TD_R2), *r1 = td_part_of(m, TD_R1);

		ck(l1 && l2 && r2 && r1 && l1->face == TD_FACE_LEDGE && l2->face == TD_FACE_LEDGE &&
		   r2->face == TD_FACE_LEDGE && r1->face == TD_FACE_LEDGE, "brick: L1 L2 R2 R1 on the ledge");
		ck(l1 && r1 && near(l1->z, 13.65f) && near(r1->z, 13.65f) && l2 && r2 && near(l2->z, 13.65f) &&
		   near(r2->z, 13.65f), "brick: the shoulders stand up to 13.65");
		ck(l1 && l2 && r2 && r1 && l1->x < l2->x && l2->x < r2->x && r2->x < r1->x,
		   "brick: L1, L2, R2, R1 from left to right");
		ck(l1 && r1 && near(l1->x - l1->r, -36.6f) && near(r1->x + r1->r, 36.6f) && near(l1->r, 8.75f) &&
		   near(r1->r, 8.75f), "brick: L1 and R1 17.5 wide from the body's edges");
		ck(l2 && r2 && near(l2->x, -12.3f) && near(r2->x, 12.3f) && near(l2->r, 5.5f) && near(r2->r, 5.5f),
		   "brick: L2 and R2 11 wide at -12.3 and 12.3");
	}
	ck(m->lean_centre > 9.6f && m->lean_centre < 12.1f,
	   "brick: SELECT, START and MENU the middle, Y (12.1 right) not");
	ck(view_is(m->front, 10.0f, m->front.s, 0.0f) && view_is(m->right, 52.0f, m->right.s, 0.0f) &&
	   view_is(m->left, -52.0f, m->left.s, 0.0f), "brick: front, right and left as the Pixel 2's turn");
	ck(m->back.deg >= 150.0f && m->back.deg <= 170.0f && m->back.pitch >= 15.0f && m->back.pitch <= 25.0f,
	   "brick: the back view turned round the right side's way, tilted back about 20");
	ck(m->tab.deg == 10.0f && m->tab.pitch == 0.0f, "brick: the Controls tab's front pose turned 10, level");
	/* As tall as the Pixel 2: 109.9 mm at the scale 81 is at 3.55 in the
	 * tutorial, at 3.15 on the Controls tab, give or take 3% */
	ck(m->front.s * 109.9f > 0.97f * 81.0f * 3.55f && m->front.s * 109.9f < 1.03f * 81.0f * 3.55f,
	   "brick: as tall in the tutorial as the Pixel 2");
	ck(m->tab.s * 109.9f > 0.97f * 81.0f * 3.15f && m->tab.s * 109.9f < 1.03f * 81.0f * 3.15f,
	   "brick: as tall on the Controls tab as the Pixel 2");
	ck(m->keep_tour.w > 0 && m->keep_tour.h > 0 && m->keep_tab.w > 0 && m->keep_tab.h > 0,
	   "brick: its kept boxes (--handheld-box holds them)");
}

/* The TrimUI Smart Pro's, as src/device/smartpro_model.c measures them on
 * TrimUI's manual drawing: its 188 x 80 outline, the front's keys on their
 * sides, the top edge's from left to right, its views */
static void smartpro(void)
{
	const td_model *m = &td_model_smartpro;
	const td_part *l1 = td_part_of(m, TD_L1), *l2 = td_part_of(m, TD_L2), *r1 = td_part_of(m, TD_R1);
	const td_part *r2 = td_part_of(m, TD_R2), *pw = td_part_of(m, TD_POWER);
	const td_part *vd = td_part_of(m, TD_VOLDN), *vu = td_part_of(m, TD_VOLUP);
	int i, top = 0, front = 0, sides = 0;

	keys_once(m);
	ck(m->art == TD_ART_SMARTPRO && m->body_w == 188.0f && m->body_h == 80.0f,
	   "smartpro: its art, its 188 x 80 body");
	for (i = 0; i < m->n_parts; i++) {
		const td_part *p = &m->parts[i];

		top += p->face == TD_FACE_TOP;
		front += p->face == TD_FACE_FRONT;
		sides += p->face == TD_FACE_LEFT || p->face == TD_FACE_RIGHT || p->face == TD_FACE_LEDGE;
		ck(fabsf(p->x) + p->r < 94.0f, "smartpro: every key inside the body's width");
		if (p->face == TD_FACE_FRONT) ck(fabsf(p->z) + p->r < 40.0f, "smartpro: a front key inside its height");
	}
	ck(front == 8 && top == 7 && sides == 0, "smartpro: eight keys on the front, seven on the top edge, none on the sides");
	ck(td_part_of(m, TD_DPAD)->x < -60.0f && td_part_of(m, TD_MENU)->x < -60.0f,
	   "smartpro: the d-pad and MENU at the left end");
	ck(td_part_of(m, TD_A)->x > td_part_of(m, TD_Y)->x && td_part_of(m, TD_X)->z > td_part_of(m, TD_B)->z &&
	   td_part_of(m, TD_A)->x > 60.0f, "smartpro: A B X Y at the right end, A right, X top");
	ck(td_part_of(m, TD_START)->x > td_part_of(m, TD_SELECT)->x && td_part_of(m, TD_SELECT)->x > 60.0f,
	   "smartpro: SELECT then START at the right end's foot");
	ck(l1 && l2 && r1 && r2 && pw && vd && vu && l1->x < pw->x && pw->x < vd->x && vd->x < vu->x &&
	   vu->x < r1->x && l2->z == l1->z && r2->z == r1->z,
	   "smartpro: L, POWER, VOL-, VOL+, R along the top, L2 and R2 as high as L and R");
	ck(!td_part_of(m, TD_F1) && !td_part_of(m, TD_F2), "smartpro: no F1, F2");
	ck(m->top.pitch == TD_PITCH_DEG && m->front.pitch == 0.0f && m->tab.pitch == 0.0f,
	   "smartpro: tilted back for the top edge's keys, level otherwise");
	ck(m->right.deg > 0.0f && m->left.deg < 0.0f, "smartpro: its sides' turns, for how far it may turn");
	ck(m->front.s * 188.0f < 620.0f, "smartpro: as wide in the tutorial as its column on a 16:9 canvas");
	ck(m->keep_tour.w > 0 && m->keep_tour.h > 0 && m->keep_tab.w > 0 && m->keep_tab.h > 0,
	   "smartpro: its kept boxes (--handheld-box holds them)");
}

/* The TrimUI Smart Pro S's, as src/device/smartpros_model.c has them: the
 * Smart Pro's body, art, views and every key of the Smart Pro's at its place
 * (smartpro_measures.h) but POWER, reworked; the sticks' caps, L3 and R3,
 * where the art draws the Smart Pro's sticks; and HOME on the top edge,
 * between POWER and the USB-C port in the middle, in their band */
static void smartpros(void)
{
	const td_model *m = &td_model_smartpros, *sp = &td_model_smartpro;
	const td_part *pw = td_part_of(m, TD_POWER), *home = td_part_of(m, TD_HOME);
	const td_part *l3 = td_part_of(m, TD_L3), *r3 = td_part_of(m, TD_R3);
	const td_part *vd = td_part_of(m, TD_VOLDN);
	int i, top = 0, front = 0, sides = 0, same = 1;

	keys_once(m);
	ck(m->art == sp->art && m->body_w == sp->body_w && m->body_h == sp->body_h,
	   "smartpros: the Smart Pro's art and its 188 x 80 body");
	for (i = 0; i < m->n_parts; i++) {
		const td_part *p = &m->parts[i];

		top += p->face == TD_FACE_TOP;
		front += p->face == TD_FACE_FRONT;
		sides += p->face == TD_FACE_LEFT || p->face == TD_FACE_RIGHT || p->face == TD_FACE_LEDGE;
		ck(fabsf(p->x) + p->r < 94.0f, "smartpros: every key inside the body's width");
		if (p->face == TD_FACE_FRONT) ck(fabsf(p->z) + p->r < 40.0f, "smartpros: a front key inside its height");
	}
	ck(front == 10 && top == 8 && sides == 0,
	   "smartpros: ten keys on the front (the sticks' too), eight on the top edge, none on the sides");
	for (i = 0; i < sp->n_parts; i++) {
		const td_part *p = &sp->parts[i];

		if (p->key != TD_POWER) same &= is(m, p->key, p->face, p->x, p->z, p->r);
	}
	ck(same, "smartpros: every key of the Smart Pro's but POWER where the Smart Pro has it");
	ck(l3 && r3 && is(m, TD_L3, TD_FACE_FRONT, -73.0f, -12.2f, 4.8f) && is(m, TD_R3, TD_FACE_FRONT, 72.9f, -12.2f, 4.8f),
	   "smartpros: L3 and R3 the sticks' caps, where the Smart Pro's art draws its sticks");
	ck(pw && home && vd && pw->face == TD_FACE_TOP && home->face == TD_FACE_TOP &&
	   pw->x + pw->r < home->x - home->r && home->x + home->r < -8.8f / 2.0f && home->z == pw->z,
	   "smartpros: HOME on the top edge right of POWER, left of the USB-C port, as proud as POWER");
	ck(pw && near(pw->x, -35.7f) && near(pw->r, 4.5f) && home && near(home->x, -20.8f) && near(home->r, 2.05f),
	   "smartpros: POWER and HOME as TrimUI's pictures of the Smart Pro S measure them");
	ck(m->lean_centre == sp->lean_centre, "smartpros: the Smart Pro's front keys, none in the middle");
	ck(view_is(m->front, sp->front.deg, sp->front.s, sp->front.pitch) &&
	   view_is(m->top, sp->top.deg, sp->top.s, sp->top.pitch) &&
	   view_is(m->right, sp->right.deg, sp->right.s, sp->right.pitch) &&
	   view_is(m->left, sp->left.deg, sp->left.s, sp->left.pitch) &&
	   view_is(m->both, sp->both.deg, sp->both.s, sp->both.pitch) &&
	   view_is(m->back, sp->back.deg, sp->back.s, sp->back.pitch) &&
	   view_is(m->tab, sp->tab.deg, sp->tab.s, sp->tab.pitch), "smartpros: the Smart Pro's views");
	ck(m->keep_tour.w > 0 && m->keep_tour.h > 0 && m->keep_tab.w > 0 && m->keep_tab.h > 0,
	   "smartpros: its kept boxes (--handheld-box holds them)");
	ck(!td_spins(m, 1u << TD_DPAD | 1u << TD_HOME), "smartpros: no back ledge to turn round to");
}

/* The R36S's as src/device/r36s_model.c measures it on photos of a real
 * one: its keys on their faces, the volume keys on the right and POWER on
 * the left (the Brick's the other way round), the shoulders on the back
 * ledge, and the views at its size */
static void r36s(void)
{
	const td_model *m = &td_model_r36s;
	const td_part *up = td_part_of(m, TD_VOLUP), *dn = td_part_of(m, TD_VOLDN), *pw = td_part_of(m, TD_POWER);
	const td_part *l1 = td_part_of(m, TD_L1), *l2 = td_part_of(m, TD_L2);
	const td_part *r2 = td_part_of(m, TD_R2), *r1 = td_part_of(m, TD_R1);
	int i;

	keys_once(m);
	ck(m->art == TD_ART_R36S && m->body_w == 80.0f && m->body_h == 119.0f, "r36s: its art, its 80 x 119 body");
	ck(is(m, TD_DPAD, TD_FACE_FRONT, -25.0f, -13.5f, 10.75f), "r36s: the d-pad on the left, under the glass");
	ck(is(m, TD_A, TD_FACE_FRONT, 33.6f, -14.1f, 3.6f) && is(m, TD_B, TD_FACE_FRONT, 25.6f, -22.1f, 3.6f) &&
	   is(m, TD_X, TD_FACE_FRONT, 25.6f, -6.1f, 3.6f) && is(m, TD_Y, TD_FACE_FRONT, 17.6f, -14.1f, 3.6f),
	   "r36s: A B X Y on the right, A right, B bottom, X top, Y left");
	ck(is(m, TD_MENU, TD_FACE_FRONT, 0.0f, -22.9f, 3.6f) && is(m, TD_SELECT, TD_FACE_FRONT, -7.4f, -30.4f, 3.6f) &&
	   is(m, TD_START, TD_FACE_FRONT, 7.4f, -30.4f, 3.6f), "r36s: FN in the middle, SELECT and START under it");
	ck(up && dn && up->face == TD_FACE_RIGHT && dn->face == TD_FACE_RIGHT && up->z > dn->z &&
	   near(up->z - up->r, dn->z + dn->r), "r36s: the volume rocker on the right, VOL+ the top half");
	ck(pw && pw->face == TD_FACE_LEFT && pw->z > 30.0f, "r36s: POWER on the left side, near the top");
	ck(!td_part_of(m, TD_F1) && !td_part_of(m, TD_F2), "r36s: no brightness keys of its own");
	for (i = 0; i < m->n_parts; i++)
		if (m->parts[i].face == TD_FACE_LEFT || m->parts[i].face == TD_FACE_RIGHT)
			ck(near(m->parts[i].x, -15.0f + 18.5f / 2.0f), "r36s: a side key across the thin part's middle");
	ck(l1 && l2 && r2 && r1 && l1->face == TD_FACE_LEDGE && l2->face == TD_FACE_LEDGE &&
	   r2->face == TD_FACE_LEDGE && r1->face == TD_FACE_LEDGE, "r36s: L1 L2 R2 R1 on the ledge");
	ck(l1 && l2 && r2 && r1 && l1->x < l2->x && l2->x < 0.0f && r2->x > 0.0f && r2->x < r1->x &&
	   l1->x - l1->r >= -40.0f && r1->x + r1->r <= 40.0f, "r36s: L1, L2, R2, R1 from left to right, inside the body");
	ck(m->lean_centre > 7.4f + 3.6f - 0.01f && m->lean_centre < 17.6f, "r36s: FN, SELECT and START the middle, Y not");
	ck(view_is(m->right, 52.0f, m->right.s, 0.0f) && view_is(m->left, -52.0f, m->left.s, 0.0f) &&
	   m->back.deg >= 150.0f && m->back.deg <= 170.0f, "r36s: the Brick's turns");
	ck(m->front.s * 119.0f > 0.97f * 81.0f * 3.55f && m->front.s * 119.0f < 1.03f * 81.0f * 3.55f,
	   "r36s: as tall in the tutorial as the Pixel 2");
	ck(m->tab.s * 119.0f > 0.97f * 81.0f * 3.15f && m->tab.s * 119.0f < 1.03f * 81.0f * 3.15f,
	   "r36s: as tall on the Controls tab as the Pixel 2");
	ck(m->flat && m->keep_tour.w > 0 && m->keep_tab.w > 0, "r36s: drawn flat, its kept boxes");
	ck(td_spins(m, 1u << TD_DPAD | 1u << TD_L1), "r36s: the d-pad's lesson turns round to L1");
}

/* The R36H's as src/device/r36h_model.c has them from its measures
 * (r36h_measures.h): a landscape body, the left stick over the d-pad and A
 * B X Y over the right stick, SELECT and START in the top corners, the
 * shoulders, POWER and the volume pills on the top edge, nothing on the
 * sides, no FN: no MENU at all (its buttons table has none, src/device/
 * r36h_buttons.h) */
static void r36h(void)
{
	const td_model *m = &td_model_r36h;
	const td_part *l1 = td_part_of(m, TD_L1), *l2 = td_part_of(m, TD_L2), *r1 = td_part_of(m, TD_R1);
	const td_part *r2 = td_part_of(m, TD_R2), *pw = td_part_of(m, TD_POWER);
	const td_part *vd = td_part_of(m, TD_VOLDN), *vu = td_part_of(m, TD_VOLUP);
	const float half_w = m->body_w / 2.0f, half_h = m->body_h / 2.0f;
	int i, top = 0, front = 0, sides = 0;

	keys_once(m);
	ck(m->art == TD_ART_R36H && m->body_w == R36H_BODY_W && m->body_h == R36H_BODY_H &&
	   m->body_w > 2.0f * m->body_h, "r36h: its art, its landscape body from its measures");
	for (i = 0; i < m->n_parts; i++) {
		const td_part *p = &m->parts[i];

		top += p->face == TD_FACE_TOP;
		front += p->face == TD_FACE_FRONT;
		sides += p->face == TD_FACE_LEFT || p->face == TD_FACE_RIGHT || p->face == TD_FACE_LEDGE;
		/* L1 and R1 wrap round the corners, so no further than the body */
		ck(fabsf(p->x) + p->r <= half_w + 0.5f, "r36h: every key inside the body's width");
		if (p->face == TD_FACE_FRONT) ck(fabsf(p->z) + p->r < half_h, "r36h: a front key inside its height");
		if (p->face == TD_FACE_TOP) ck(p->z > half_h, "r36h: a top key standing out of the top edge");
	}
	ck(front == 9 && top == 7 && sides == 0, "r36h: nine keys on the front (the sticks' too), seven on the top edge, none on the sides");
	ck(!td_part_of(m, TD_MENU), "r36h: no MENU, no FN key on its case");
	ck(td_part_of(m, TD_L3) && td_part_of(m, TD_L3)->x < 0.0f && td_part_of(m, TD_DPAD)->x < 0.0f &&
	   td_part_of(m, TD_L3)->z > td_part_of(m, TD_DPAD)->z, "r36h: the left stick over the d-pad, at the left");
	ck(td_part_of(m, TD_R3) && td_part_of(m, TD_R3)->x > 0.0f && td_part_of(m, TD_X)->z > td_part_of(m, TD_R3)->z &&
	   near(td_part_of(m, TD_R3)->z, td_part_of(m, TD_DPAD)->z) && near(td_part_of(m, TD_L3)->z, td_part_of(m, TD_Y)->z),
	   "r36h: A B X Y over the right stick, the sticks level with the d-pad and A B X Y");
	ck(td_part_of(m, TD_A)->x > td_part_of(m, TD_Y)->x && td_part_of(m, TD_X)->z > td_part_of(m, TD_B)->z &&
	   near(td_part_of(m, TD_X)->x, td_part_of(m, TD_B)->x), "r36h: A right, B bottom, X top, Y left");
	ck(td_part_of(m, TD_SELECT)->x < -half_w / 2.0f && td_part_of(m, TD_START)->x > half_w / 2.0f &&
	   td_part_of(m, TD_SELECT)->z > td_part_of(m, TD_X)->z && near(td_part_of(m, TD_SELECT)->z, td_part_of(m, TD_START)->z),
	   "r36h: SELECT and START in the front's top corners");
	ck(l1 && l2 && r1 && r2 && pw && vd && vu && l1->x < l2->x && l2->x < pw->x && pw->x < 0.0f &&
	   0.0f < vd->x && vd->x < vu->x && vu->x < r2->x && r2->x < r1->x && l2->z == l1->z && r2->z == r1->z,
	   "r36h: L1, L2, POWER left of the middle, VOL-, VOL+, R2, R1 right of it along the top");
	ck(!td_part_of(m, TD_F1) && !td_part_of(m, TD_F2), "r36h: no brightness keys of its own");
	ck(m->top.pitch == TD_PITCH_DEG && m->front.pitch == 0.0f && m->tab.pitch == 0.0f &&
	   view_is(m->back, m->front.deg, m->front.s, m->front.pitch),
	   "r36h: tilted back for the top edge's keys, level otherwise, its back view the front");
	ck(m->right.deg > 0.0f && m->left.deg < 0.0f, "r36h: its sides' turns, for how far it may turn");
	/* A 4:3 canvas's tutorial column: the lesson's stage starts at x 276 */
	ck(m->front.s * m->body_w < 276.0f - 2.0f * 22.0f && m->keep_tour.l + m->keep_tour.w <= 276,
	   "r36h: as wide in the tutorial as the column a 4:3 canvas leaves it, halos too");
	ck(m->flat && m->keep_tour.w > 0 && m->keep_tour.h > 0 && m->keep_tab.w > 0 && m->keep_tab.h > 0,
	   "r36h: drawn flat, its kept boxes (--handheld-box holds them)");
}

/* The R46H's as src/device/r46h_model.c has them from its measures
 * (r46h_measures.h): a landscape body, the d-pad over the left stick and A
 * B X Y over the right stick, SELECT and START round beside the glass's top
 * corners, the shoulders, POWER and the volume rocker's halves on the top
 * edge, nothing on the sides, no FN: no MENU at all (its buttons table has
 * none, src/device/r46h_buttons.h) */
static void r46h(void)
{
	const td_model *m = &td_model_r46h;
	const td_part *l1 = td_part_of(m, TD_L1), *l2 = td_part_of(m, TD_L2), *r1 = td_part_of(m, TD_R1);
	const td_part *r2 = td_part_of(m, TD_R2), *pw = td_part_of(m, TD_POWER);
	const td_part *vd = td_part_of(m, TD_VOLDN), *vu = td_part_of(m, TD_VOLUP);
	const float half_w = m->body_w / 2.0f, half_h = m->body_h / 2.0f;
	int i, top = 0, front = 0, sides = 0;

	keys_once(m);
	ck(m->art == TD_ART_R46H && m->body_w == R46H_BODY_W && m->body_h == R46H_BODY_H &&
	   m->body_w > 2.0f * m->body_h, "r46h: its art, its landscape body from its measures");
	for (i = 0; i < m->n_parts; i++) {
		const td_part *p = &m->parts[i];

		top += p->face == TD_FACE_TOP;
		front += p->face == TD_FACE_FRONT;
		sides += p->face == TD_FACE_LEFT || p->face == TD_FACE_RIGHT || p->face == TD_FACE_LEDGE;
		/* L1 and R1 wrap round the corners, so no further than the body */
		ck(fabsf(p->x) + p->r <= half_w + 0.5f, "r46h: every key inside the body's width");
		if (p->face == TD_FACE_FRONT) ck(fabsf(p->z) + p->r < half_h, "r46h: a front key inside its height");
		if (p->face == TD_FACE_TOP) ck(p->z > half_h, "r46h: a top key standing out of the top edge");
		/* Clear of the glass: every front key beside it */
		if (p->face == TD_FACE_FRONT)
			ck(fabsf(p->x) - p->r > R46H_GLASS_W / 2.0f, "r46h: every front key beside the glass, none on it");
	}
	ck(front == 9 && top == 7 && sides == 0, "r46h: nine keys on the front (the sticks' too), seven on the top edge, none on the sides");
	ck(!td_part_of(m, TD_MENU), "r46h: no MENU, no FN key on its case");
	ck(td_part_of(m, TD_L3) && td_part_of(m, TD_L3)->x < 0.0f && td_part_of(m, TD_DPAD)->x < 0.0f &&
	   td_part_of(m, TD_DPAD)->z > td_part_of(m, TD_L3)->z, "r46h: the d-pad over the left stick, at the left");
	ck(td_part_of(m, TD_R3) && td_part_of(m, TD_R3)->x > 0.0f && td_part_of(m, TD_B)->z > td_part_of(m, TD_R3)->z &&
	   near(td_part_of(m, TD_R3)->z, td_part_of(m, TD_L3)->z) && near(td_part_of(m, TD_DPAD)->z, td_part_of(m, TD_Y)->z),
	   "r46h: A B X Y over the right stick, the sticks level, the d-pad level with A B X Y");
	ck(td_part_of(m, TD_A)->x > td_part_of(m, TD_Y)->x && td_part_of(m, TD_X)->z > td_part_of(m, TD_B)->z &&
	   near(td_part_of(m, TD_X)->x, td_part_of(m, TD_B)->x), "r46h: A right, B bottom, X top, Y left");
	ck(td_part_of(m, TD_SELECT)->x < -half_w / 2.0f && td_part_of(m, TD_START)->x > half_w / 2.0f &&
	   td_part_of(m, TD_SELECT)->z > td_part_of(m, TD_X)->z && near(td_part_of(m, TD_SELECT)->z, td_part_of(m, TD_START)->z),
	   "r46h: SELECT and START over the keys, beside the glass's top corners");
	ck(l1 && l2 && r1 && r2 && pw && vd && vu && l1->x < l2->x && l2->x < pw->x && pw->x < 0.0f &&
	   0.0f < vd->x && vd->x < vu->x && vu->x < r2->x && r2->x < r1->x && l2->z == l1->z && r2->z == r1->z,
	   "r46h: L1, L2, POWER left of the middle, VOL-, VOL+, R2, R1 right of it along the top");
	ck(vu->x - vd->x <= vd->r + vu->r + 0.01f, "r46h: VOL- and VOL+ side by side, a rocker's halves");
	ck(!td_part_of(m, TD_F1) && !td_part_of(m, TD_F2), "r46h: no brightness keys of its own");
	ck(m->top.pitch == TD_PITCH_DEG && m->front.pitch == 0.0f && m->tab.pitch == 0.0f &&
	   view_is(m->back, m->front.deg, m->front.s, m->front.pitch),
	   "r46h: tilted back for the top edge's keys, level otherwise, its back view the front");
	ck(m->right.deg > 0.0f && m->left.deg < 0.0f, "r46h: its sides' turns, for how far it may turn");
	/* A 4:3 canvas's tutorial column: the lesson's stage starts at x 276 */
	ck(m->front.s * m->body_w < 276.0f - 2.0f * 22.0f && m->keep_tour.l + m->keep_tour.w <= 276,
	   "r46h: as wide in the tutorial as the column a 4:3 canvas leaves it, halos too");
	ck(m->flat && m->keep_tour.w > 0 && m->keep_tour.h > 0 && m->keep_tab.w > 0 && m->keep_tab.h > 0,
	   "r46h: drawn flat, its kept boxes (--handheld-box holds them)");
}

/* The R36H Pro Max's as src/device/r36hpromax_model.c has them from its
 * measures (r36hpromax_measures.h): a landscape body, the d-pad over the
 * left stick and A B X Y over the right stick, SELECT and START round beside
 * the glass's top corners; on the top edge L1 and R1 with L2 and R2 behind
 * them, POWER, the volume keys and FN, its MENU; nothing on the sides */
static void r36hpromax(void)
{
	const td_model *m = &td_model_r36hpromax;
	const td_part *l1 = td_part_of(m, TD_L1), *l2 = td_part_of(m, TD_L2), *r1 = td_part_of(m, TD_R1);
	const td_part *r2 = td_part_of(m, TD_R2), *pw = td_part_of(m, TD_POWER), *fn = td_part_of(m, TD_MENU);
	const td_part *vd = td_part_of(m, TD_VOLDN), *vu = td_part_of(m, TD_VOLUP);
	const float half_w = m->body_w / 2.0f, half_h = m->body_h / 2.0f;
	int i, top = 0, front = 0, sides = 0;

	keys_once(m);
	ck(m->art == TD_ART_R36HPROMAX && m->body_w == R36HPROMAX_BODY_W && m->body_h == R36HPROMAX_BODY_H &&
	   m->body_w > 2.0f * m->body_h, "r36hpromax: its art, its landscape body from its measures");
	for (i = 0; i < m->n_parts; i++) {
		const td_part *p = &m->parts[i];

		top += p->face == TD_FACE_TOP;
		front += p->face == TD_FACE_FRONT;
		sides += p->face == TD_FACE_LEFT || p->face == TD_FACE_RIGHT || p->face == TD_FACE_LEDGE;
		/* L1 and R1 wrap round the corners, so no further than the body */
		ck(fabsf(p->x) + p->r <= half_w + 0.5f, "r36hpromax: every key inside the body's width");
		if (p->face == TD_FACE_FRONT) ck(fabsf(p->z) + p->r < half_h, "r36hpromax: a front key inside its height");
		if (p->face == TD_FACE_TOP) ck(p->z > half_h, "r36hpromax: a top key standing out of the top edge");
		/* Clear of the glass: every front key beside it */
		if (p->face == TD_FACE_FRONT)
			ck(fabsf(p->x) - p->r > R36HPROMAX_GLASS_W / 2.0f, "r36hpromax: every front key beside the glass, none on it");
	}
	ck(front == 9 && top == 8 && sides == 0, "r36hpromax: nine keys on the front (the sticks' too), eight on the top edge, none on the sides");
	ck(fn && fn->face == TD_FACE_TOP, "r36hpromax: FN, its MENU, on the top edge");
	ck(td_part_of(m, TD_L3) && td_part_of(m, TD_L3)->x < 0.0f && td_part_of(m, TD_DPAD)->x < 0.0f &&
	   td_part_of(m, TD_DPAD)->z > td_part_of(m, TD_L3)->z, "r36hpromax: the d-pad over the left stick, at the left");
	ck(td_part_of(m, TD_R3) && td_part_of(m, TD_R3)->x > 0.0f && td_part_of(m, TD_B)->z > td_part_of(m, TD_R3)->z &&
	   near(td_part_of(m, TD_R3)->z, td_part_of(m, TD_L3)->z) && near(td_part_of(m, TD_DPAD)->z, td_part_of(m, TD_Y)->z),
	   "r36hpromax: A B X Y over the right stick, the sticks level, the d-pad level with A B X Y");
	ck(td_part_of(m, TD_A)->x > td_part_of(m, TD_Y)->x && td_part_of(m, TD_X)->z > td_part_of(m, TD_B)->z &&
	   near(td_part_of(m, TD_X)->x, td_part_of(m, TD_B)->x), "r36hpromax: A right, B bottom, X top, Y left");
	ck(td_part_of(m, TD_SELECT)->x < -half_w / 2.0f && td_part_of(m, TD_START)->x > half_w / 2.0f &&
	   td_part_of(m, TD_SELECT)->z > td_part_of(m, TD_X)->z && near(td_part_of(m, TD_SELECT)->z, td_part_of(m, TD_START)->z),
	   "r36hpromax: SELECT and START over the keys, beside the glass's top corners");
	ck(l1 && l2 && r1 && r2 && pw && vd && vu && fn && l1->x < pw->x && pw->x < 0.0f && 0.0f < vd->x &&
	   vd->x + vd->r < vu->x - vu->r && vu->x + vu->r < fn->x - fn->r && fn->x < r1->x,
	   "r36hpromax: L1, POWER left of the middle, VOL-, VOL+, FN, R1 right of it along the top, no two touching");
	ck(near(l2->x, l1->x) && near(r2->x, r1->x) && near(l2->r, l1->r) && near(r2->r, r1->r) &&
	   R36HPROMAX_L2_Y0 >= R36HPROMAX_L1_Y1, "r36hpromax: L2 and R2 behind L1 and R1, as wide");
	ck(!td_part_of(m, TD_F1) && !td_part_of(m, TD_F2), "r36hpromax: no brightness keys of its own");
	ck(m->top.pitch == TD_PITCH_DEG && m->front.pitch == 0.0f && m->tab.pitch == 0.0f &&
	   view_is(m->back, m->front.deg, m->front.s, m->front.pitch),
	   "r36hpromax: tilted back for the top edge's keys, level otherwise, its back view the front");
	ck(m->right.deg > 0.0f && m->left.deg < 0.0f, "r36hpromax: its sides' turns, for how far it may turn");
	/* A 4:3 canvas's tutorial column: the lesson's stage starts at x 276 */
	ck(m->front.s * m->body_w < 276.0f - 2.0f * 22.0f && m->keep_tour.l + m->keep_tour.w <= 276,
	   "r36hpromax: as wide in the tutorial as the column a 4:3 canvas leaves it, halos too");
	ck(!m->flat && m->keep_tour.w > 0 && m->keep_tour.h > 0 && m->keep_tab.w > 0 && m->keep_tab.h > 0,
	   "r36hpromax: not drawn flat, as the Smart Pro, its kept boxes (--handheld-box holds them)");
}

/* The R36S Plus's as src/device/r36splus_model.c draws it from
 * r36splus_measures.h: the R36S's layout on a longer body, each key on its
 * face, inside the body and clear of the glass and of the others, the side
 * keys across the thin part, and the views at its size. The numbers are the
 * measures file's alone, so a measured guess changes one place. */
static int clear(const td_part *a, const td_part *b)
{
	const float dx = a->x - b->x, dz = a->z - b->z, r = a->r + b->r;

	return dx * dx + dz * dz >= r * r;
}

static void r36splus(void)
{
	const td_model *m = &td_model_r36splus, *r = &td_model_r36s;
	const td_part *dp = td_part_of(m, TD_DPAD), *a = td_part_of(m, TD_A), *b = td_part_of(m, TD_B);
	const td_part *x = td_part_of(m, TD_X), *y = td_part_of(m, TD_Y), *fn = td_part_of(m, TD_MENU);
	const td_part *se = td_part_of(m, TD_SELECT), *st = td_part_of(m, TD_START);
	const td_part *l3 = td_part_of(m, TD_L3), *r3 = td_part_of(m, TD_R3);
	const td_part *up = td_part_of(m, TD_VOLUP), *dn = td_part_of(m, TD_VOLDN), *pw = td_part_of(m, TD_POWER);
	const td_part *l1 = td_part_of(m, TD_L1), *l2 = td_part_of(m, TD_L2);
	const td_part *r2 = td_part_of(m, TD_R2), *r1 = td_part_of(m, TD_R1);
	const float half_w = m->body_w / 2.0f, half_h = m->body_h / 2.0f;
	const float glass_low = m->flat ? m->flat->glass.y - m->flat->glass.h / 2.0f : 0.0f;
	const td_part *front[] = { dp, a, b, x, y, fn, se, st, l3, r3 };
	bool inside = true, apart = true, under = true;
	unsigned i, j;
	int k;

	keys_once(m);
	ck(m->art == TD_ART_R36SPLUS && m->body_w > r->body_w && m->body_h > r->body_h,
	   "r36splus: its own art, a body wider and longer than the R36S's");
	for (i = 0; i < sizeof front / sizeof front[0]; i++) {
		const td_part *p = front[i];

		if (!p || p->face != TD_FACE_FRONT) { inside = false; continue; }
		inside &= p->x - p->r > -half_w && p->x + p->r < half_w && p->z - p->r > -half_h;
		under &= p->z + p->r < glass_low;
		for (j = i + 1; j < sizeof front / sizeof front[0]; j++)
			if (front[j]) apart &= clear(p, front[j]);
	}
	ck(inside, "r36splus: every front key on the front, inside the body");
	ck(under, "r36splus: every front key under the glass");
	ck(apart, "r36splus: no two front keys over each other");
	ck(dp && a && b && x && y && dp->x < 0.0f && a->x > y->x && x->z > b->z && y->x > 0.0f &&
	   x->x > y->x && x->x < a->x && b->x > y->x && b->x < a->x,
	   "r36splus: the d-pad on the left, A B X Y on the right, A right, B bottom, X top, Y left");
	ck(a && b && fn && se && st && a->r == td_part_of(r, TD_A)->r && fn->r == td_part_of(r, TD_MENU)->r &&
	   dp->r == td_part_of(r, TD_DPAD)->r, "r36splus: the R36S's keys, the same size");
	ck(fn && se && st && fn->x == 0.0f && near(se->x, -st->x) && se->z == st->z && se->z < fn->z,
	   "r36splus: FN in the middle, SELECT and START under it either side");
	ck(l3 && r3 && near(l3->x, -r3->x) && l3->z < se->z && l3->z == r3->z,
	   "r36splus: the sticks at the bottom, either side");
	ck(up && dn && up->face == TD_FACE_RIGHT && dn->face == TD_FACE_RIGHT && up->z > dn->z &&
	   near(up->z - up->r, dn->z + dn->r), "r36splus: the volume rocker on the right, VOL+ the top half");
	ck(pw && pw->face == TD_FACE_LEFT && pw->z > 30.0f && pw->z + pw->r < half_h,
	   "r36splus: POWER on the left side, near the top");
	ck(!td_part_of(m, TD_F1) && !td_part_of(m, TD_F2), "r36splus: no brightness keys of its own");
	for (k = 0; k < m->n_parts; k++)
		if (m->parts[k].face == TD_FACE_LEFT || m->parts[k].face == TD_FACE_RIGHT)
			ck(near(m->parts[k].x, pw->x) && pw->x > -R36SP_DEPTH / 2.0f &&
			   pw->x < -R36SP_DEPTH / 2.0f + R36SP_THIN,
			   "r36splus: a side key across the thin part");
	ck(l1 && l2 && r2 && r1 && l1->face == TD_FACE_LEDGE && l2->face == TD_FACE_LEDGE &&
	   r2->face == TD_FACE_LEDGE && r1->face == TD_FACE_LEDGE, "r36splus: L1 L2 R2 R1 on the ledge");
	ck(l1 && l2 && r2 && r1 && l1->x + l1->r <= l2->x - l2->r && l2->x + l2->r <= 0.0f &&
	   r2->x - r2->r >= 0.0f && r2->x + r2->r <= r1->x - r1->r &&
	   l1->x - l1->r >= -half_w && r1->x + r1->r <= half_w && l1->z < half_h,
	   "r36splus: L1, L2, R2, R1 from left to right, side by side, inside the body");
	ck(m->lean_centre > st->x + st->r - 0.01f && m->lean_centre < y->x,
	   "r36splus: FN, SELECT and START the middle, Y not");
	ck(view_is(m->right, 52.0f, m->right.s, 0.0f) && view_is(m->left, -52.0f, m->left.s, 0.0f) &&
	   m->back.deg >= 150.0f && m->back.deg <= 170.0f, "r36splus: the R36S's turns");
	ck(m->front.s * m->body_h > 0.97f * 81.0f * 3.55f && m->front.s * m->body_h < 1.03f * 81.0f * 3.55f,
	   "r36splus: as tall in the tutorial as the Pixel 2");
	ck(m->tab.s * m->body_h > 0.97f * 81.0f * 3.15f && m->tab.s * m->body_h < 1.03f * 81.0f * 3.15f,
	   "r36splus: as tall on the Controls tab as the Pixel 2");
	ck(m->right.s * m->body_h > 0.97f * r->right.s * r->body_h &&
	   m->right.s * m->body_h < 1.03f * r->right.s * r->body_h &&
	   m->back.s * m->body_h > 0.97f * r->back.s * r->body_h && m->back.s * m->body_h < 1.03f * r->back.s * r->body_h,
	   "r36splus: its sides and back as tall as the R36S's");
	ck(m->flat && m->keep_tour.w > 0 && m->keep_tab.w > 0, "r36splus: drawn flat, its kept boxes");
	ck(m->flat && m->flat->screen.w == m->flat->screen.h && m->flat->screen.w < m->flat->glass.w &&
	   m->flat->screen.h < m->flat->glass.h, "r36splus: a square screen inside its glass");
	ck(td_spins(m, 1u << TD_DPAD | 1u << TD_L1), "r36splus: the d-pad's lesson turns round to L1");
}

/* The Powkiddy RGB20S's as src/device/rgb20s_model.c draws it from
 * rgb20s_measures.h: a layout of its own on a body the R36S's size, each key
 * on its face, inside the body and clear of the glass and of the others,
 * the side keys across the thin part, the shoulders side by side on the
 * back's ridge, and the R36S's views. The numbers are the measures file's
 * alone, so a measured guess changes one place. */
static void rgb20s(void)
{
	const td_model *m = &td_model_rgb20s, *r = &td_model_r36s;
	const td_part *dp = td_part_of(m, TD_DPAD), *a = td_part_of(m, TD_A), *b = td_part_of(m, TD_B);
	const td_part *x = td_part_of(m, TD_X), *y = td_part_of(m, TD_Y), *fn = td_part_of(m, TD_MENU);
	const td_part *se = td_part_of(m, TD_SELECT), *st = td_part_of(m, TD_START);
	const td_part *l3 = td_part_of(m, TD_L3), *r3 = td_part_of(m, TD_R3);
	const td_part *up = td_part_of(m, TD_VOLUP), *dn = td_part_of(m, TD_VOLDN), *pw = td_part_of(m, TD_POWER);
	const td_part *l1 = td_part_of(m, TD_L1), *l2 = td_part_of(m, TD_L2);
	const td_part *r2 = td_part_of(m, TD_R2), *r1 = td_part_of(m, TD_R1);
	const float half_w = m->body_w / 2.0f, half_h = m->body_h / 2.0f;
	const float glass_low = m->flat ? m->flat->glass.y - m->flat->glass.h / 2.0f : 0.0f;
	const td_part *front[] = { dp, a, b, x, y, fn, se, st, l3, r3 };
	bool inside = true, apart = true, under = true;
	unsigned i, j;
	int k;

	keys_once(m);
	ck(m->art == TD_ART_RGB20S && near(m->body_w, 83.0f) && near(m->body_h, 120.0f),
	   "rgb20s: its own art, the listings' 83 x 120 body");
	for (i = 0; i < sizeof front / sizeof front[0]; i++) {
		const td_part *p = front[i];

		if (!p || p->face != TD_FACE_FRONT) { inside = false; continue; }
		inside &= p->x - p->r > -half_w && p->x + p->r < half_w && p->z - p->r > -half_h;
		under &= p->z + p->r < glass_low;
		for (j = i + 1; j < sizeof front / sizeof front[0]; j++)
			if (front[j]) apart &= clear(p, front[j]);
	}
	ck(inside, "rgb20s: every front key on the front, inside the body");
	ck(under, "rgb20s: every front key under the glass");
	ck(apart, "rgb20s: no two front keys over each other");
	ck(dp && a && b && x && y && dp->x < 0.0f && a->x > y->x && x->z > b->z && y->x > 0.0f &&
	   x->x > y->x && x->x < a->x && b->x > y->x && b->x < a->x,
	   "rgb20s: the d-pad on the left, A B X Y on the right, A right, B bottom, X top, Y left");
	ck(l3 && r3 && se && near(l3->x, -r3->x) && l3->z == r3->z && l3->z > se->z && l3->z > dp->z + dp->r,
	   "rgb20s: the sticks under the glass either side, over SELECT, START and the d-pad");
	ck(fn && se && st && fn->x == 0.0f && near(se->x, -st->x) && se->z == st->z && se->z > fn->z &&
	   fn->z > dp->z - dp->r && fn->r > se->r,
	   "rgb20s: SELECT and START either side of the middle, FN, wider, under them, level with the d-pad");
	ck(a && fn && dp && se && a->r == y->r && x->r == b->r && se->r == st->r && dp->r > a->r,
	   "rgb20s: A B X Y one size, SELECT and START one size");
	ck(up && dn && up->face == TD_FACE_RIGHT && dn->face == TD_FACE_RIGHT && up->z > dn->z &&
	   near(up->z - up->r, dn->z + dn->r), "rgb20s: the volume rocker on the right, VOL+ the top half");
	ck(pw && pw->face == TD_FACE_LEFT && pw->z > 30.0f && pw->z + pw->r < half_h,
	   "rgb20s: POWER on the left side, near the top");
	ck(!td_part_of(m, TD_F1) && !td_part_of(m, TD_F2), "rgb20s: no brightness keys of its own");
	for (k = 0; k < m->n_parts; k++)
		if (m->parts[k].face == TD_FACE_LEFT || m->parts[k].face == TD_FACE_RIGHT)
			ck(near(m->parts[k].x, pw->x) && pw->x > -RGB20S_DEPTH / 2.0f &&
			   pw->x < -RGB20S_DEPTH / 2.0f + RGB20S_THIN,
			   "rgb20s: a side key across the thin part");
	ck(l1 && l2 && r2 && r1 && l1->face == TD_FACE_LEDGE && l2->face == TD_FACE_LEDGE &&
	   r2->face == TD_FACE_LEDGE && r1->face == TD_FACE_LEDGE, "rgb20s: L1 L2 R2 R1 on the ridge");
	ck(l1 && l2 && r2 && r1 && l1->x + l1->r <= l2->x - l2->r && l2->x + l2->r <= 0.0f &&
	   r2->x - r2->r >= 0.0f && r2->x + r2->r <= r1->x - r1->r &&
	   l1->x - l1->r >= -half_w && r1->x + r1->r <= half_w && l1->z < half_h && l1->z > RGB20S_LEDGE_Z,
	   "rgb20s: L1, L2, R2, R1 from left to right, side by side, inside the body, standing up off the ridge");
	ck(m->lean_centre > st->x + st->r - 0.01f && m->lean_centre < y->x - y->r,
	   "rgb20s: FN, SELECT and START the middle, Y not");
	ck(!memcmp(&m->front, &r->front, sizeof m->front) && !memcmp(&m->right, &r->right, sizeof m->right) &&
	   !memcmp(&m->left, &r->left, sizeof m->left) && !memcmp(&m->back, &r->back, sizeof m->back) &&
	   !memcmp(&m->tab, &r->tab, sizeof m->tab),
	   "rgb20s: the R36S's views: it is as tall, so as tall in the tutorial and on the Controls tab");
	ck(m->flat && m->keep_tour.w > 0 && m->keep_tab.w > 0, "rgb20s: drawn flat, its kept boxes");
	ck(m->flat && near(m->flat->screen.w / m->flat->screen.h, 4.0f / 3.0f) &&
	   m->flat->screen.w < m->flat->glass.w && m->flat->screen.h < m->flat->glass.h,
	   "rgb20s: a 4:3 screen inside its glass");
	ck(td_spins(m, 1u << TD_DPAD | 1u << TD_L1), "rgb20s: the d-pad's lesson turns round to L1");
}

/* The Anbernic RG35XX SP's as src/device/rg35xxsp_model.c draws it from
 * rg35xxsp_measures.h, open flat: every key on the base under the hinge,
 * inside the body and clear of the others, the volume key on the left and
 * POWER on the right across the base's side, the shoulders side by side on
 * the base's top behind the lid, and as tall in the tutorial and on the
 * Controls tab as the Pixel 2. The numbers are the measures file's alone,
 * so a measured guess changes one place. */
static void rg35xxsp(void)
{
	const td_model *m = &td_model_rg35xxsp, *p2 = &td_model_pixel2, *r = &td_model_r36s;
	const td_part *dp = td_part_of(m, TD_DPAD), *a = td_part_of(m, TD_A), *b = td_part_of(m, TD_B);
	const td_part *x = td_part_of(m, TD_X), *y = td_part_of(m, TD_Y), *mn = td_part_of(m, TD_MENU);
	const td_part *se = td_part_of(m, TD_SELECT), *st = td_part_of(m, TD_START);
	const td_part *up = td_part_of(m, TD_VOLUP), *dn = td_part_of(m, TD_VOLDN), *pw = td_part_of(m, TD_POWER);
	const td_part *l1 = td_part_of(m, TD_L1), *l2 = td_part_of(m, TD_L2);
	const td_part *r2 = td_part_of(m, TD_R2), *r1 = td_part_of(m, TD_R1);
	const float half_w = m->body_w / 2.0f, half_h = m->body_h / 2.0f;
	const td_part *front[] = { dp, a, b, x, y, mn, se, st };
	bool inside = true, apart = true, base = true;
	unsigned i, j;
	int k;

	keys_once(m);
	ck(m->art == TD_ART_RG35XXSP && near(m->body_w, 89.0f) && near(m->body_h, 160.4f),
	   "rg35xxsp: its own art, 89 wide and 160.4 tall open");
	for (i = 0; i < sizeof front / sizeof front[0]; i++) {
		const td_part *p = front[i];

		if (!p || p->face != TD_FACE_FRONT) { inside = false; continue; }
		inside &= p->x - p->r > -half_w && p->x + p->r < half_w && p->z - p->r > -half_h;
		base &= p->z + p->r < RG35XXSP_HINGE_LOW;
		for (j = i + 1; j < sizeof front / sizeof front[0]; j++)
			if (front[j]) apart &= clear(p, front[j]);
	}
	ck(inside, "rg35xxsp: every front key on the front, inside the body");
	ck(base, "rg35xxsp: every front key on the base, under the hinge");
	ck(apart, "rg35xxsp: no two front keys over each other");
	ck(m->flat && m->flat->glass.y - m->flat->glass.h / 2.0f > RG35XXSP_HINGE_TOP &&
	   m->flat->glass.y + m->flat->glass.h / 2.0f < half_h && m->flat->glass.w < m->body_w,
	   "rg35xxsp: the glass in the lid, over the hinge");
	ck(dp && a && b && x && y && dp->x < 0.0f && a->x > y->x && x->z > b->z && y->x > 0.0f &&
	   x->x > y->x && x->x < a->x && b->x > y->x && b->x < a->x && near(a->z, y->z) && near(x->x, b->x),
	   "rg35xxsp: the d-pad on the left, A B X Y on the right, A right, B bottom, X top, Y left");
	ck(mn && se && st && mn->x == 0.0f && near(se->x, -st->x) && se->z == st->z && mn->z > x->z &&
	   se->z < b->z - b->r && se->z < dp->z - dp->r,
	   "rg35xxsp: MENU in the middle over A B X Y, SELECT and START either side of the middle at the bottom");
	ck(a->r == y->r && x->r == b->r && a->r == x->r && se->r == st->r && dp->r > a->r,
	   "rg35xxsp: A B X Y one size, SELECT and START one size");
	ck(up && dn && up->face == TD_FACE_LEFT && dn->face == TD_FACE_LEFT && up->z > dn->z &&
	   near(up->z - up->r, dn->z + dn->r) && up->z + up->r < RG35XXSP_HINGE_LOW,
	   "rg35xxsp: the volume key on the base's left side, VOL+ the top half");
	ck(pw && pw->face == TD_FACE_RIGHT && pw->z + pw->r < RG35XXSP_HINGE_LOW && pw->z - pw->r > -half_h,
	   "rg35xxsp: POWER on the base's right side");
	ck(!td_part_of(m, TD_F1) && !td_part_of(m, TD_F2) && !td_part_of(m, TD_L3) && !td_part_of(m, TD_R3) &&
	   !td_part_of(m, TD_HOME), "rg35xxsp: no brightness keys, no sticks, no HOME");
	for (k = 0; k < m->n_parts; k++)
		if (m->parts[k].face == TD_FACE_LEFT || m->parts[k].face == TD_FACE_RIGHT)
			ck(m->parts[k].x > -RG35XXSP_BASE_DEPTH / 2.0f && m->parts[k].x < RG35XXSP_BASE_DEPTH / 2.0f,
			   "rg35xxsp: a side key across the base's side");
	ck(l1 && l2 && r2 && r1 && l1->face == TD_FACE_LEDGE && l2->face == TD_FACE_LEDGE &&
	   r2->face == TD_FACE_LEDGE && r1->face == TD_FACE_LEDGE, "rg35xxsp: L1 L2 R2 R1 on the base's top");
	ck(l1 && l2 && r2 && r1 && l1->x + l1->r <= l2->x - l2->r && l2->x + l2->r <= 0.0f &&
	   r2->x - r2->r >= 0.0f && r2->x + r2->r <= r1->x - r1->r &&
	   l1->x - l1->r >= -half_w && r1->x + r1->r <= half_w && l1->z > RG35XXSP_LEDGE_Z && l1->z < RG35XXSP_HINGE_TOP + 2.0f,
	   "rg35xxsp: L1, L2, R2, R1 from left to right, side by side, inside the body, standing up off the base's top");
	ck(m->lean_centre > st->x + st->r - 0.01f && m->lean_centre < y->x,
	   "rg35xxsp: MENU, SELECT and START the middle, Y not");
	ck(m->front.s * m->body_h > 0.97f * p2->front.s * p2->body_h &&
	   m->front.s * m->body_h < 1.03f * p2->front.s * p2->body_h &&
	   m->tab.s * m->body_h > 0.97f * p2->tab.s * p2->body_h && m->tab.s * m->body_h < 1.03f * p2->tab.s * p2->body_h,
	   "rg35xxsp: as tall in the tutorial and on the Controls tab as the Pixel 2");
	ck(m->right.s * m->body_h > 0.97f * r->right.s * r->body_h &&
	   m->right.s * m->body_h < 1.03f * r->right.s * r->body_h &&
	   m->back.s * m->body_h > 0.97f * r->back.s * r->body_h && m->back.s * m->body_h < 1.03f * r->back.s * r->body_h,
	   "rg35xxsp: its sides and back as tall as the R36S's");
	ck(m->flat && m->keep_tour.w > 0 && m->keep_tab.w > 0, "rg35xxsp: drawn flat, its kept boxes");
	ck(m->flat && near(m->flat->screen.w / m->flat->screen.h, 4.0f / 3.0f) &&
	   m->flat->screen.w < m->flat->glass.w && m->flat->screen.h < m->flat->glass.h,
	   "rg35xxsp: a 4:3 screen inside its glass");
	ck(td_spins(m, 1u << TD_DPAD | 1u << TD_L1), "rg35xxsp: the d-pad's lesson turns round to L1");
}

/* The TrimUI Brick Pro: TrimUI's sheet's 86 x 130 body and the key places
 * its straight views give (src/device/brickpro_measures.h), the Brick's
 * layout with two sticks, HOME on the left side, and the Brick's views at
 * its size */
static void brickpro(void)
{
	const td_model *m = &td_model_brickpro, *br = &td_model_brick;
	const td_part *dp = td_part_of(m, TD_DPAD), *a = td_part_of(m, TD_A), *b = td_part_of(m, TD_B);
	const td_part *x = td_part_of(m, TD_X), *y = td_part_of(m, TD_Y), *mn = td_part_of(m, TD_MENU);
	const td_part *se = td_part_of(m, TD_SELECT), *st = td_part_of(m, TD_START);
	const td_part *f1 = td_part_of(m, TD_F1), *f2 = td_part_of(m, TD_F2);
	const td_part *l3 = td_part_of(m, TD_L3), *r3 = td_part_of(m, TD_R3);
	const td_part *up = td_part_of(m, TD_VOLUP), *dn = td_part_of(m, TD_VOLDN), *home = td_part_of(m, TD_HOME);
	const td_part *pw = td_part_of(m, TD_POWER);
	const td_part *l1 = td_part_of(m, TD_L1), *l2 = td_part_of(m, TD_L2);
	const td_part *r2 = td_part_of(m, TD_R2), *r1 = td_part_of(m, TD_R1);
	const float half_w = m->body_w / 2.0f, half_h = m->body_h / 2.0f;
	const float glass_low = m->flat ? m->flat->glass.y - m->flat->glass.h / 2.0f : 0.0f;
	const td_part *front[] = { dp, a, b, x, y, mn, se, st, f1, f2, l3, r3 };
	bool inside = true, apart = true, under = true;
	unsigned i, j;
	int k;

	keys_once(m);
	ck(m->art == TD_ART_BRICKPRO && m->body_w == 86.0f && m->body_h == 130.0f,
	   "brickpro: its own art, TrimUI's 86 x 130 body");
	for (i = 0; i < sizeof front / sizeof front[0]; i++) {
		const td_part *p = front[i];

		if (!p || p->face != TD_FACE_FRONT) { inside = false; continue; }
		inside &= p->x - p->r > -half_w && p->x + p->r < half_w && p->z - p->r > -half_h;
		under &= p->z + p->r < glass_low;
		for (j = i + 1; j < sizeof front / sizeof front[0]; j++)
			if (front[j]) apart &= clear(p, front[j]);
	}
	ck(inside, "brickpro: every front key on the front, inside the body");
	ck(under, "brickpro: every front key under the glass");
	ck(apart, "brickpro: no two front keys over each other");
	ck(dp && a && b && x && y && dp->x < 0.0f && a->x > y->x && x->z > b->z && y->x > 0.0f &&
	   near(x->x, b->x) && near(a->z, y->z) && x->x > y->x && x->x < a->x,
	   "brickpro: the d-pad on the left, A B X Y on the right, A right, B bottom, X top, Y left");
	ck(dp && a && fabsf(dp->z - a->z) < 0.5f && near(dp->x, -25.7f) && near(dp->r, 10.3f) && near(a->r, 3.95f),
	   "brickpro: the d-pad and A B X Y on one line, the views' sizes");
	ck(f1 && f2 && near(f1->x, -f2->x) && f1->z == f2->z && f1->x > dp->x + dp->r && f2->x < y->x - y->r &&
	   near(f1->r, br->parts[5].r), "brickpro: F1 and F2 between the d-pad and Y, the Brick's pills");
	ck(l3 && r3 && near(l3->x, -r3->x) && l3->z == r3->z && l3->z < dp->z - dp->r && l3->z > mn->z + mn->r,
	   "brickpro: the sticks under the d-pad and A B X Y, either side, over the bottom keys");
	ck(mn && se && st && mn->x < se->x && se->x < st->x && near(se->x, 0.0f) && mn->z == se->z &&
	   se->z == st->z && near(mn->x, -st->x), "brickpro: MENU, SELECT and START along the bottom, SELECT in the middle");
	ck(up && dn && home && up->face == TD_FACE_LEFT && dn->face == TD_FACE_LEFT && home->face == TD_FACE_LEFT &&
	   up->z > dn->z && dn->z - dn->r > home->z + home->r, "brickpro: VOL+, VOL- and then HOME on the left side");
	ck(pw && pw->face == TD_FACE_RIGHT && pw->z + pw->r < BRICKPRO_SWITCH_Z - BRICKPRO_SWITCH_L / 2.0f,
	   "brickpro: POWER on the right side, under the slide switch");
	for (k = 0; k < m->n_parts; k++)
		if (m->parts[k].face == TD_FACE_LEFT || m->parts[k].face == TD_FACE_RIGHT)
			ck(near(m->parts[k].x, pw->x) && pw->x > -BRICKPRO_DEPTH / 2.0f &&
			   pw->x < -BRICKPRO_DEPTH / 2.0f + BRICKPRO_THIN, "brickpro: a side key across the thin part");
	ck(l1 && l2 && r2 && r1 && l1->face == TD_FACE_LEDGE && l2->face == TD_FACE_LEDGE &&
	   r2->face == TD_FACE_LEDGE && r1->face == TD_FACE_LEDGE, "brickpro: L1 L2 R2 R1 on the ledge");
	ck(l1 && l2 && r2 && r1 && l1->x + l1->r <= l2->x - l2->r && l2->x + l2->r <= -BRICKPRO_USB_W / 2.0f &&
	   r2->x - r2->r >= BRICKPRO_USB_W / 2.0f && r2->x + r2->r <= r1->x - r1->r &&
	   l1->x - l1->r >= -half_w && r1->x + r1->r <= half_w && l1->z < half_h,
	   "brickpro: L1, L2, the USB-C housing, R2, R1 from left to right, inside the body");
	ck(m->lean_centre > st->x + st->r - 0.01f && m->lean_centre < y->x - y->r,
	   "brickpro: MENU, SELECT, START, F1 and F2 the middle, Y not");
	ck(view_is(m->right, br->right.deg, m->right.s, 0.0f) && view_is(m->left, br->left.deg, m->left.s, 0.0f) &&
	   m->back.deg == br->back.deg && m->back.pitch == br->back.pitch, "brickpro: the Brick's turns");
	ck(m->front.s * m->body_h > 0.97f * 81.0f * 3.55f && m->front.s * m->body_h < 1.03f * 81.0f * 3.55f,
	   "brickpro: as tall in the tutorial as the Pixel 2");
	ck(m->tab.s * m->body_h > 0.97f * 81.0f * 3.15f && m->tab.s * m->body_h < 1.03f * 81.0f * 3.15f,
	   "brickpro: as tall on the Controls tab as the Pixel 2");
	ck(m->right.s * m->body_h > 0.97f * br->right.s * br->body_h &&
	   m->right.s * m->body_h < 1.03f * br->right.s * br->body_h &&
	   m->back.s * m->body_h > 0.97f * br->back.s * br->body_h && m->back.s * m->body_h < 1.03f * br->back.s * br->body_h,
	   "brickpro: its sides and back as tall as the Brick's");
	ck(m->flat && m->keep_tour.w > 0 && m->keep_tab.w > 0, "brickpro: drawn flat, its kept boxes");
	ck(m->flat && m->flat->screen.w < m->flat->glass.w && m->flat->screen.h < m->flat->glass.h &&
	   near(m->flat->screen.w / m->flat->screen.h, 4.0f / 3.0f), "brickpro: a 4:3 screen inside its glass");
	ck(m->flat && m->flat->n_sticks == 2, "brickpro: its two sticks drawn flat");
	ck(td_spins(m, 1u << TD_DPAD | 1u << TD_L1), "brickpro: the d-pad's lesson turns round to L1");
	ck(!td_part_of(&td_model_brick, TD_HOME) && !td_part_of(&td_model_brick, TD_L3),
	   "brick: no HOME and no sticks");
}

static void g350(void)
{
	const td_model *m = &td_model_g350;
	const td_part *up = td_part_of(m, TD_VOLUP), *dn = td_part_of(m, TD_VOLDN);
	const td_part *pw = td_part_of(m, TD_POWER);
	const td_part *l1 = td_part_of(m, TD_L1), *l2 = td_part_of(m, TD_L2);
	const td_part *r2 = td_part_of(m, TD_R2), *r1 = td_part_of(m, TD_R1);
	int i;

	keys_once(m);
	ck(m->art == TD_ART_G350 && m->body_w == 81.0f && m->body_h == 128.0f, "g350: its art, its 81 x 128 body");
	ck(is(m, TD_DPAD, TD_FACE_FRONT, -22.7f, -16.9f, 11.4f), "g350: the d-pad on the left, under the glass");
	ck(is(m, TD_A, TD_FACE_FRONT, 31.2f, -17.0f, 4.0f) && is(m, TD_B, TD_FACE_FRONT, 23.0f, -25.2f, 4.0f) &&
	   is(m, TD_X, TD_FACE_FRONT, 23.0f, -8.8f, 4.0f) && is(m, TD_Y, TD_FACE_FRONT, 14.8f, -17.0f, 4.0f),
	   "g350: A B X Y on the right, A right, B bottom, X top, Y left");
	ck(is(m, TD_MENU, TD_FACE_FRONT, 0.0f, -8.8f, 2.75f) && is(m, TD_SELECT, TD_FACE_FRONT, -6.8f, -29.9f, 4.1f) &&
	   is(m, TD_START, TD_FACE_FRONT, 6.8f, -29.9f, 4.1f), "g350: M level with X, SELECT and START angled below");
	ck(is(m, TD_L3, TD_FACE_FRONT, -21.6f, -44.8f, 7.7f) && is(m, TD_R3, TD_FACE_FRONT, 21.6f, -44.8f, 7.7f),
	   "g350: the sticks under the d-pad and A B X Y");
	ck(up && dn && up->face == TD_FACE_LEFT && dn->face == TD_FACE_LEFT && up->z > dn->z &&
	   near(up->z - up->r, dn->z + dn->r), "g350: the volume rocker on the left, VOL+ the top half");
	ck(pw && pw->face == TD_FACE_RIGHT && pw->z > 45.0f, "g350: POWER on the right side, near the top");
	ck(!td_part_of(m, TD_F1) && !td_part_of(m, TD_F2), "g350: no brightness keys of its own");
	for (i = 0; i < m->n_parts; i++)
		if (m->parts[i].face == TD_FACE_LEFT || m->parts[i].face == TD_FACE_RIGHT)
			ck(near(m->parts[i].x, -11.0f + 14.5f / 2.0f), "g350: a side key across the thin part's middle");
	ck(l1 && l2 && r2 && r1 && l1->face == TD_FACE_LEDGE && l2->face == TD_FACE_LEDGE &&
	   r2->face == TD_FACE_LEDGE && r1->face == TD_FACE_LEDGE, "g350: L1 L2 R2 R1 on the ledge");
	ck(l1->x < l2->x && l2->x < 0.0f && r2->x > 0.0f && r2->x < r1->x &&
	   l1->x - l1->r >= -40.5f && r1->x + r1->r <= 40.5f, "g350: L1, L2, R2, R1 from left to right, inside the body");
	ck(m->lean_centre > 6.8f + 4.1f - 0.01f && m->lean_centre < 14.8f, "g350: M, SELECT and START the middle, Y not");
	ck(m->flat && m->keep_tour.w > 0 && m->keep_tab.w > 0, "g350: drawn flat, its kept boxes");
	ck(td_spins(m, 1u << TD_DPAD | 1u << TD_L1), "g350: the d-pad's lesson turns round to L1");
}

/* td_swing: held on the front, turned round, held on the back, turned
 * back, and again; td_spins only with keys on the back ledge and off it */
static void spin(void)
{
	const int h = DS_MS_HOLD_SPIN, s = DS_MS_SPIN;
	float last = 0.0f;
	bool steps = true;
	int ms;

	ck(td_swing(-50) == 0.0f && td_swing(0) == 0.0f && td_swing(h) == 0.0f,
	   "td_swing: on the front, before and through its first hold");
	ck(td_swing(h + s / 2) == 0.5f && td_swing(h + s) == 1.0f && td_swing(2 * h + s) == 1.0f,
	   "td_swing: half way round at half the turn, on the back through its hold");
	ck(td_swing(2 * h + s + s / 2) == 0.5f && td_swing(2 * (h + s)) == 0.0f &&
	   td_swing(2 * (h + s) + h + s) == 1.0f, "td_swing: back again, and the same round after");
	/* No jump anywhere: a few milliseconds never move it more than a turn's step */
	for (ms = 0; ms <= 4 * (h + s); ms += 5) {
		const float k = td_swing(ms);

		if (k < 0.0f || k > 1.0f || fabsf(k - last) > 0.02f) steps = false;
		last = k;
	}
	ck(steps, "td_swing: between 0 and 1, and smooth, every 5 ms of two rounds");
	ck(td_spins(&td_model_brick, 1u << TD_DPAD | 1u << TD_L1) &&
	   td_spins(&td_model_brick, 1u << TD_SELECT | 1u << TD_R2), "td_spins: the Brick's front keys with a shoulder");
	ck(!td_spins(&td_model_brick, 1u << TD_L1 | 1u << TD_R1) && !td_spins(&td_model_brick, 1u << TD_DPAD) &&
	   !td_spins(&td_model_brick, 0), "td_spins: shoulders alone, front keys alone, or nothing");
	ck(!td_spins(&td_model_pixel2, 1u << TD_DPAD | 1u << TD_L1) && !td_spins(NULL, 1u << TD_L1),
	   "td_spins: the Pixel 2's shoulders are on its top, no model is none");
}

static void pixel2(void)
{
	const td_model *m = &td_model_pixel2;

	keys_once(m);
	ck(m->art == TD_ART_PIXEL2 && m->body_w == 63.0f && m->body_h == 81.0f && m->lean_centre == 8.0f,
	   "pixel2: its art, its 63 x 81 body, SELECT and START in the middle");
	ck(is(m, TD_DPAD, TD_FACE_FRONT, -16.9f, -21.0f, 9.0f), "pixel2: the d-pad");
	ck(is(m, TD_A, TD_FACE_FRONT, 23.6f, -21.5f, 3.05f) && is(m, TD_B, TD_FACE_FRONT, 16.9f, -28.2f, 3.05f) &&
	   is(m, TD_X, TD_FACE_FRONT, 16.9f, -14.8f, 3.05f) && is(m, TD_Y, TD_FACE_FRONT, 10.2f, -21.5f, 3.05f),
	   "pixel2: A B X Y");
	ck(is(m, TD_SELECT, TD_FACE_FRONT, -3.8f, -29.6f, 2.85f) && is(m, TD_START, TD_FACE_FRONT, 4.0f, -29.6f, 2.85f),
	   "pixel2: SELECT and START");
	ck(is(m, TD_MENU, TD_FACE_RIGHT, -1.54f, 17.13f, 2.65f) && is(m, TD_POWER, TD_FACE_RIGHT, -1.74f, 6.65f, 4.9f),
	   "pixel2: MENU and POWER on the right side");
	ck(is(m, TD_VOLUP, TD_FACE_LEFT, -1.82f, 16.52f, 2.95f) && is(m, TD_VOLDN, TD_FACE_LEFT, -1.82f, 7.05f, 2.95f),
	   "pixel2: the volume keys on the left side");
	ck(is(m, TD_L1, TD_FACE_TOP, -23.9f, 41.7f, 7.55f) && is(m, TD_R1, TD_FACE_TOP, 23.9f, 41.7f, 7.55f) &&
	   is(m, TD_L2, TD_FACE_TOP, -12.6f, 41.7f, 3.7f) && is(m, TD_R2, TD_FACE_TOP, 12.6f, 41.7f, 3.7f),
	   "pixel2: the shoulders on the top edge, L1/R1 outside");
	ck(!td_part_of(m, TD_F1) && !td_part_of(m, TD_F2) && !td_part_of(m, TD_KEYS), "pixel2: no F1, F2");
	ck(view_is(m->front, 10.0f, 3.55f, 0.0f) && view_is(m->right, 52.0f, 3.95f, 0.0f) &&
	   view_is(m->left, -52.0f, 3.95f, 0.0f) && view_is(m->both, 0.0f, 3.45f, 0.0f) &&
	   view_is(m->top, 10.0f, 3.55f, TD_PITCH_DEG), "pixel2: the tutorial's five views");
	ck(m->keep_tour.l == 0 && m->keep_tour.t == 66 && m->keep_tour.w == 304 && m->keep_tour.h == 382,
	   "pixel2: the tutorial's kept box");
	ck(m->keep_tab.l == 128 && m->keep_tab.t == 176 && m->keep_tab.w == 261 && m->keep_tab.h == 336,
	   "pixel2: the Controls tab's kept box");
	ck(view_is(m->tab, 10.0f, 3.15f, 0.0f), "pixel2: the Controls tab's pose, 3.15 turned 10");
	{
		int i, ledge = 0;

		for (i = 0; i < m->n_parts; i++) ledge += m->parts[i].face == TD_FACE_LEDGE;
		ck(!ledge && view_is(m->back, m->front.deg, m->front.s, m->front.pitch),
		   "pixel2: no key on a ledge, its back view the front");
	}
}

/* Each handheld's model as measured (docs/porting.md, step 5): a row for
 * every handheld in config/handhelds whose profile has a model of its own */
static const struct { const char *id; const td_model *model; void (*facts)(void); } FACTS[] = {
	{ "pixel2", &td_model_pixel2, pixel2 },
	{ "brick", &td_model_brick, brick },
	{ "smartpro", &td_model_smartpro, smartpro },
	{ "r36s", &td_model_r36s, r36s },
	{ "g350", &td_model_g350, g350 },
	{ "r36splus", &td_model_r36splus, r36splus },
	{ "r36h", &td_model_r36h, r36h },
	{ "rgb20s", &td_model_rgb20s, rgb20s },
	{ "r46h", &td_model_r46h, r46h },
	{ "r36hpromax", &td_model_r36hpromax, r36hpromax },
	{ "brickpro", &td_model_brickpro, brickpro },
	{ "smartpros", &td_model_smartpros, smartpros },
	{ "rg35xxsp", &td_model_rg35xxsp, rg35xxsp },
};

#define ZY_PROFILE(id) &device_profile_##id,
static const device_profile *const HANDHELDS[] = { ZY_HANDHELDS(ZY_PROFILE) };
#undef ZY_PROFILE

int main(void)
{
	size_t i, j;
	char what[200];

	for (i = 0; i < sizeof HANDHELDS / sizeof HANDHELDS[0]; i++) {
		const device_profile *p = HANDHELDS[i];
		bool found = false;

		/* None yet, or another's (profile.h): nothing of its own to hold */
		if (!p->model || p->model_borrowed) continue;
		for (j = 0; j < sizeof FACTS / sizeof FACTS[0]; j++)
			if (!strcmp(FACTS[j].id, p->id)) {
				found = true;
				snprintf(what, sizeof what, "%s: its profile's model is the one its row measures", p->id);
				ck(p->model == FACTS[j].model, what);
				FACTS[j].facts();
			}
		snprintf(what, sizeof what, "%s (config/handhelds) has a model and no row in tools/model-check.c's "
		         "FACTS: give it its measures (docs/porting.md, step 5)", p->id);
		ck(found, what);
	}
	spin();
	if (fails) {
		printf("model: %d of %d checks failed\n", fails, checks);
		return 1;
	}
	printf("model: %d checks passed\n", checks);
	return 0;
}
