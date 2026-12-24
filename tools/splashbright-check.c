/* SPDX-License-Identifier: GPL-3.0-only */
/* make check-splashbright: the word plastron's splash lights the panel at
 * (package/splash/src/bright.h, zybright on the kernel's line, from the
 * launcher's theme.txt, src/boottheme.h): a backlight value within the
 * backlight's maximum, and none for anything else, so the kernel's own
 * level stays. The same for splash-fb.c's display engine (the TrimUI
 * Brick's and Smart Pro's /dev/disp, splash_bright_disp): its ioctl's
 * arguments, within 255. And each splash sets it before its first light,
 * read from their sources as they ship: splash.c before its mode-set,
 * splash-fb.c before its first pan.
 *
 * A card that keeps no level yet ("-", its first start after it is written)
 * gets a new card's on splash-fb.c's handhelds (splash_bright_disp_first):
 * the level the launcher gives a new card, the rung the device database
 * seeds (src/brightseed.h, the one place it is written: src/db.c's seed
 * takes it from there) on ZyperOS's ladder for them
 * (src/device/brick_levels.h), both of which splash-fb.c reads from those
 * headers itself (splash.mk); brighter than the kernel's own, each device
 * tree's lcd_backlight. */
#include "../plastron/buildroot/package/splash/src/bright.h"
#include "../src/brightseed.h"
#include "../src/device/brick_levels.h"
#include "../src/device/rg35xxsp_levels.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;

#define CHECK(cond, what) do { \
	if (cond) printf("  ok   %s\n", what); \
	else { printf("  FAIL %s\n", what); fails++; } \
} while (0)

/* `word` gives the display engine's arguments {0, value, 0, 0} and value */
static int disp_is(const char *word, int value)
{
	unsigned long a[4] = { 9, 9, 9, 9 };

	return splash_bright_disp(word, a) == value && a[0] == 0 && a[1] == (unsigned long)value &&
	       a[2] == 0 && a[3] == 0;
}

/* `word` gives none, and leaves the arguments alone */
static int disp_none(const char *word)
{
	unsigned long a[4] = { 9, 9, 9, 9 };

	return splash_bright_disp(word, a) == -1 && a[0] == 9 && a[1] == 9 && a[2] == 9 && a[3] == 9;
}

/* The source at `path`, whole, or NULL */
static char *slurp(const char *path)
{
	FILE *f = fopen(path, "rb");
	char *text = NULL;
	long n;

	if (!f) return NULL;
	if (fseek(f, 0, SEEK_END) == 0 && (n = ftell(f)) > 0 && fseek(f, 0, SEEK_SET) == 0 &&
	    (text = malloc((size_t)n + 1))) {
		if (fread(text, 1, (size_t)n, f) != (size_t)n) { free(text); text = NULL; }
		else text[n] = 0;
	}
	fclose(f);
	return text;
}

/* In `path`'s main, the call `first` comes before the first `then` */
static int before_in_main(const char *path, const char *first, const char *then)
{
	char *text = slurp(path), *m, *a, *b;
	int ok;

	if (!text) { printf("  (cannot read %s)\n", path); return 0; }
	m = strstr(text, "\nint main(");
	a = m ? strstr(m, first) : NULL;
	b = m ? strstr(m, then) : NULL;
	ok = a && b && a < b;
	free(text);
	return ok;
}

/* `text`'s function that starts with `head`, to its closing brace at the
 * start of a line, as a string of its own (to free), or NULL */
static char *function(const char *text, const char *head)
{
	const char *a = text ? strstr(text, head) : NULL, *b = a ? strstr(a, "\n}\n") : NULL;
	char *f;

	if (!b || !(f = malloc((size_t)(b - a) + 3))) return NULL;
	memcpy(f, a, (size_t)(b - a) + 2);
	f[b - a + 2] = 0;
	return f;
}

