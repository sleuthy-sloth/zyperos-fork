/* SPDX-License-Identifier: GPL-3.0-only */
/* The folders Sync shares (src/syncfolders.h) */
#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "syncfolders.h"

const char *const SYNCFOLDERS_CORE_DIRS[] = { "fbneo", "mame2003-plus", "reicast", "openbor", NULL };

bool syncfolders_slug(const char *name, char *out, size_t n)
{
	size_t k = 0;
	bool dash = false;

	if (!name || !out || n < 2) return false;
	for (; *name && k + 2 < n; name++) {
		unsigned char c = (unsigned char)*name;

		if (isalnum(c) && c < 0x80) {
			if (dash && k) out[k++] = '-';
			out[k++] = (char)tolower(c);
			dash = false;
		} else dash = true;
	}
	out[k] = '\0';
	return k > 0;
}

static bool add(sync_folder *out, int *n, const char *id, const char *label, const char *path, sync_group g)
{
	int i;

	if (*n >= SYNCFOLDERS_MAX) return false;
	/* One folder a path: the PSP's system folder is the one PPSSPP keeps */
	for (i = 0; i < *n; i++)
		if (!strcmp(out[i].path, path) || !strcmp(out[i].id, id)) return false;
	if (snprintf(out[*n].id, SYNCFOLDERS_ID, "%s", id) >= SYNCFOLDERS_ID) return false;
	snprintf(out[*n].label, SYNCFOLDERS_ID, "%s", label);
	if (snprintf(out[*n].path, SYNCFOLDERS_PATH, "%s", path) >= SYNCFOLDERS_PATH) return false;
	out[*n].group = g;
	(*n)++;
	return true;
}

int syncfolders_plan(const syncfolders_card *c, unsigned mask, const char *const *systems, int nsys,
                     const char *const *cores, int ncores, sync_folder *out)
{
	char id[SYNCFOLDERS_ID], path[SYNCFOLDERS_PATH], slug[64];
	int n = 0, i;
	const unsigned settings = (1u << SG_LOOK) | (1u << SG_SOUND) | (1u << SG_LANG) | (1u << SG_GAMEOPTS);

	if (mask & (1u << SG_SAVES)) {
		for (i = 0; i < nsys; i++) {
			if (!syncfolders_slug(systems[i], slug, sizeof slug)) continue;
			snprintf(id, sizeof id, "zyperos-saves-%s", slug);
			if (snprintf(path, sizeof path, "%s/Saves/%s", c->card, systems[i]) >= (int)sizeof path) continue;
			add(out, &n, id, systems[i], path, SG_SAVES);
		}
		for (i = 0; i < ncores; i++) {
			if (!syncfolders_slug(cores[i], slug, sizeof slug)) continue;
			snprintf(id, sizeof id, "zyperos-saves-core-%s", slug);
			if (snprintf(path, sizeof path, "%s/Saves/%s", c->card, cores[i]) >= (int)sizeof path) continue;
			add(out, &n, id, cores[i], path, SG_SAVES);
		}
	}
	if (mask & (1u << SG_STATES)) {
		snprintf(path, sizeof path, "%s/.zyperos", c->shared);
		add(out, &n, "zyperos-states", "ZyperOS States", path, SG_STATES);
	}
	if (mask & (1u << SG_LISTS)) {
		snprintf(path, sizeof path, "%s/sync/lists", c->shared);
		add(out, &n, "zyperos-lists", "ZyperOS Lists", path, SG_LISTS);
	}
	if (mask & settings) {
		snprintf(path, sizeof path, "%s/sync/settings", c->shared);
		/* The group of the folder is the first of them on: any keeps it */
		for (i = SG_LOOK; i <= SG_GAMEOPTS; i++)
			if (mask & (1u << i)) break;
		add(out, &n, "zyperos-settings", "ZyperOS Settings", path, (sync_group)i);
	}
	if (mask & (1u << SG_GAMEOPTS)) {
		snprintf(path, sizeof path, "%s/Cheats", c->card);
		add(out, &n, "zyperos-cheats", "Cheats", path, SG_GAMEOPTS);
	}
	if (mask & (1u << SG_BIOS)) {
		snprintf(path, sizeof path, "%s/Bios", c->card);
		add(out, &n, "zyperos-bios", "Bios", path, SG_BIOS);
	}
	if (mask & (1u << SG_PRIVATE)) {
		snprintf(path, sizeof path, "%s/sync/private", c->shared);
		add(out, &n, "zyperos-private", "ZyperOS Wi-Fi and Accounts", path, SG_PRIVATE);
	}
	return n;
}

sync_group syncfolders_group_of(const char *id)
{
	if (!id) return SG_COUNT;
	if (!strncmp(id, "zyperos-saves-", 14) && id[14]) return SG_SAVES;
	if (!strcmp(id, "zyperos-states")) return SG_STATES;
	if (!strcmp(id, "zyperos-lists")) return SG_LISTS;
	if (!strcmp(id, "zyperos-settings")) return SG_LOOK;
	if (!strcmp(id, "zyperos-cheats")) return SG_GAMEOPTS;
	if (!strcmp(id, "zyperos-bios")) return SG_BIOS;
	if (!strcmp(id, "zyperos-private")) return SG_PRIVATE;
	return SG_COUNT;
}

