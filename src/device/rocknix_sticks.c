/* SPDX-License-Identifier: GPL-3.0-only */
/* The R36S's and the Brick Pro's sticks for the stick calibration
 * (src/stickcal.h): the R36S's joypad driver, rocknix-singleadc-joypad,
 * scales each direction by a gain of its own (plastron's kernel patch
 * 8-px2-joypad-stick-tuning, the files abs_{x,y,rx,ry}_{neg,pos}_tuning,
 * percent, 1 to 1000), before its clamp at full scale and its invert, so
 * every program reading the pad gets what the driver gives. It reads the
 * sticks in millivolts (plastron's kernel patch
 * 9-px2-joypad-stick-millivolts), where it read the ADC's count before, so
 * a reach kept from then is in other units and converted once, where the
 * driver says that it reads millivolts (unit and mv_of_count, below); the Brick Pro's
 * brick-pad (plastron's Brick kernel patch 0057) has the same files, the
 * same device tree properties and the same rule. A device with this file in
 * its build (src/device/build.h, `sticks`) has these sticks; the folder is
 * found as the driver makes it, whichever driver it is, so a handheld on the
 * same kernel without sticks (the Pixel 2, the Brick) has none. The
 * declarations: src/device/rocknix_sticks.h. */
#include "rocknix_sticks.h"

#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const char *given;   /* rocknix_sticks_at's folder, NULL for the driver's */

static const char *found(void)
{
	static char dir[256];
	static bool looked;
	glob_t g;

	if (looked) return dir;
	looked = true;
	if (glob("/sys/bus/platform/drivers/*/*/abs_x_neg_tuning", 0, NULL, &g) == 0) {
		char *slash;

		snprintf(dir, sizeof dir, "%s", g.gl_pathv[0]);
		if ((slash = strrchr(dir, '/'))) *slash = '\0';
		globfree(&g);
	}
	return dir;
}

const char *rocknix_sticks_dir(void)
{
	return given ? given : found();
}

void rocknix_sticks_at(const char *dir)
{
	given = dir;
}

/* One direction's file: true when the driver took it */
static bool put(const char *dir, int i, int gain)
{
	char path[320], text[16];
	int fd, n;
	bool ok;

	snprintf(path, sizeof path, "%s/%s_tuning", dir, stickcal_name(i));
	n = snprintf(text, sizeof text, "%d\n", gain);
	if ((fd = open(path, O_WRONLY | O_CLOEXEC)) < 0) {
		fprintf(stderr, "stickcal: %s: %s\n", path, strerror(errno));
		return false;
	}
	ok = write(fd, text, (size_t)n) == n;
	if (!ok) fprintf(stderr, "stickcal: %s %d: %s\n", path, gain, strerror(errno));
	close(fd);
	return ok;
}

int rocknix_sticks_measure(const char *dir)
{
	int i, n = 0;

	if (!*dir) return 0;
	for (i = 0; i < STICKCAL_DIRS; i++) n += put(dir, i, 100);
	return n;
}

bool rocknix_sticks_read(const char *dir, int g[STICKCAL_DIRS])
{
	int i, n = 0;

	for (i = 0; i < STICKCAL_DIRS; i++) {
		char path[320], text[16];
		int fd;
		ssize_t k;

		g[i] = 0;
		if (!*dir) continue;
		snprintf(path, sizeof path, "%s/%s_tuning", dir, stickcal_name(i));
		if ((fd = open(path, O_RDONLY | O_CLOEXEC)) < 0) continue;
		k = read(fd, text, sizeof text - 1);
		close(fd);
		if (k <= 0) continue;
		text[k] = '\0';
		g[i] = atoi(text);
		if (g[i] > 0) n++;
	}
	return n == STICKCAL_DIRS;
}

int rocknix_sticks_write(const char *dir, const int g[STICKCAL_DIRS])
{
	int i, n = 0;

	if (!*dir) return 0;
	for (i = 0; i < STICKCAL_DIRS; i++)
		if (g[i] >= 1 && g[i] <= STICKCAL_GAIN_MAX) n += put(dir, i, g[i]);
	return n;
}

/* A device tree property of one big-endian u32, or `fallback` where the
 * node has none */
static int tree_u32(const char *node, const char *prop, int fallback)
{
	char path[384];
	unsigned char b[4];
	int fd;
	ssize_t k;

	snprintf(path, sizeof path, "%s/%s", node, prop);
	if ((fd = open(path, O_RDONLY | O_CLOEXEC)) < 0) return fallback;
	k = read(fd, b, sizeof b);
	close(fd);
	if (k != (ssize_t)sizeof b) return fallback;
	return (int)((unsigned)b[0] << 24 | (unsigned)b[1] << 16 | (unsigned)b[2] << 8 | b[3]);
}

