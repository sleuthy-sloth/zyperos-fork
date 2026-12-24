/* SPDX-License-Identifier: GPL-3.0-only */
/* The chip's temperature from its thermal zones. See src/thermal.h. */
#include "thermal.h"

#include "fileio.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The zones looked at, as the Pixel 2's own scan always did: its device tree
 * has two, the Brick's three. A number with no zone is passed over rather
 * than taken as the end, so a gap in the numbering hides nothing after it. */
#define THERMAL_ZONES_SEEN 8

static bool named(const char *const *types, const char *type)
{
	for (; *types; types++)
		if (!strcmp(*types, type)) return true;
	return false;
}

/* Whether zone `i` under `sysroot` is there with a type of `types`; -1 for a
 * path too long for the buffers */
static int zone_named(const char *sysroot, int i, const char *const *types)
{
	char path[256], type[32];

	if (snprintf(path, sizeof path, "%s/sys/class/thermal/thermal_zone%d/type", sysroot, i) >=
	    (int)sizeof path)
		return -1;
	if (file_head(path, type, sizeof type) <= 0) return 0;
	type[strcspn(type, "\n")] = '\0';
	return named(types, type);
}

/* A whole number from a sysfs file, true when it held one */
static bool read_long(const char *path, long *v)
{
	char buf[24], *end;

	if (file_head(path, buf, sizeof buf) <= 0) return false;
	*v = strtol(buf, &end, 10);
	return end != buf;
}

int thermal_max_c(const char *const *types, const char *sysroot)
{
	int best = -1, i, k;

	if (!types) return -1;
	if (!sysroot) sysroot = "";
	for (i = 0; i < THERMAL_ZONES_SEEN; i++) {
		char path[256], temp[16], *end;
		long mc;

		if ((k = zone_named(sysroot, i, types)) < 0) return -1;
		if (!k) continue;
		snprintf(path, sizeof path, "%s/sys/class/thermal/thermal_zone%d/temp", sysroot, i);
		if (file_head(path, temp, sizeof temp) <= 0) continue;
		mc = strtol(temp, &end, 10);
		/* A reading under 0 C is none, as the Pixel 2's scan had it */
		if (end == temp || mc < 0) continue;
		if (mc / 1000 > best) best = (int)(mc / 1000);
	}
	return best;
}

int thermal_trip_set(const char *const *types, int trip, int mc, const char *sysroot, int *written)
{
	int i, k, held = 0, wrote = 0;
	bool bad = false;

	if (written) *written = 0;
	if (!types || trip < 0) return -1;
	if (!sysroot) sysroot = "";
	for (i = 0; i < THERMAL_ZONES_SEEN; i++) {
		char path[256];
		long now;
		FILE *f;

		if ((k = zone_named(sysroot, i, types)) < 0) return -1;
		if (!k) continue;
		if (snprintf(path, sizeof path, "%s/sys/class/thermal/thermal_zone%d/trip_point_%d_temp", sysroot, i,
		             trip) >= (int)sizeof path)
			return -1;
		/* Not written when it holds it already: the kernel's own value,
		 * at a start with the tree's choice, stays as the boot left it */
		if (!read_long(path, &now)) { bad = true; continue; }
		if (now != mc) {
			if (!(f = fopen(path, "w"))) { bad = true; continue; }
			/* sysfs takes the write at the close: its error is the write's */
			if (fprintf(f, "%d\n", mc) < 0) bad = true;
			if (fclose(f) != 0) bad = true;
			else wrote++;
			if (!read_long(path, &now)) { bad = true; continue; }
		}
		if (now == mc) held++;
		else bad = true;
	}
	if (written) *written = wrote;
	return bad || !held ? -1 : held;
}

int thermal_trip_c(const char *const *types, int trip, const char *sysroot)
{
	int low = -1, i, k;

	if (!types || trip < 0) return -1;
	if (!sysroot) sysroot = "";
	for (i = 0; i < THERMAL_ZONES_SEEN; i++) {
		char path[256];
		long mc;

		if ((k = zone_named(sysroot, i, types)) < 0) return -1;
		if (!k) continue;
		if (snprintf(path, sizeof path, "%s/sys/class/thermal/thermal_zone%d/trip_point_%d_temp", sysroot, i,
		             trip) >= (int)sizeof path)
			return -1;
		if (!read_long(path, &mc) || mc <= 0) continue;
		if (low < 0 || mc / 1000 < low) low = (int)(mc / 1000);
	}
	return low;
}