/* The number in `path` after `key` (a device tree's `lcd_backlight = <0x04>`), or -1 */
static long number_after(const char *path, const char *key)
{
	char *text = slurp(path), *at = text ? strstr(text, key) : NULL;
	long v = -1;

	if (at) {
		at += strlen(key);
		while (*at == ' ' || *at == '=' || *at == '<') at++;
		v = strtol(at, NULL, 0);
	}
	free(text);
	return v;
}

#define SPLASH "plastron/buildroot/package/splash/src/"
/* The rest of the line after `#define NAME` and a space in `text`, as a
 * string of its own (to free), or NULL; NULL too when there are two */
static char *define_of(const char *text, const char *name)
{
	char key[96], *a, *b, *line;

	snprintf(key, sizeof key, "#define %s ", name);
	if (!text || !(a = strstr(text, key)) || strstr(a + 1, key)) return NULL;
	a += strlen(key);
	b = strchr(a, '\n');
	if (!b) b = a + strlen(a);
	if (!(line = malloc((size_t)(b - a) + 1))) return NULL;
	memcpy(line, a, (size_t)(b - a));
	line[b - a] = 0;
	return line;
}

/* `text` has exactly `n` of `what` */
static int count_is(const char *text, const char *what, int n)
{
	int c = 0;

	for (const char *p = text; p && (p = strstr(p, what)); p += strlen(what)) c++;
	return text && c == n;
}

#define FIRST_RUNG BRIGHT_SEED_RUNG
#define FIRST_LEVEL ((int)bright_ladder[FIRST_RUNG])

/* `word` and a new card's level give the display engine {0, value, 0, 0} */
static int first_is(const char *word, int first, int value)
{
	unsigned long a[4] = { 9, 9, 9, 9 };

	return splash_bright_disp_first(word, first, a) == value && a[0] == 0 &&
	       a[1] == (unsigned long)value && a[2] == 0 && a[3] == 0;
}

/* `word` and a new card's level give none, and leave the arguments alone */
static int first_none(const char *word, int first)
{
	unsigned long a[4] = { 9, 9, 9, 9 };

	return splash_bright_disp_first(word, first, a) == -1 && a[0] == 9 && a[1] == 9 &&
	       a[2] == 9 && a[3] == 9;
}