bool rocknix_sticks_tree(const char *dir, int g[STICKCAL_DIRS])
{
	/* The driver's names: abs_x-p-tuning, invert-absx (probe and
	 * joypad_dt_parse in 5-rocknix-joypad.patch) */
	static const char *const axis[4] = { "x", "y", "rx", "ry" };
	char node[320];
	int a;

	snprintf(node, sizeof node, "%s/of_node", dir);
	if (!*dir || access(node, R_OK) != 0) return false;
	for (a = 0; a < 4; a++) {
		char prop[32], path[384];
		int p, n;
		bool inv;

		snprintf(prop, sizeof prop, "abs_%s-p-tuning", axis[a]);
		p = tree_u32(node, prop, ROCKNIX_TREE_DEFAULT);
		snprintf(prop, sizeof prop, "abs_%s-n-tuning", axis[a]);
		n = tree_u32(node, prop, ROCKNIX_TREE_DEFAULT);
		/* A flag with no value: there or not */
		snprintf(path, sizeof path, "%s/invert-abs%s", node, axis[a]);
		inv = access(path, F_OK) == 0;
		/* The invert comes after the gain: an inverted axis reports its
		 * ADC's positive side as negative */
		g[a * 2]     = inv ? p : n;
		g[a * 2 + 1] = inv ? n : p;
	}
	return true;
}

int rocknix_sticks_own(const char *dir)
{
	int g[STICKCAL_DIRS];

	if (!*dir) return 0;
	if (!rocknix_sticks_tree(dir, g)) {
		fprintf(stderr, "stickcal: %s has no of_node, so the device tree's gains are not known; left as they are\n",
		        dir);
		return 0;
	}
	fprintf(stderr, "stickcal: reset, the device tree's gains %d %d %d %d %d %d %d %d\n",
	        g[0], g[1], g[2], g[3], g[4], g[5], g[6], g[7]);
	return rocknix_sticks_write(dir, g);
}

/* What a read at the measure counts in, as the driver says it (abs_unit,
 * plastron's 9-px2-joypad-stick-millivolts): "mv" for one that reads its
 * sticks in millivolts. NULL, the first unit, for one with no such file:
 * rocknix-singleadc-joypad on an older system, which reads the ADC's count,
 * 1024/1800 of the millivolts, and brick-pad, whose converters on I2C count
 * as they always did. Never from the device tree, which is the same on the
 * older system: this launcher runs on it too, a card's folder being newer
 * than its image. */
static const char *unit_of_dir(const char *dir)
{
	char path[320], text[8];
	int fd;
	ssize_t k;

	if (!*dir) return NULL;
	snprintf(path, sizeof path, "%s/abs_unit", dir);
	if ((fd = open(path, O_RDONLY | O_CLOEXEC)) < 0) return NULL;
	k = read(fd, text, sizeof text - 1);
	close(fd);
	if (k <= 0) return NULL;
	text[k] = '\0';
	return !strcmp(text, "mv\n") ? "mv" : NULL;
}

/* A reach measured at gain 100 when the joypad read the ADC's count, as the
 * same push reads in millivolts. The driver takes its dead zone off before
 * the gain and stretches the rest to full scale: a push of p reads
 * FULL * (p - dead) / (FULL - dead). So the push is worked back from the
 * reach, made millivolts (1800 to the count's 1024), and read again; no
 * reach passes full scale. */
static int mv_of_count(const char *dir, int reach)
{
	const double full = STICKCAL_FULL;
	char node[320];
	double dead, push, mv;

	if (!*dir || reach <= 0) return 0;
	snprintf(node, sizeof node, "%s/of_node", dir);
	dead = tree_u32(node, "button-adc-deadzone", 0);
	if (dead < 0 || dead >= full) return 0;
	push = reach * (full - dead) / full + dead;
	mv = full * (push * 1800 / 1024 - dead) / (full - dead);
	return mv < full ? (int)(mv + 0.5) : STICKCAL_FULL;
}

/* ---- the reader -------------------------------------------------------- */

static bool here(void)                            { return *rocknix_sticks_dir() != '\0'; }
static int  measure(void)                         { return rocknix_sticks_measure(rocknix_sticks_dir()); }
static bool read_gains(int g[STICKCAL_DIRS])      { return rocknix_sticks_read(rocknix_sticks_dir(), g); }
static int  write_gains(const int g[STICKCAL_DIRS]) { return rocknix_sticks_write(rocknix_sticks_dir(), g); }
static int  own(void)                             { return rocknix_sticks_own(rocknix_sticks_dir()); }
static const char *unit(void)                     { return unit_of_dir(rocknix_sticks_dir()); }
static int  from_first(int reach)                 { return mv_of_count(rocknix_sticks_dir(), reach); }

static const stickcal_gains reader = {
	.here = here, .measure = measure, .read = read_gains, .write = write_gains, .own = own, .unit = unit,
	.from_first = from_first,
};

const stickcal_gains *plat_stick_gains(void)
{
	return &reader;
}
