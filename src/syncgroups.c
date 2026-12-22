/* SPDX-License-Identifier: GPL-3.0-only */
/* What Syncs, and the settings' files (src/syncgroups.h) */
#include <dirent.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "syncfile.h"
#include "syncgroups.h"

static const struct { const char *word; bool on; } GROUPS[SG_COUNT] = {
	[SG_SAVES]    = { "saves",    true },
	[SG_STATES]   = { "states",   true },
	[SG_LISTS]    = { "lists",    true },
	[SG_LOOK]     = { "look",     true },
	[SG_SOUND]    = { "sounds",   true },
	[SG_LANG]     = { "language", true },
	[SG_GAMEOPTS] = { "gameopts", true },
	[SG_BIOS]     = { "bios",     true },
	[SG_PRIVATE]  = { "private",  false },
};

const char *syncgroups_word(sync_group g)
{
	return g < SG_COUNT ? GROUPS[g].word : "";
}

bool syncgroups_default(sync_group g)
{
	return g < SG_COUNT && GROUPS[g].on;
}

unsigned syncgroups_mask(db *dev)
{
	unsigned m = 0;
	char key[32];
	int g;

	for (g = 0; g < SG_COUNT; g++) {
		snprintf(key, sizeof key, "sync.%s", GROUPS[g].word);
		if (db_get_int(dev, key, GROUPS[g].on ? 1 : 0)) m |= 1u << g;
	}
	return m;
}

void syncgroups_set(db *dev, sync_group g, bool on)
{
	char key[32];

	if (g >= SG_COUNT) return;
	snprintf(key, sizeof key, "sync.%s", GROUPS[g].word);
	db_set_int(dev, key, on ? 1 : 0);
}

/* Each setting a group names: the database (L the card's library, D the
 * handheld's), and the key whole, or its start ending in '.' for every key
 * under it */
static const struct { sync_group g; bool lib; const char *key; } SETTINGS[] = {
	/* Theme and Look: Display's rows that are the player's taste, not the
	 * panel's (Screen Colors, Night Mode, the shaders stay) */
	{ SG_LOOK, false, "appearance" },
	{ SG_LOOK, false, "look." },
	{ SG_LOOK, false, "home" },
	{ SG_LOOK, false, "home.hidden" },
	{ SG_LOOK, false, "systems.order" },
	{ SG_LOOK, false, "names" },
	{ SG_LOOK, false, "battery_icon" },
	{ SG_LOOK, false, "saver" },
	{ SG_LOOK, false, "saver.shows" },
	{ SG_LOOK, false, "recents.picture" },
	{ SG_LOOK, false, "sort." },
	{ SG_LOOK, false, "view." },
	{ SG_LOOK, false, "favfirst." },
	/* Sounds and Music: the launcher's voice and its music, not where the
	 * sound goes (Audio Output, Channels, the equalizer) or the motor */
	{ SG_SOUND, false, "uisounds" },
	{ SG_SOUND, false, "bgm" },
	{ SG_SOUND, false, "bgm." },
	/* Language and Clock */
	{ SG_LANG, false, "language" },
	{ SG_LANG, false, "ds_language" },
	{ SG_LANG, false, "clock" },
	{ SG_LANG, true,  "timezone" },
	{ SG_LANG, true,  "timezone." },
	/* Game Options and Cheats: the cores' options and the core each system
	 * or game plays on, the Super Game Boy's, and the cheats that are on
	 * (the cheat files are a folder of their own, src/syncfolders.h) */
	{ SG_GAMEOPTS, true,  "coreopt." },
	{ SG_GAMEOPTS, true,  "cheats." },
	{ SG_GAMEOPTS, false, "core." },
	{ SG_GAMEOPTS, false, "sgb." },
	/* Accounts (the networks are wpa_supplicant's file, apart) */
	{ SG_PRIVATE, false, "ra.user" },
	{ SG_PRIVATE, false, "ra.token" },
	{ SG_PRIVATE, false, "ss.user" },
	{ SG_PRIVATE, false, "ss.password" },
};
#define NSETTINGS (sizeof SETTINGS / sizeof SETTINGS[0])

