/* tools/zychord.h: MENU+START held a second fires once, in either order,
 * and again only after both are let go; HOME, where a handheld has it,
 * fires at its press, once a press; each handheld zyhome runs on has its
 * MENU, START and HOME from its own input table, and each image's zyhome
 * reads every code of the handhelds it carries. Built with every
 * handheld's profile and build (config/handhelds, src/device/handhelds.h),
 * so a handheld whose payload carries zyhome is held here from the day it
 * is listed, or fails for want of its row in FACTS. */
#include <stdio.h>
#include <string.h>
#include "zychord.h"
#include "../src/device/profile.h"
#include "../src/device/build.h"
#include "../src/device/evcode.h"
/* What each image's zyhome reads (mk/cross.mk: <ID>_IMAGE_INPUT) */
#include "../src/device/pixel2_input.h"
#include "../src/device/brick_input.h"
#include "../src/device/r36s_input.h"
#include "../src/device/g350_input.h"
#include "../src/device/smartpro_input.h"

static int fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL: %s\n", m); fails++; } } while (0)

/* MENU's and START's codes, as each handheld's keys send them: one row for
 * each handheld whose payload carries zyhome (DEV_HELPER_ZYHOME in its
 * src/device/<id>_build.c). FUNCTION on the Pixel 2; MENU on the Brick and
 * the Smart Pro, FN on the R36S and the R36S Plus (the same pins) and M
 * on the BatleXP G350, all BTN_MODE; START BTN_START on all (each from its
 * src/device/<id>_input.h's source). A handheld with no MENU key has its
 * MENU Button's first choice there (src/menubutton.h, mb_default): the
 * R36H's R3 and the R46H's, the R36S's tree with no key on FN's pin. HOME, the code its
 * table maps to IN_HOME, -1 for none */
static const struct { const char *id; int menu, start; in_button as; int home; } FACTS[] = {
	{ "pixel2", EVC_BTN_TRIGGER_HAPPY1, EVC_BTN_START, IN_NONE, -1 },
	{ "brick", EVC_BTN_MODE, EVC_BTN_START, IN_NONE, -1 },
	{ "smartpro", EVC_BTN_MODE, EVC_BTN_START, IN_NONE, -1 },
	{ "r36s", EVC_BTN_MODE, EVC_BTN_START, IN_NONE, -1 },
	{ "rg35xxsp", EVC_BTN_MODE, EVC_BTN_START, IN_NONE, -1 },
	{ "g350", EVC_BTN_MODE, EVC_BTN_START, IN_NONE, -1 },
	{ "r36splus", EVC_BTN_MODE, EVC_BTN_START, IN_NONE, -1 },
	{ "r36h", EVC_BTN_THUMBR, EVC_BTN_START, IN_R3, -1 },
	/* The R46H: the R36H's keys, its MENU R3 too */
	{ "r46h", EVC_BTN_THUMBR, EVC_BTN_START, IN_R3, -1 },
	/* The Powkiddy RGB20S: the R36S's FN, on a pill of its own */
	{ "rgb20s", EVC_BTN_MODE, EVC_BTN_START, IN_NONE, -1 },
	/* The R36Max: the clone tree's FN and START, as the R36S's */
	{ "r36max", EVC_BTN_MODE, EVC_BTN_START, IN_NONE, -1 },
	/* The Brick Pro: the Brick's MENU and START, and HOME, KEY_HOMEPAGE,
	 * as TrimUI's pad sends it */
	{ "brickpro", EVC_BTN_MODE, EVC_BTN_START, IN_NONE, EVC_KEY_HOMEPAGE },
	/* The Smart Pro S: sppad's MENU and START, as the Smart Pro's, and HOME,
	 * KEY_HOMEPAGE, as its LRADC sends it (TrimUI's tree) */
	{ "smartpros", EVC_BTN_MODE, EVC_BTN_START, IN_NONE, EVC_KEY_HOMEPAGE },
};

/* Every handheld in config/handhelds, and every image's build */
#define ZY_ROW(id) &device_profile_##id,
static const device_profile *const HANDHELDS[] = { ZY_HANDHELDS(ZY_ROW) };
#undef ZY_ROW
#define ZY_ROW(id) &device_build_##id,
static const dev_build *const IMAGES[] = { ZY_IMAGES(ZY_ROW) };
#undef ZY_ROW

/* The build of the image `p` runs: its own, or for a handheld another's
 * image carries (a line "id image" in config/handhelds), the one its card
 * folder names; NULL for none */
