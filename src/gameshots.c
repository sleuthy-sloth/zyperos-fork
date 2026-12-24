/* SPDX-License-Identifier: GPL-3.0-only */
/* One game's own screenshots. See src/gameshots.h. */
#include "gameshots.h"

#include "shotname.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static int newest_first(const void *a, const void *b)
{
	const long x = ((const gameshot *)a)->when, y = ((const gameshot *)b)->when;

	return x < y ? 1 : x > y ? -1 : 0;
}

int gameshots(const char *card, const char *folder, const char *name, gameshot **out)
{
	char dir[1024], part[256], game[256];
	gameshot *g = NULL;
	struct dirent *e;
	int n = 0, room = 0;
	size_t plen;
	DIR *d;

	if (out) *out = NULL;
	if (!folder || !folder[0]) return 0;
	shot_game_part(name, part, sizeof part);
	plen = strlen(part);
	if (!plen || snprintf(dir, sizeof dir, "%s/%s/%s", card, SHOT_DIR, folder) >= (int)sizeof dir) return 0;
	if (!(d = opendir(dir))) return 0;
	while ((e = readdir(d))) {
		const size_t l = strlen(e->d_name);
		long when;

		/* The name's length and start first: a folder can hold thousands */
		if (l != plen + SHOT_TAIL_LEN || strncmp(e->d_name, part, plen) || strcasecmp(e->d_name + l - 4, ".png") ||
		    !shot_parse(e->d_name, game, sizeof game, &when) || strcmp(game, part))
			continue;
		if (out) {
			if (n == room) {
				gameshot *more = realloc(g, (size_t)(room = room ? room * 2 : 32) * sizeof *g);

				if (!more) break;
				g = more;
			}
			g[n].when = when;
			memcpy(g[n].ext, e->d_name + l - 4, 5);
		}
		n++;
	}
	closedir(d);
	if (g) qsort(g, (size_t)n, sizeof *g, newest_first);
	if (out) *out = g;
	return n;
}

bool gameshot_path(const char *card, const char *folder, const char *name, const gameshot *s, char *out, size_t n)
{
	char part[256], file[512];
	int k;

	shot_game_part(name, part, sizeof part);
	if (!shot_file_name(part, s->when, file, sizeof file)) return false;
	k = snprintf(out, n, "%s/%s/%s/%.*s%s", card, SHOT_DIR, folder, (int)strlen(file) - 4, file, s->ext);
	return k > 0 && k < (int)n;
}