int main(void)
{
	printf("check-splashbright:\n");
	CHECK(splash_bright_value("74", 255) == 74, "a value within the maximum");
	CHECK(splash_bright_value("255", 255) == 255 && splash_bright_value("1", 255) == 1, "the maximum and the least light");
	CHECK(splash_bright_value("256", 255) == -1, "above the maximum: none");
	CHECK(splash_bright_value("99999999999999999999", 255) == -1, "a number too long to read: none");
	CHECK(splash_bright_value("-", 255) == -1 && splash_bright_value("", 255) == -1 &&
	      splash_bright_value(NULL, 255) == -1, "none kept, an older theme.txt, an older boot.scr: none");
	CHECK(splash_bright_value("0", 255) == -1, "0, no light at all: none");
	CHECK(splash_bright_value("017", 255) == -1 && splash_bright_value("7x", 255) == -1 &&
	      splash_bright_value(" 7", 255) == -1, "a leading zero, a word, a space: none");
	CHECK(splash_bright_value("74", 0) == -1, "a backlight with no maximum: none");

	printf("  splash-fb.c's display engine (/dev/disp, DISP_LCD_SET_BRIGHTNESS):\n");
	CHECK(SPLASH_DISP_LCD_SET_BRIGHTNESS == 0x102 && SPLASH_DISP_BRIGHT_MAX == 255,
	      "the ioctl ZyperOS's src/device/brick.c sets the backlight with, 0 to 255");
	CHECK(disp_is("72", 72), "a rung of the Brick's ladder: screen 0 and the value");
	CHECK(disp_is("2", 2) && disp_is("255", 255), "the ladder's floor and its top");
	CHECK(disp_none("256"), "above 255: none, the arguments untouched");
	CHECK(disp_none("-") && disp_none("") && disp_none(NULL), "none kept, an older boot.scr: none");
	CHECK(disp_none("0"), "0, no light at all: none");
	CHECK(disp_none("017") && disp_none("7x") && disp_none(" 7"), "a leading zero, a word, a space: none");

	printf("  a card that keeps no level yet (\"-\", its first start), on splash-fb.c's display engine:\n");
	char what[160];
	snprintf(what, sizeof what, "\"-\": a new card's level, the seed rung %d of the Brick's and Smart Pro's ladder, %d",
	         FIRST_RUNG, FIRST_LEVEL);
	CHECK(first_is("-", FIRST_LEVEL, FIRST_LEVEL), what);
	CHECK(first_is("72", FIRST_LEVEL, 72) && first_is("255", FIRST_LEVEL, 255),
	      "a level kept: the player's, never the new card's");
	CHECK(first_none(NULL, FIRST_LEVEL), "no zybright at all (a boot.scr from before it): none, the kernel's own");
	CHECK(first_none("0", FIRST_LEVEL) && first_none("", FIRST_LEVEL) && first_none("--", FIRST_LEVEL) &&
	      first_none("-1", FIRST_LEVEL) && first_none("256", FIRST_LEVEL),
	      "0, nothing, a word that is not \"-\", above 255: none");
	CHECK(first_none("-", 0) && first_none("-", 256) && first_none("-", -4),
	      "a new card's level outside 1 to 255: none");
	long brick_dt = number_after("plastron/buildroot/board/brick/dts/sun50iw10p1-trimui-brick.dts", "lcd_backlight");
	long sp_dt = number_after("plastron/buildroot/board/smartpro/dts/sun50iw10p1-trimui-smartpro.dts", "lcd_backlight");
	snprintf(what, sizeof what, "brighter than each kernel's own (lcd_backlight: the Brick's %ld, the Smart Pro's %ld)",
	         brick_dt, sp_dt);
	CHECK(brick_dt > 0 && sp_dt > 0 && FIRST_LEVEL > brick_dt && FIRST_LEVEL > sp_dt &&
	      FIRST_LEVEL <= SPLASH_DISP_BRIGHT_MAX, what);
	{
		char *fb = slurp(SPLASH "splash-fb.c"), *apply = function(fb, "static void bright_apply(void)");
		char *mk = slurp("plastron/buildroot/package/splash/splash.mk");
		char *seed = slurp("src/brightseed.h"), *db = slurp("src/db.c");
		char *first = define_of(fb, "FIRST_BRIGHT"), *rung = define_of(seed, "BRIGHT_SEED_RUNG");
		char *word = define_of(seed, "BRIGHT_SEED_WORD");
		char *end = NULL;
		long as_text = strtol(BRIGHT_SEED_WORD, &end, 10);

		/* The seed, written once: a number in brightseed.h, its word made
		 * from it, and db.c's row the word */
		CHECK(rung && strspn(rung, " \t0123456789") == strlen(rung) && as_text == BRIGHT_SEED_RUNG && !*end &&
		      word && strstr(word, "(BRIGHT_SEED_RUNG)") && !strchr(word, '"'),
		      "src/brightseed.h: the seed rung written once, the database's word made from it");
		CHECK(db && strstr(db, "#include \"brightseed.h\"") && count_is(db, "{ \"brightness\",", 1) &&
		      strstr(db, "{ \"brightness\", BRIGHT_SEED_WORD }"),
		      "src/db.c: a new card's \"brightness\" is brightseed.h's word, no copy");
		CHECK(fb && strstr(fb, "#include \"brightseed.h\"") && strstr(fb, "#include \"device/brick_levels.h\"") &&
		      first && !strcmp(first, "((int)bright_ladder[BRIGHT_SEED_RUNG])"),
		      "splash-fb.c: the level is the seed rung on ZyperOS's own ladder, from both headers, no copy");
		CHECK(apply && strstr(apply, "splash_bright_disp_first(w, FIRST_BRIGHT, a)") && !strstr(apply, "\"-\")) return"),
		      "splash-fb.c's bright_apply: \"-\" lights the panel at it, as it ships");
		CHECK(mk && strstr(mk, "SPLASH_CFLAGS = -iquote /zyperos/src\n") &&
		      strstr(mk, "SPLASH_PLASTRON_INPUTS = /zyperos/src/brightseed.h /zyperos/src/device/brick_levels.h\n") &&
		      strstr(mk, "-Wall -Wextra $(SPLASH_CFLAGS)"),
		      "splash.mk: builds splash-fb.c against both headers, and again when one changes");
		free(fb); free(apply); free(mk); free(seed); free(db); free(first); free(rung); free(word);
	}

	printf("  a new card on a backlight in /sys/class/backlight (splash.c):\n");
	CHECK(splash_bright_sysfs_first("-", 0, 755, 2499) == 755, "\"-\" and the backlight at 0: the new card's level");
	CHECK(splash_bright_sysfs_first("-", 300, 755, 2499) == -1, "\"-\" and a backlight the kernel lit: left alone");
	CHECK(splash_bright_sysfs_first("-", -1, 755, 2499) == -1, "\"-\" and a backlight that cannot be read: left alone");
	CHECK(splash_bright_sysfs_first("-", 0, 0, 2499) == -1, "\"-\" where the handheld names no level: none");
	CHECK(splash_bright_sysfs_first("-", 0, 3000, 2499) == -1, "a level above the backlight's maximum: none");
	CHECK(splash_bright_sysfs_first("559", 0, 755, 2499) == 559 && splash_bright_sysfs_first("559", 900, 755, 2499) == 559,
	      "a level kept: the player's, whatever the backlight is at");
	CHECK(splash_bright_sysfs_first(NULL, 0, 755, 2499) == -1 && splash_bright_sysfs_first("0", 0, 755, 2499) == -1,
	      "no zybright, or 0: none");
	{
		static const int ladder[] = RG35XXSP_BRIGHT_LADDER;
		char *src = slurp(SPLASH "splash.c"), *apply = function(src, "static void bright_apply(void)");
		char *mk = slurp("plastron/buildroot/package/splash/splash.mk");
		char *cfg = slurp("plastron/buildroot/board/rg35xxsp/rg35xxsp.config");
		char *at = cfg ? strstr(cfg, "\nBR2_PACKAGE_SPLASH_FIRST_BRIGHT=") : NULL;
		long level = at ? strtol(strchr(at, '=') + 1, NULL, 10) : -1;

		CHECK(level == ladder[BRIGHT_SEED_RUNG],
		      "rg35xxsp.config: the level is the seed rung on the RG35XX SP's ladder, as the launcher starts a new card");
		CHECK(apply && strstr(apply, "splash_bright_sysfs_first(w, now, SPLASH_FIRST_BRIGHT, max)"),
		      "splash.c's bright_apply: \"-\" reaches it, as it ships");
		CHECK(mk && strstr(mk, "-DSPLASH_FIRST_BRIGHT=$(or $(BR2_PACKAGE_SPLASH_FIRST_BRIGHT),0)"),
		      "splash.mk: splash.c is built with the config's level");
		free(src); free(apply); free(mk); free(cfg);
	}

	printf("  set before the first light, in the sources as they ship:\n");
	CHECK(before_in_main(SPLASH "splash-fb.c", "bright_apply();", "FBIOPAN_DISPLAY"),
	      "splash-fb.c: before its first frame's pan");
	CHECK(before_in_main(SPLASH "splash.c", "bright_apply();", "drmModeSetCrtc("),
	      "splash.c: before its mode-set");
	if (fails) { printf("check-splashbright: %d failed\n", fails); return 1; }
	printf("check-splashbright: all passed\n");
	return 0;
}