static const dev_build *build_of(const device_profile *p)
{
	size_t i;

	for (i = 0; i < sizeof IMAGES / sizeof IMAGES[0]; i++)
		if (!strcmp(IMAGES[i]->id, p->id)) return IMAGES[i];
	for (i = 0; p->userdata && i < sizeof IMAGES / sizeof IMAGES[0]; i++)
		if (!strcmp(IMAGES[i]->id, p->userdata)) return IMAGES[i];
	return NULL;
}

/* The table's MENU and START are the codes it maps to them, and nothing
 * else it sends is either */
static void table(const char *name, const dev_input *in, int menu, int start, in_button as)
{
	char m[96];
	int i, others = 0;

	snprintf(m, sizeof m, "%s: MENU is its table's code", name);
	CHECK(zychord_btn_of_as(in, menu, as) == ZC_MENU, m);
	snprintf(m, sizeof m, "%s: START is its table's code", name);
	CHECK(zychord_btn_of_as(in, start, as) == ZC_START, m);
	for (i = 0; i < in->n_keys; i++)
		if (in->keys[i].code != menu && in->keys[i].code != start &&
		    zychord_btn_of_as(in, in->keys[i].code, as) != ZC_NONE &&
		    zychord_btn_of_as(in, in->keys[i].code, as) != ZC_HOME)
			others++;
	snprintf(m, sizeof m, "%s: no other key is MENU or START", name);
	CHECK(!others, m);
}

/* HOME is the code the table maps to it, `home`, or none at all (-1) */
static void home_key(const char *name, const dev_input *in, int home)
{
	char m[96];
	int i, homes = 0;

	for (i = 0; i < in->n_keys; i++)
		if (zychord_btn_of(in, in->keys[i].code) == ZC_HOME) homes += in->keys[i].code == home ? 1 : 2;
	snprintf(m, sizeof m, home < 0 ? "%s: no HOME" : "%s: HOME is its table's code, and only it", name);
	CHECK(homes == (home < 0 ? 0 : 1), m);
}

/* START+SELECT held ZYRESCUE_MS (zyrescue): once a hold, the two alone */
static void rescue(void)
{
	zyrescue r;

	zyrescue_init(&r);
	CHECK(zyrescue_wait(&r, 0) == -1, "rescue: nothing held, no limit to the poll");
	zyrescue_key(&r, IN_SELECT, true, 100);
	CHECK(!zyrescue_due(&r, 100 + 2 * ZYRESCUE_MS), "rescue: SELECT alone, however long, is nothing");
	zyrescue_key(&r, IN_START, true, 1000);
	CHECK(zyrescue_wait(&r, 1000) == ZYRESCUE_MS && !zyrescue_due(&r, 1000 + ZYRESCUE_MS - 1), "rescue: not before its time");
	CHECK(zyrescue_due(&r, 1000 + ZYRESCUE_MS), "rescue: START+SELECT held is due");
	CHECK(!zyrescue_due(&r, 1000 + 3 * ZYRESCUE_MS) && zyrescue_wait(&r, 1000 + 3 * ZYRESCUE_MS) == -1, "rescue: once a hold");
	zyrescue_key(&r, IN_START, false, 50000);
	zyrescue_key(&r, IN_START, true, 50100);
	CHECK(!zyrescue_due(&r, 55000) && zyrescue_due(&r, 50100 + ZYRESCUE_MS), "rescue: again after one was let go");
	/* The soft reset, and a button that comes under them */
	zyrescue_init(&r);
	zyrescue_key(&r, IN_ACCEPT, true, 0);
	zyrescue_key(&r, IN_START, true, 0);
	zyrescue_key(&r, IN_SELECT, true, 0);
	CHECK(!zyrescue_due(&r, 5 * ZYRESCUE_MS), "rescue: A with them is the game's combo");
	zyrescue_key(&r, IN_ACCEPT, false, 60000);
	CHECK(!zyrescue_due(&r, 60000 + ZYRESCUE_MS - 1) && zyrescue_due(&r, 60000 + ZYRESCUE_MS), "rescue: counted from A's let-go");
	zyrescue_init(&r);
	zyrescue_key(&r, IN_START, true, 0);
	zyrescue_key(&r, IN_SELECT, true, 0);
	zyrescue_key(&r, IN_VOLUP, true, 5000);
	CHECK(zyrescue_due(&r, ZYRESCUE_MS), "rescue: a volume key with them changes nothing");
	CHECK(ZYRESCUE_MS >= 2 * 5000, "rescue: well past Hold to Unlock's longest, 5 s");
}

