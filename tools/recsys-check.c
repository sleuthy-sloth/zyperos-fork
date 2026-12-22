/* SPDX-License-Identifier: GPL-3.0-only */
/* Which systems a handheld records (src/recsys.h): the list is the
 * handheld's own, every tag on one is a system there is, a handheld with none
 * has no recording at all, and the measuring flag turns every one on without
 * making it a handheld that records.
 *
 *     recsys-check config/systems.cfg */
#include "../src/device/profile.h"
#include "../src/recsys.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int fails;
static char g_flag[256];

/* The platform's word for where a flag is, here the check's own folder */
const char *plat_flag(const char *path) { (void)path; return g_flag; }

static void ck(bool ok, const char *name, const char *who)
{
	if (ok) return;
	printf("FAIL %s: %s\n", who, name);
	fails++;
}

static bool system_there(const char *cfg, const char *tag)
{
	char line[512];
	FILE *f = fopen(cfg, "r");
	bool there = false;

	/* sys|name|folder|cores|TAG|... */
	while (f && !there && fgets(line, sizeof line, f)) {
		char *p = line;

		if (strncmp(line, "sys|", 4)) continue;
		for (int k = 0; k < 4 && p; k++) p = strchr(p, '|') ? strchr(p, '|') + 1 : NULL;
		there = p && strcspn(p, "|\n") == strlen(tag) && !strncmp(p, tag, strlen(tag));
	}
	if (f) fclose(f);
	return there;
}

int main(int argc, char **argv)
{
	const char *cfg = argc > 1 ? argv[1] : "config/systems.cfg";
	int with = 0, without = 0, fd;

	snprintf(g_flag, sizeof g_flag, "%s/recsys-check-%d", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp", (int)getpid());
	unlink(g_flag);
	for (int i = 0; plat_profile_at(i); i++) {
		const device_profile *p = plat_profile_at(i);

		plat_profile_select(p->id);
		if (!p->rec_systems) {
			without++;
			ck(!recsys_any(), "no list, no recording", p->id);
			ck(recsys_of("NES") == RECSYS_NONE, "no list: none of a system either", p->id);
			continue;
		}
		with++;
		ck(p->rec_systems[0] && recsys_any(), "a list has a system in it, and the handheld records", p->id);
		for (const char *const *s = p->rec_systems; *s; s++) {
			ck(system_there(cfg, *s), "a tag that is no system", *s);
			ck(recsys_of(*s) == RECSYS_ON, "on the list, on", *s);
		}
		ck(recsys_of("N64") == RECSYS_OFF && recsys_of("PSP") == RECSYS_OFF && recsys_of("") == RECSYS_OFF,
		   "not on it, off", p->id);
	}
	ck(with > 0 && without > 0, "a handheld with a list and one without", "the profiles");
	ck(plat_profile_select("pixel2") && recsys_any(), "it records", "pixel2");
	ck(plat_profile_select("brick") && !recsys_any(), "it does not", "brick");

	if ((fd = open(g_flag, O_CREAT | O_WRONLY, 0600)) >= 0) close(fd);
	ck(recsys_of("N64") == RECSYS_ALL && recsys_of("NES") == RECSYS_ALL, "the flag: every system", "brick");
	ck(!recsys_any(), "the flag makes it no handheld that records", "brick");
	unlink(g_flag);
	if (!fails) printf("recsys: ok (%d handheld(s) with a list, %d without)\n", with, without);
	return fails != 0;
}