static bool names(const char *pat, const char *key)
{
	size_t l = strlen(pat);

	if (l && pat[l - 1] == '.') return !strncmp(key, pat, l) && key[l];
	return !strcmp(key, pat);
}

sync_group syncgroups_of(bool library, const char *key)
{
	size_t i;

	if (!key) return SG_COUNT;
	for (i = 0; i < NSETTINGS; i++)
		if (SETTINGS[i].lib == library && names(SETTINGS[i].key, key)) return SETTINGS[i].g;
	return SG_COUNT;
}

/* ---- the networks ------------------------------------------------------- */

/* A value of wpa_supplicant.conf: a quoted string as its text, else as it is */
static void conf_value(const char *v, char *out, size_t n, bool keep_quotes)
{
	size_t l;

	while (*v == ' ' || *v == '\t') v++;
	l = strcspn(v, "\r\n");
	while (l && (v[l - 1] == ' ' || v[l - 1] == '\t')) l--;
	if (!keep_quotes && l >= 2 && v[0] == '"' && v[l - 1] == '"') { v++; l -= 2; }
	snprintf(out, n, "%.*s", (int)l, v);
}

int syncgroups_wpa_parse(const char *text, sync_net *out, int max)
{
	const char *p = text;
	int n = 0;
	bool in = false;
	sync_net cur;

	if (!text) return 0;
	memset(&cur, 0, sizeof cur);
	while (*p) {
		const char *e = strchr(p, '\n');
		char line[256];
		const char *s;

		snprintf(line, sizeof line, "%.*s", (int)(e ? e - p : (long)strlen(p)), p);
		p = e ? e + 1 : p + strlen(p);
		for (s = line; *s == ' ' || *s == '\t'; s++) { }
		if (!in) {
			if (!strncmp(s, "network={", 9)) { in = true; memset(&cur, 0, sizeof cur); }
			continue;
		}
		if (s[0] == '}') {
			in = false;
			/* A network with a name it can be found by; hidden ones and
			 * hex-named ones stay where they were made */
			if (cur.ssid[0] && n < max) out[n++] = cur;
			continue;
		}
		if (!strncmp(s, "ssid=\"", 6)) conf_value(s + 5, cur.ssid, sizeof cur.ssid, false);
		else if (!strncmp(s, "psk=", 4)) conf_value(s + 4, cur.psk, sizeof cur.psk, true);
		else if (!strncmp(s, "key_mgmt=", 9)) conf_value(s + 9, cur.key_mgmt, sizeof cur.key_mgmt, false);
	}
	return n;
}

/* ---- the files ---------------------------------------------------------- */

typedef struct {
	sync_group g;
	bool lib;
	char *key, *value;
	bool present;
	long long at;
	bool local;
} rec;

typedef struct {
	rec *v;
	int n, cap;
} rec_list;

static int rec_find(const rec_list *l, bool lib, const char *key)
{
	int i;

	for (i = 0; i < l->n; i++)
		if (l->v[i].lib == lib && !strcmp(l->v[i].key, key)) return i;
	return -1;
}

static rec *rec_put(rec_list *l, bool lib, const char *key)
{
	int i = rec_find(l, lib, key);

	if (i >= 0) return &l->v[i];
	if (l->n == l->cap) {
		int cap = l->cap ? l->cap * 2 : 64;
		rec *v = realloc(l->v, (size_t)cap * sizeof *v);

		if (!v) return NULL;
		l->v = v;
		l->cap = cap;
	}
	memset(&l->v[l->n], 0, sizeof l->v[0]);
	l->v[l->n].lib = lib;
	if (!(l->v[l->n].key = strdup(key))) return NULL;
	return &l->v[l->n++];
}

static void rec_value(rec *r, const char *value)
{
	free(r->value);
	r->value = strdup(value ? value : "");
}