bool syncfolders_json_str(const char *s, char *out, size_t n)
{
	size_t k = 0;

	for (; *s; s++) {
		unsigned char c = (unsigned char)*s;
		char e[8];
		size_t l;

		if (c == '"' || c == '\\') { e[0] = '\\'; e[1] = (char)c; l = 2; }
		else if (c < 0x20) l = (size_t)snprintf(e, sizeof e, "\\u%04x", c);
		else { e[0] = (char)c; l = 1; }
		if (k + l + 1 > n) return false;
		memcpy(out + k, e, l);
		k += l;
	}
	if (k >= n) return false;
	out[k] = '\0';
	return true;
}

bool syncfolders_json(const sync_folder *f, const char *self, const char *const *peers, int npeers,
                      char *out, size_t n)
{
	char id[SYNCFOLDERS_ID * 2], label[SYNCFOLDERS_ID * 2], path[SYNCFOLDERS_PATH * 2];
	size_t k;
	int i, w;

	if (!syncfolders_json_str(f->id, id, sizeof id) || !syncfolders_json_str(f->label, label, sizeof label) ||
	    !syncfolders_json_str(f->path, path, sizeof path))
		return false;
	w = snprintf(out, n, "{\"id\":\"%s\",\"label\":\"%s\",\"path\":\"%s\",\"type\":\"sendreceive\","
	             "\"devices\":[{\"deviceID\":\"%s\"}", id, label, path, self);
	if (w < 0 || (size_t)w >= n) return false;
	k = (size_t)w;
	for (i = 0; i < npeers; i++) {
		w = snprintf(out + k, n - k, ",{\"deviceID\":\"%s\"}", peers[i]);
		if (w < 0 || (size_t)w >= n - k) return false;
		k += (size_t)w;
	}
	/* The BIOS folder: a delete from another device not taken, and scanned
	 * only when Sync asks, its ignore lines right first (src/syncbios.h) */
	w = snprintf(out + k, n - k,
	             "],\"ignorePerms\":true,\"modTimeWindowS\":2,\"fsWatcherEnabled\":%s,"
	             "\"fsWatcherDelayS\":10,\"rescanIntervalS\":%d,\"maxConflicts\":10,\"paused\":false,"
	             "\"ignoreDelete\":%s,"
	             "\"minDiskFree\":{\"value\":%d,\"unit\":\"MB\"},"
	             "\"versioning\":{\"type\":\"staggered\",\"params\":{\"maxAge\":\"%ld\","
	             "\"cleanInterval\":\"3600\"},\"cleanupIntervalS\":3600,\"fsPath\":\"\",\"fsType\":\"basic\"}}",
	             f->group == SG_BIOS ? "false" : "true", f->group == SG_BIOS ? 0 : 3600,
	             f->group == SG_BIOS ? "true" : "false", SYNCFOLDERS_MIN_FREE_MB, SYNCFOLDERS_KEEP_S);
	return w >= 0 && (size_t)w < n - k;
}

/* The group's ignore lines, NULL after the last; NULL for the BIOS folder */
static const char *const *ignore_lines(sync_group group)
{
	/* The library is a live database of this card's (Favorites and
	 * Play Time go apart, src/synclists.h); the undo slot is the state
	 * before this handheld's last load, nobody else's */
	static const char *const STATES[] = { "/library.db", "/library.db-*", "*.undo.state", "*.undo.bmp",
	                                      SYNCFOLDERS_IGNORE_TMP, NULL };
	/* What Diatom kept of a save this card could not read whole
	 * (diatom/src/save.c, keep_unread) is this card's own */
	static const char *const SAVES[] = { SYNCFOLDERS_IGNORE_TMP, "*.srm.unread*", NULL };
	static const char *const REST[] = { SYNCFOLDERS_IGNORE_TMP, NULL };

	return group == SG_BIOS ? NULL : group == SG_STATES ? STATES : group == SG_SAVES ? SAVES : REST;
}

bool syncfolders_ignores_json(const sync_folder *f, char *out, size_t n)
{
	const char *const *l = ignore_lines(f->group);
	size_t k = 0;
	int w = 0;

	if (!l) return false;
	for (; *l && w >= 0 && k < n; l++, k += (size_t)w)
		w = snprintf(out + k, n - k, "%s\"%s\"", k ? "," : "{\"ignore\":[", *l);
	if (w < 0 || k >= n) return false;
	w = snprintf(out + k, n - k, "]}");
	return w >= 0 && (size_t)w < n - k;
}

bool syncfolders_ignored(sync_group group, const char *text)
{
	const char *const *l = ignore_lines(group);

	for (; l && *l; l++) {
		const char *p = text;
		size_t len = strlen(*l);

		while (p && !(strcspn(p, "\r\n") == len && !strncmp(p, *l, len)))
			if ((p = strchr(p, '\n'))) p++;
		if (!p) return false;
	}
	return true;
}
