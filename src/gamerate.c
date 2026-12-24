/* SPDX-License-Identifier: GPL-3.0-only */
/* Where a PSP game's Frame Rate starts. See gamerate.h. */
#include "gamerate.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "db.h"

/* `word`, `len` long, anywhere in `s`, in any case */
static int in_name(const char *s, const char *word, size_t len)
{
	for (; *s; s++) if (!strncasecmp(s, word, len)) return 1;
	return 0;
}

int gamerate_start(const char *tag, const char *file, const char *rate30)
{
	char key[600];
	int was;

	if (!tag || !tag[0] || !file || !file[0]) return 60;
	if (snprintf(key, sizeof key, "rate.%s.%s", tag, file) < (int)sizeof key) {
		was = db_get_int(db_lib(), key, 0);
		if (was == 30 || was == 60) return was;
	}
	while (rate30 && *rate30) {
		const size_t len = strcspn(rate30, "|");

		if (len && in_name(file, rate30, len)) return 30;
		rate30 += len + (rate30[len] == '|');
	}
	return 60;
}

void gamerate_note(const char *tag, const char *file, int fps)
{
	char key[600];

	if (!tag || !tag[0] || !file || !file[0] || (fps != 30 && fps != 60)) return;
	if (snprintf(key, sizeof key, "rate.%s.%s", tag, file) >= (int)sizeof key) return;
	db_set_str(db_lib(), key, fps == 30 ? "30" : "60");
}
