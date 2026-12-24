/* SPDX-License-Identifier: GPL-3.0-only */
/* Where a PSP game on Frame Rate's Auto starts (src/gamerate.h): what Diatom
 * last said of it, else the handheld's own list, else up to 60.
 *
 *   make check-gamerate
 */
#include "../src/db.h"
#include "../src/gamerate.h"
#include "../src/device/profile.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int fails;

static void ck(int ok, const char *what)
{
	printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	fails += !ok;
}

int main(void)
{
	static const char gow[] = "God of War - Ghost of Sparta (USA) (EnFrEs).zip", *l = "patapon|god of war";
	char dir[] = "/tmp/zyperos-gamerate-XXXXXX", path[96], dev[96];

	if (!mkdtemp(dir)) return 1;
	snprintf(path, sizeof path, "%s/library.db", dir);
	snprintf(dev, sizeof dev, "%s/device.db", dir);
	ck(db_init(dev, path, NULL), "the databases open");
	ck(gamerate_start("PSP", gow, l) == 30, "a game of the handheld's list starts at 30");
	ck(gamerate_start("PSP", "PATAPON.iso", l) == 30, "in any case, the list's first too");
	ck(gamerate_start("PSP", gow, NULL) == 60, "and at up to 60 where the handheld has none");
	ck(gamerate_start("PSP", "Tekken 6.iso", l) == 60, "a game not in it starts at up to 60");
	ck(gamerate_start("PSP", "war", l) == 60, "a part of a word of the list is none");
	gamerate_note("PSP", gow, 60);
	ck(gamerate_start("PSP", gow, l) == 60, "what Diatom said last goes over the list");
	gamerate_note("PSP", "Tekken 6.iso", 30);
	ck(gamerate_start("PSP", "Tekken 6.iso", l) == 30, "and is kept for the game");
	ck(gamerate_start("PSP", "Tekken 5.iso", l) == 60 && gamerate_start("PS", "Tekken 6.iso", NULL) == 60,
	   "for that one alone");
	gamerate_note("PSP", "Tekken 6.iso", 45);
	ck(gamerate_start("PSP", "Tekken 6.iso", l) == 30, "a rate that is neither is not kept");
	gamerate_note("", "", 30);
	gamerate_note(NULL, NULL, 30);
	ck(gamerate_start(NULL, NULL, l) == 60, "no game: up to 60");
	ck(gamerate_start("PSP", gow, device_profile_pixel2.rate30) == 60 &&
	   gamerate_start("PSP", "GOD OF WAR.iso", device_profile_pixel2.rate30) == 30 &&
	   gamerate_start("PSP", "GOD OF WAR.iso", device_profile_r36s.rate30) == 30 &&
	   gamerate_start("PSP", "GOD OF WAR.iso", device_profile_brick.rate30) == 60,
	   "God of War starts at 30 on the RK3326");
	db_shutdown();
	{
		const char *suffix[] = { "", "-wal", "-shm" };

		for (int i = 0; i < 3; i++) {
			snprintf(path, sizeof path, "%s/library.db%s", dir, suffix[i]);
			unlink(path);
			snprintf(path, sizeof path, "%s/device.db%s", dir, suffix[i]);
			unlink(path);
		}
	}
	rmdir(dir);
	printf(fails ? "gamerate: %d failed\n" : "gamerate-check: ok\n", fails);
	return fails != 0;
}