int main(void)
{
	zychord c;
	/* Each image's own handheld's table, and what its zyhome reads */
	const dev_input px2_own = PIXEL2_INPUT, brick_own = BRICK_INPUT, r36s_own = R36S_INPUT,
	                g350_own = G350_INPUT, sp_own = SMARTPRO_INPUT;
	const dev_input px2_img = PIXEL2_IMAGE_INPUT, brick_img = BRICK_IMAGE_INPUT, r36s_img = R36S_IMAGE_INPUT,
	                g350_img = G350_IMAGE_INPUT, sp_img = SMARTPRO_IMAGE_INPUT;
	size_t i, j;
	int carried = 0, k, l;

	rescue();

	for (i = 0; i < sizeof HANDHELDS / sizeof HANDHELDS[0]; i++) {
		const device_profile *p = HANDHELDS[i];
		const dev_build *b = build_of(p);
		char m[192];
		bool found = false;

		snprintf(m, sizeof m, "%s (config/handhelds): no build of its own, and none its card folder names", p->id);
		CHECK(b != NULL, m);
		if (!b || !(b->helpers & DEV_HELPER_ZYHOME)) continue;
		carried++;
		for (j = 0; j < sizeof FACTS / sizeof FACTS[0]; j++) {
			if (strcmp(FACTS[j].id, p->id)) continue;
			found = true;
			table(p->id, &p->input, FACTS[j].menu, FACTS[j].start, FACTS[j].as);
			home_key(p->id, &p->input, FACTS[j].home);
		}
		snprintf(m, sizeof m, "%s carries zyhome (src/device/%s_build.c) and has no row in tools/zyhome-check.c's "
		         "FACTS: give it its MENU, START and HOME codes", p->id, b->id);
		CHECK(found, m);
	}
	CHECK(carried > 0, "no handheld in config/handhelds carries zyhome: this check held no table");
	CHECK(zychord_btn_of(&device_profile_brick.input, EVC_BTN_THUMBL) == ZC_NONE &&
	      zychord_btn_of(&device_profile_brick.input, EVC_BTN_SELECT) == ZC_NONE,
	      "brick: F1 and SELECT are neither");
	CHECK(zychord_btn_of(&device_profile_pixel2.input, EVC_BTN_MODE) == ZC_NONE, "pixel2: BTN_MODE is not its MENU");
	/* The Brick's image carries the Brick Pro, so its Home reads the Brick
	 * Pro's HOME too, and every code of the Brick's own table is the same
	 * button there; every other image reads its own handheld's table */
	table("brick image", &brick_img, EVC_BTN_MODE, EVC_BTN_START, IN_NONE);
	home_key("brick image", &brick_img, EVC_KEY_HOMEPAGE);
	for (k = 0; k < brick_own.n_keys; k++) {
		bool same = false;

		for (l = 0; l < brick_img.n_keys; l++)
			same |= brick_img.keys[l].code == brick_own.keys[k].code && brick_img.keys[l].b == brick_own.keys[k].b;
		CHECK(same, "brick image: every code of the Brick's own table, the same button");
	}
	CHECK(px2_img.keys == px2_own.keys && r36s_img.keys == r36s_own.keys &&
	      g350_img.keys == g350_own.keys && sp_img.keys == sp_own.keys,
	      "the Pixel 2's, the R36S's, the G350's and the Smart Pro's images: their own table");

	/* HOME fires at its press, once, and again after it is let go */
	zychord_init(&c);
	zychord_home(&c, true);
	CHECK(zychord_wait(&c, 100) == 0, "HOME down: due at once");
	CHECK(zychord_due(&c, 100), "HOME down fires");
	CHECK(!zychord_due(&c, 5000), "HOME held: once");
	zychord_home(&c, true);
	CHECK(!zychord_due(&c, 5100), "HOME's repeat is no second press");
	zychord_home(&c, false);
	CHECK(!zychord_due(&c, 5200), "HOME let go: nothing");
	zychord_home(&c, true);
	CHECK(zychord_due(&c, 5300), "HOME pressed again fires again");
	zychord_home(&c, false);

	zychord_init(&c);
	CHECK(!zychord_due(&c, 0), "nothing held");
	CHECK(zychord_wait(&c, 0) == -1, "nothing held: no deadline");
	zychord_key(&c, true, true, 0);
	CHECK(!zychord_due(&c, 5000), "MENU alone never fires");
	CHECK(zychord_wait(&c, 5000) == -1, "MENU alone: no deadline");
	zychord_key(&c, false, true, 5000);
	CHECK(zychord_wait(&c, 5000) == HOME_HOLD_MS, "the deadline is a full hold away");
	CHECK(!zychord_due(&c, 5999), "not before a second");
	CHECK(zychord_due(&c, 6000), "fires at a second");
	CHECK(!zychord_due(&c, 9000), "once per hold");
	zychord_key(&c, false, false, 9100);
	zychord_key(&c, false, true, 9200);
	CHECK(!zychord_due(&c, 12000), "START let go and pressed again, MENU still held: no second fire");
	zychord_key(&c, false, false, 12100);
	zychord_key(&c, true, false, 12200);

	/* START first, then MENU */
	zychord_key(&c, false, true, 20000);
	zychord_key(&c, true, true, 20300);
	CHECK(!zychord_due(&c, 21200), "the hold counts from both down");
	CHECK(zychord_due(&c, 21300), "START then MENU fires");
	zychord_key(&c, true, false, 21400);
	zychord_key(&c, false, false, 21500);

	/* A quick press of both is a game's, not the way out */
	zychord_key(&c, true, true, 30000);
	zychord_key(&c, false, true, 30000);
	zychord_key(&c, false, false, 30400);
	CHECK(!zychord_due(&c, 32000), "a tap of both does nothing");
	zychord_key(&c, true, false, 30500);

	/* The MENU Button (src/menubutton.h): R3's press is MENU, START too;
	 * on the R36S's and the Pixel 2's input tables, from their profiles */
	const dev_input *r36s = &device_profile_r36s.input, *px2 = &device_profile_pixel2.input;

	CHECK(zychord_btn_of_as(r36s, EVC_BTN_THUMBR, IN_R3) == ZC_MENU, "r36s, MENU Button R3: R3 is MENU");
	CHECK(zychord_btn_of_as(r36s, EVC_BTN_THUMBL, IN_R3) == ZC_NONE, "r36s, MENU Button R3: L3 is not");
	CHECK(zychord_btn_of_as(r36s, EVC_BTN_MODE, IN_R3) == ZC_MENU, "r36s, MENU Button R3: FN still is");
	CHECK(zychord_btn_of_as(r36s, EVC_BTN_THUMBL, IN_L3) == ZC_MENU, "r36s, MENU Button L3: L3 is MENU");
	CHECK(zychord_btn_of_as(r36s, EVC_BTN_SELECT, IN_NONE) == ZC_NONE, "no MENU Button: SELECT is nothing here");
	CHECK(zychord_btn_of_as(px2, EVC_BTN_SELECT, IN_SELECT) == ZC_SELECT &&
	      zychord_btn_of_as(px2, EVC_BTN_SOUTH, IN_SELECT) == ZC_OTHER,
	      "pixel2, MENU Button SELECT held: SELECT is SELECT, a face button another's");
	zychord_init(&c);
	zychord_key(&c, true, true, 40000);   /* R3 down, as MENU */
	zychord_key(&c, false, true, 40100);
	CHECK(zychord_due(&c, 41100), "R3 as MENU, then START: Home");
	zychord_key(&c, true, false, 41200);
	zychord_key(&c, false, false, 41300);

	/* SELECT held a second, then START held a second: Home */
	zychord_init(&c);
	zychord_select(&c, true, 50000);
	CHECK(zychord_wait(&c, 50000) == ZYCHORD_HOLD_MS, "SELECT down: woken at the hold");
	CHECK(!zychord_due(&c, 50999), "SELECT held: not MENU before the second");
	CHECK(!zychord_due(&c, 51000) && c.menu, "SELECT held a second: MENU, held");
	zychord_key(&c, false, true, 51100);
	CHECK(!zychord_due(&c, 52099), "then START: not before START's second");
	CHECK(zychord_due(&c, 52100), "SELECT held, then START held a second: Home");
	zychord_key(&c, false, false, 52200);
	zychord_select(&c, false, 52300);
	CHECK(!c.menu, "SELECT let go: MENU let go");

	/* SELECT and START together: the lock's Hold to Unlock, never Home */
	zychord_init(&c);
	zychord_select(&c, true, 60000);
	zychord_key(&c, false, true, 60040);
	CHECK(!zychord_due(&c, 63000) && !c.menu, "SELECT+START together held: no MENU, no Home");
	zychord_key(&c, false, false, 63100);
	zychord_select(&c, false, 63100);

	/* START first, then SELECT: no hold */
	zychord_init(&c);
	zychord_key(&c, false, true, 70000);
	zychord_select(&c, true, 70100);
	CHECK(!zychord_due(&c, 72000), "START then SELECT: no MENU, no Home");
	zychord_key(&c, false, false, 72100);
	zychord_select(&c, false, 72100);

	/* A hotkey under SELECT (SELECT+R1) first: no MENU however long */
	zychord_init(&c);
	zychord_select(&c, true, 80000);
	zychord_other(&c);
	CHECK(!zychord_due(&c, 82000) && !c.menu, "SELECT+R1 first, held on: no MENU");
	zychord_select(&c, false, 82100);

	if (fails) return 1;
	printf("zyhome: chord ok, and MENU and START in the table of each of the %d handhelds that carry it\n", carried);
	return 0;
}