static void rec_free(rec_list *l)
{
	int i;

	for (i = 0; i < l->n; i++) { free(l->v[i].key); free(l->v[i].value); }
	free(l->v);
	memset(l, 0, sizeof *l);
}

/* "\t", "\n" and "\\" in a value, both ways */
static void esc(const char *in, char *out, size_t n)
{
	size_t k = 0;

	for (; *in && k + 3 < n; in++) {
		if (*in == '\t')      { out[k++] = '\\'; out[k++] = 't'; }
		else if (*in == '\n') { out[k++] = '\\'; out[k++] = 'n'; }
		else if (*in == '\\') { out[k++] = '\\'; out[k++] = '\\'; }
		else out[k++] = *in;
	}
	out[k] = '\0';
}

static void unesc(char *s)
{
	char *w = s;

	for (; *s; s++) {
		if (*s == '\\' && (s[1] == 't' || s[1] == 'n' || s[1] == '\\')) {
			s++;
			*w++ = *s == 't' ? '\t' : *s == 'n' ? '\n' : '\\';
		} else *w++ = *s;
	}
	*w = '\0';
}

static sync_group group_named(const char *w)
{
	int g;

	for (g = 0; g < SG_COUNT; g++)
		if (!strcmp(GROUPS[g].word, w)) return (sync_group)g;
	return SG_COUNT;
}

typedef struct {
	rec_list *recs;
	unsigned mask;
	bool own;
	sync_net *nets;            /* the networks the others have */
	int nnets;
	const char *model;         /* this handheld's model */
} read_ctx;

bool syncgroups_model_bound(const char *key)
{
	return names("coreopt.", key) || names("core.", key);
}

static void read_file(const char *path, read_ctx *c)
{
	size_t n;
	char *b = syncfile_read(path, 16u << 20, &n), *p, *e;
	bool ours = false, same_model = false;

	if (!b) return;
	for (p = b; *p; p = e) {
		char *f[8];
		int k = 0;

		e = strchr(p, '\n');
		if (e) *e++ = '\0'; else e = p + strlen(p);
		while (k < 8) {
			char *t = strchr(p, '\t');

			f[k++] = p;
			if (!t) break;
			*t = '\0';
			p = t + 1;
		}
		if (!ours) {
			if (k < 2 || strcmp(f[0], "zyperos-settings") || strcmp(f[1], "1")) break;
			ours = true;
			continue;
		}
		if (k == 2 && !strcmp(f[0], "model")) {
			same_model = c->model && c->model[0] && !strcmp(f[1], c->model);
			continue;
		}
		if (k == 7 && !strcmp(f[0], "set")) {
			sync_group g = group_named(f[1]);
			bool lib = !strcmp(f[2], "L");
			long long at = strtoll(f[4], NULL, 10);
			int i;
			rec *r;

			unesc(f[3]);
			unesc(f[6]);
			/* Only what a group on here names, and only as that group:
			 * a file that names another key there says nothing of it */
			if (g >= SG_COUNT || !(c->mask & (1u << g)) || syncgroups_of(lib, f[3]) != g) continue;
			/* A core's options and a core picked, only from the same
			 * model (its own file is this model's) */
			if (!c->own && !same_model && syncgroups_model_bound(f[3])) continue;
			i = rec_find(c->recs, lib, f[3]);
			if (i >= 0 && c->recs->v[i].at >= at) continue;
			if (!(r = rec_put(c->recs, lib, f[3]))) continue;
			r->g = g;
			r->at = at;
			r->present = !strcmp(f[5], "1");
			rec_value(r, f[6]);
			r->local = c->own;
		} else if (k == 4 && !strcmp(f[0], "wifi") && !c->own && c->nets && (c->mask & (1u << SG_PRIVATE)) &&
		           f[1][0] && c->nnets < SYNCGROUPS_NETS) {
			sync_net *w = &c->nets[c->nnets++];

			unesc(f[1]);
			unesc(f[3]);
			snprintf(w->ssid, sizeof w->ssid, "%s", f[1]);
			snprintf(w->key_mgmt, sizeof w->key_mgmt, "%s", f[2]);
			snprintf(w->psk, sizeof w->psk, "%s", f[3]);
		}
	}
	free(b);
}

typedef struct {
	rec_list *now;
	bool lib;
} now_ctx;

static bool db_row(const char *key, const char *value, void *ctx)
{
	now_ctx *c = ctx;
	sync_group g = syncgroups_of(c->lib, key);
	rec *r;

	if (g >= SG_COUNT) return true;
	if (!(r = rec_put(c->now, c->lib, key))) return false;
	r->g = g;
	r->present = true;
	rec_value(r, value);
	return true;
}

typedef struct {
	char *buf;
	size_t n, cap;
} text;

static void put(text *t, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void put(text *t, const char *fmt, ...)
{
	va_list ap;
	int need;

	va_start(ap, fmt);
	need = vsnprintf(NULL, 0, fmt, ap);
	va_end(ap);
	if (need < 0) return;
	if (t->n + (size_t)need + 1 > t->cap) {
		size_t cap = t->cap ? t->cap : 4096;
		char *b;

		while (t->n + (size_t)need + 1 > cap) cap *= 2;
		if (!(b = realloc(t->buf, cap))) return;
		t->buf = b;
		t->cap = cap;
	}
	va_start(ap, fmt);
	vsnprintf(t->buf + t->n, t->cap - t->n, fmt, ap);
	va_end(ap);
	t->n += (size_t)need;
}

/* The value the database is seeded with, for that key (src/db.c) */
static bool is_default(bool library, const char *key, const char *value)
{
	size_t n, i;
	const db_default *d = db_defaults(library ? DB_LIBRARY : DB_DEVICE, &n);

	for (i = 0; d && i < n; i++)
		if (!strcmp(d[i].key, key)) return !strcmp(d[i].value, value);
	return false;
}

bool syncgroups_merge(db *dev, db *lib, unsigned mask, const char *dir, const char *self,
                      const char *name, const char *model, long long now, const sync_net *nets, int nnets,
                      sync_net *add, int *nadd, syncgroups_result *out)
{
	char path[1024], self_file[64];
	rec_list recs = { 0 }, cur = { 0 };
	sync_net theirs[SYNCGROUPS_NETS];
	read_ctx c = { &recs, mask, true, theirs, 0, model };
	syncgroups_result res = { { 0 }, 0, false };
	text t = { 0 };
	bool ok = true;
	int i, k;

	if (nadd) *nadd = 0;
	if (!dev || !lib || !dir || !self || !self[0]) return false;
	snprintf(self_file, sizeof self_file, "%s.txt", self);
	if (snprintf(path, sizeof path, "%s/%s", dir, self_file) >= (int)sizeof path) return false;

	/* This one's last words, then the databases now: a value that differs
	 * is a change made here, at `now` */
	read_file(path, &c);
	for (i = 0; i < (int)NSETTINGS; i++) {
		now_ctx nc = { &cur, SETTINGS[i].lib };
		db *from = SETTINGS[i].lib ? lib : dev;
		size_t l = strlen(SETTINGS[i].key);
		char v[4096];

		if (SETTINGS[i].key[l - 1] == '.') db_each_prefix(from, SETTINGS[i].key, db_row, &nc);
		else if (db_has(from, SETTINGS[i].key) && db_get_str(from, SETTINGS[i].key, v, sizeof v, ""))
			db_row(SETTINGS[i].key, v, &nc);
	}
	for (i = 0; i < cur.n; i++) {
		rec *r;
		bool first;

		if (!(mask & (1u << cur.v[i].g))) continue;
		k = rec_find(&recs, cur.v[i].lib, cur.v[i].key);
		if (k >= 0 && recs.v[k].present && !strcmp(recs.v[k].value, cur.v[i].value)) continue;
		first = k < 0;
		if (!(r = rec_put(&recs, cur.v[i].lib, cur.v[i].key))) continue;
		r->g = cur.v[i].g;
		r->present = true;
		/* Said for the first time: a value as it ships is no choice, and
		 * older than any made anywhere (time 0), so a handheld that joins
		 * later never takes back what the player chose on another; a value
		 * the player chose is theirs from now */
		r->at = first && is_default(cur.v[i].lib, cur.v[i].key, cur.v[i].value) ? 0 : now;
		r->local = true;
		rec_value(r, cur.v[i].value);
	}
	for (i = 0; i < recs.n; i++)
		if (recs.v[i].present && rec_find(&cur, recs.v[i].lib, recs.v[i].key) < 0) {
			/* Back to its default here */
			recs.v[i].present = false;
			recs.v[i].at = now;
			recs.v[i].local = true;
		}

	/* The others' newer words, set here */
	{
		DIR *d = opendir(dir);
		struct dirent *e;

		c.own = false;
		if (!(mask & (1u << SG_PRIVATE))) c.nets = NULL;
		while (d && (e = readdir(d))) {
			size_t l = strlen(e->d_name);
			char p2[1024];

			if (e->d_name[0] == '.' || l < 5 || strcmp(e->d_name + l - 4, ".txt")) continue;
			if (!strcmp(e->d_name, self_file) || strstr(e->d_name, ".sync-conflict-")) continue;
			if (snprintf(p2, sizeof p2, "%s/%s", dir, e->d_name) >= (int)sizeof p2) continue;
			read_file(p2, &c);
		}
		if (d) closedir(d);
	}
	for (i = 0; i < recs.n; i++) {
		rec *r = &recs.v[i];
		db *to = r->lib ? lib : dev;
		int at = rec_find(&cur, r->lib, r->key);
		bool here = at >= 0;

		if (r->local) continue;
		if (r->present && (!here || strcmp(cur.v[at].value, r->value))) {
			if (db_set_str(to, r->key, r->value)) res.changed[r->g]++;
		} else if (!r->present && here) {
			if (db_del(to, r->key)) res.changed[r->g]++;
		}
	}
	/* The networks the others have and this one does not */
	for (i = 0; i < c.nnets && add && nadd; i++) {
		bool have = false;

		for (k = 0; k < nnets && !have; k++) have = !strcmp(nets[k].ssid, theirs[i].ssid);
		for (k = 0; k < *nadd && !have; k++) have = !strcmp(add[k].ssid, theirs[i].ssid);
		if (!have && *nadd < SYNCGROUPS_NETS) add[(*nadd)++] = theirs[i];
	}
	res.networks = nadd ? *nadd : 0;

	/* This one's file: its groups that are on, every setting's last word */
	put(&t, "zyperos-settings\t1\nname\t%s\n", name ? name : "");
	if (model && *model) put(&t, "model\t%s\n", model);
	for (i = 0; i < recs.n; i++) {
		char key[512], val[4096];

		if (!(mask & (1u << recs.v[i].g))) continue;
		esc(recs.v[i].key, key, sizeof key);
		esc(recs.v[i].value ? recs.v[i].value : "", val, sizeof val);
		put(&t, "set\t%s\t%s\t%s\t%lld\t%d\t%s\n", GROUPS[recs.v[i].g].word, recs.v[i].lib ? "L" : "D",
		    key, recs.v[i].at, recs.v[i].present ? 1 : 0, val);
	}
	if (mask & (1u << SG_PRIVATE))
		for (i = 0; i < nnets && nets; i++) {
			char ssid[80], psk[200];

			esc(nets[i].ssid, ssid, sizeof ssid);
			esc(nets[i].psk, psk, sizeof psk);
			put(&t, "wifi\t%s\t%s\t%s\n", ssid, nets[i].key_mgmt, psk);
		}
	if (t.buf) {
		int w = syncfile_write_if_changed(path, t.buf, t.n);

		if (w < 0) ok = false;
		res.wrote = w > 0;
	}
	free(t.buf);
	rec_free(&recs);
	rec_free(&cur);
	if (out) *out = res;
	return ok;
}
