/* SPDX-License-Identifier: GPL-3.0-only */
/* Immich's pictures kept on the handheld. See src/immichcache.h. */
#include "immichcache.h"

#include "recproto.h"
#include "syncfile.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>

/* A picture's files */
typedef struct {
	uint8_t id[16];
	int32_t small, large;      /* their sizes, 0 for not there */
	int64_t seen;              /* when it was last on the screen */
	bool    tell;              /* the file's own time does not say so yet */
} pic;

static struct {
	bool ready;
	char root[1024];
	long long cap, large_cap, bytes, larges;
	pic *v;
	int n, max;
	/* Open addressing over `v`: the place + 1, 0 for none */
	int *ix;
	int nix;
} g;
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
#define LOCK() pthread_mutex_lock(&mu)
#define UNLOCK() pthread_mutex_unlock(&mu)

#define DAY 86400

static unsigned slot_of(const uint8_t id[16])
{
	unsigned h;

	/* A UUID's own bits are as good as a hash of them */
	memcpy(&h, id + 10, sizeof h);
	return h ^ (unsigned)id[0] << 8 ^ id[3];
}

static bool index_make(int nix)
{
	int *ix = calloc((size_t)nix, sizeof *ix);

	if (!ix) return false;
	for (int i = 0; i < g.n; i++) {
		unsigned s = slot_of(g.v[i].id) & (unsigned)(nix - 1);

		while (ix[s]) s = (s + 1) & (unsigned)(nix - 1);
		ix[s] = i + 1;
	}
	free(g.ix);
	g.ix = ix;
	g.nix = nix;
	return true;
}

static pic *find(const uint8_t id[16])
{
	if (!g.nix) return NULL;
	for (unsigned s = slot_of(id) & (unsigned)(g.nix - 1); g.ix[s]; s = (s + 1) & (unsigned)(g.nix - 1))
		if (!memcmp(g.v[g.ix[s] - 1].id, id, 16)) return &g.v[g.ix[s] - 1];
	return NULL;
}

static pic *find_or_add(const uint8_t id[16])
{
	pic *p = find(id);
	unsigned s;

	if (p) return p;
	if (g.n == g.max) {
		int max = g.max ? g.max * 2 : 512;
		pic *v = realloc(g.v, (size_t)max * sizeof *v);

		if (!v) return NULL;
		g.v = v;
		g.max = max;
	}
	if ((g.n + 1) * 2 > g.nix && !index_make(g.nix ? g.nix * 2 : 1024)) return NULL;
	p = &g.v[g.n++];
	memset(p, 0, sizeof *p);
	memcpy(p->id, id, 16);
	for (s = slot_of(id) & (unsigned)(g.nix - 1); g.ix[s]; s = (s + 1) & (unsigned)(g.nix - 1)) ;
	g.ix[s] = g.n;
	return p;
}

static void path_of(const uint8_t id[16], bool large, char *out, size_t n)
{
	char t[IMM_ID_MAX];

	/* Closed, it has no folder, and a file of it has no place: never one
	 * at the root of everything */
	if (!g.root[0]) { snprintf(out, n, "%s", "/nonexistent/closed"); return; }
	imm_id_text(id, t);
	snprintf(out, n, "%s/%s%s.jpg", g.root, t, large ? "-l" : "");
}

/* "<id>.jpg" or "<id>-l.jpg" */
static bool name_read(const char *name, uint8_t id[16], bool *large)
{
	char t[IMM_ID_MAX];

	if (strlen(name) < 40) return false;
	memcpy(t, name, 36);
	t[36] = '\0';
	*large = !strcmp(name + 36, "-l.jpg");
	return (*large || !strcmp(name + 36, ".jpg")) && imm_id_pack(t, id);
}

static bool list_name(const char *name)
{
	size_t l = strlen(name);

	return l > 5 && !strcmp(name + l - 5, ".list");
}

/* ---- room ----------------------------------------------------------------- */

static int least_seen(const void *x, const void *y)
{
	const pic *a = x, *b = y;

	return a->seen != b->seen ? (a->seen < b->seen ? -1 : 1) : memcmp(a->id, b->id, 16);
}

static void drop_file(pic *p, bool large)
{
	char f[1200];

	path_of(p->id, large, f, sizeof f);
	unlink(f);
	g.bytes -= large ? p->large : p->small;
	if (large) { g.larges -= p->large; p->large = 0; }
	else p->small = 0;
}

static long long card_left(const char *dir)
{
	struct statvfs v;

	return statvfs(dir, &v) == 0 ? (long long)v.f_bavail * (long long)v.f_frsize : -1;
}

static long long (*g_left)(const char *dir) = card_left;
static long long g_least = IMC_LEAST;

/* What the pictures may take now: the cap, or what the card would have over
 * the player's room were none of them there, which does not change as they
 * come and go. 0 for nothing. A card that does not say is not refused. */
static long long cap_now(void)
{
	const long long left = g_left(g.root), room = left + g.bytes - (long long)RECP_MIN_FREE;

	if (left < 0 || room >= g.cap) return g.cap;
	return room < g_least ? 0 : room;
}

/* Over a cap: the least recently seen go, down to nine tenths of it, so it
 * is not done again for each picture that comes. False when none may stay. */
static bool make_room(void)
{
	const long long cap = cap_now(), large_cap = cap / 3 < g.large_cap && cap < g.cap ? cap / 3 : g.large_cap;
	int keep = 0;

	if (g.bytes <= cap && g.larges <= large_cap) return cap > 0;
	qsort(g.v, (size_t)g.n, sizeof *g.v, least_seen);
	if (g.larges > large_cap)
		for (int i = 0; i < g.n && g.larges > large_cap / 10 * 9; i++)
			if (g.v[i].large) drop_file(&g.v[i], true);
	if (g.bytes > cap)
		for (int i = 0; i < g.n && g.bytes > cap / 10 * 9; i++) {
			if (g.v[i].large) drop_file(&g.v[i], true);
			if (g.v[i].small) drop_file(&g.v[i], false);
		}
	for (int i = 0; i < g.n; i++)
		if (g.v[i].small || g.v[i].large) g.v[keep++] = g.v[i];
	g.n = keep;
	if (g.nix) index_make(g.nix);
	return cap > 0;
}

bool imc_room(void)
{
	bool ok;

	LOCK();
	ok = g.ready && make_room();
	UNLOCK();
	return ok;
}

void imc_card(long long (*left)(const char *dir), long long least)
{
	g_left = left ? left : card_left;
	g_least = left ? least : IMC_LEAST;
}

/* ---- open and close ------------------------------------------------------- */

typedef struct { char name[64]; time_t at; } list_file;

static int newest_list(const void *x, const void *y)
{
	const list_file *a = x, *b = y;

	return a->at > b->at ? -1 : a->at < b->at ? 1 : strcmp(a->name, b->name);
}

static void state_free(void)
{
	free(g.v);
	free(g.ix);
	memset(&g, 0, sizeof g);
}

bool imc_open(const char *root, long long cap, long long large_cap)
{
	list_file *lists = NULL;
	int nlists = 0, maxlists = 0;
	struct dirent *e;
	DIR *d;

	LOCK();
	if (g.ready) { UNLOCK(); return true; }
	state_free();
	snprintf(g.root, sizeof g.root, "%s", root);
	g.cap = cap;
	g.large_cap = large_cap;
	if (!syncfile_mkdirs(root) || !(d = opendir(root))) { UNLOCK(); return false; }
	while ((e = readdir(d))) {
		struct stat st;
		uint8_t id[16];
		bool large;
		pic *p;

		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
		if (fstatat(dirfd(d), e->d_name, &st, AT_SYMLINK_NOFOLLOW) != 0) continue;
		if (S_ISREG(st.st_mode) && list_name(e->d_name) && strlen(e->d_name) < sizeof lists->name) {
			if (nlists == maxlists) {
				list_file *l = realloc(lists, (size_t)(maxlists += 32) * sizeof *l);

				if (!l) break;
				lists = l;
			}
			snprintf(lists[nlists].name, sizeof lists->name, "%s", e->d_name);
			lists[nlists++].at = st.st_mtime;
			continue;
		}
		/* A file cut short (".part"), or none of ours */
		if (!S_ISREG(st.st_mode) || !st.st_size || st.st_size > 0x7fffffff || !name_read(e->d_name, id, &large) || !(p = find_or_add(id))) {
			unlinkat(dirfd(d), e->d_name, 0);
			continue;
		}
		if (large) p->large = (int32_t)st.st_size, g.larges += st.st_size;
		else p->small = (int32_t)st.st_size;
		g.bytes += st.st_size;
		if (st.st_mtime > p->seen) p->seen = st.st_mtime;
	}
	if (nlists > IMC_LISTS) {
		qsort(lists, (size_t)nlists, sizeof *lists, newest_list);
		for (int i = IMC_LISTS; i < nlists; i++) unlinkat(dirfd(d), lists[i].name, 0);
	}
	free(lists);
	closedir(d);
	make_room();
	g.ready = true;
	UNLOCK();
	return true;
}

bool imc_ready(void)
{
	bool r;

	LOCK();
	r = g.ready;
	UNLOCK();
	return r;
}

void imc_close(void)
{
	LOCK();
	for (int i = 0; g.ready && i < g.n; i++) {
		struct timespec t[2] = { { .tv_sec = (time_t)g.v[i].seen }, { .tv_sec = (time_t)g.v[i].seen } };
		char f[1200];

		if (!g.v[i].tell) continue;
		path_of(g.v[i].id, !g.v[i].small, f, sizeof f);
		utimensat(AT_FDCWD, f, t, 0);
	}
	state_free();
	UNLOCK();
}

/* ---- what a frame asks ---------------------------------------------------- */

bool imc_has(const uint8_t id[16], bool large)
{
	const pic *p;
	bool r;

	LOCK();
	p = g.ready ? find(id) : NULL;
	r = p && (large ? p->large : p->small) > 0;
	UNLOCK();
	return r;
}

void imc_path(const uint8_t id[16], bool large, char *out, size_t n)
{
	LOCK();
	path_of(id, large, out, n);
	UNLOCK();
}

void imc_put(const uint8_t id[16], bool large)
{
	char f[1200];
	struct stat st;
	pic *p;

	LOCK();
	path_of(id, large, f, sizeof f);
	if (g.ready && stat(f, &st) == 0 && st.st_size > 0 && st.st_size <= 0x7fffffff) {
		if ((p = find_or_add(id))) {
			g.bytes += st.st_size - (large ? p->large : p->small);
			if (large) g.larges += st.st_size - p->large, p->large = (int32_t)st.st_size;
			else p->small = (int32_t)st.st_size;
			p->seen = (int64_t)time(NULL);
			make_room();
		} else {
			unlink(f);
		}
	}
	UNLOCK();
}

void imc_seen(const uint8_t id[16])
{
	int64_t now = (int64_t)time(NULL);
	pic *p;

	LOCK();
	if (g.ready && (p = find(id)) && (now - p->seen >= DAY || p->seen > now)) {
		p->seen = now;
		p->tell = true;
	}
	UNLOCK();
}

long long imc_bytes(int *smalls)
{
	long long b;
	int n = 0;

	LOCK();
	for (int i = 0; i < g.n; i++) n += g.v[i].small > 0;
	b = g.bytes;
	UNLOCK();
	if (smalls) *smalls = n;
	return b;
}

/* ---- the lists ------------------------------------------------------------ */

/* A list's file: this, then its records as they are in memory. Made and read
 * by one build on one handheld; any other's does not fit and is no list. */
typedef struct { char mark[8]; uint32_t size, n; } list_head;
#define MARK_PHOTOS "immpho1"
#define MARK_ALBUMS "immalb1"

static bool name_ok(const char *name)
{
	size_t l = strlen(name);

	return l && l < 40 && strspn(name, "abcdefghijklmnopqrstuvwxyz0123456789-") == l;
}

static bool save(const char *name, const char *mark, const void *v, size_t size, int n)
{
	list_head h = { .size = (uint32_t)size, .n = (uint32_t)n };
	char p[1200], tmp[1240];
	bool ok, ready;
	FILE *f;

	LOCK();
	ready = g.ready;
	snprintf(p, sizeof p, "%s/%s.list", g.root, name);
	UNLOCK();
	snprintf(h.mark, sizeof h.mark, "%s", mark);
	snprintf(tmp, sizeof tmp, "%s.part", p);
	if (!ready || !name_ok(name) || n < 0 || !imc_room() || !(f = fopen(tmp, "wb"))) return false;
	ok = fwrite(&h, sizeof h, 1, f) == 1 && (!n || fwrite(v, size, (size_t)n, f) == (size_t)n);
	if (fclose(f) != 0) ok = false;
	if (ok && rename(tmp, p) != 0) ok = false;
	if (!ok) unlink(tmp);
	return ok;
}

static int load(const char *name, const char *mark, size_t size, int max, void **out)
{
	char p[1200];
	list_head h;
	bool ready;
	int n = -1;
	FILE *f;

	*out = NULL;
	LOCK();
	ready = g.ready;
	snprintf(p, sizeof p, "%s/%s.list", g.root, name);
	UNLOCK();
	if (!ready || !name_ok(name) || !(f = fopen(p, "rb"))) return -1;
	if (fread(&h, sizeof h, 1, f) == 1 && !memcmp(h.mark, mark, strlen(mark) + 1) && h.size == size && h.n <= (uint32_t)max &&
	    (*out = malloc((size_t)(h.n ? h.n : 1) * size))) {
		if (fread(*out, size, h.n, f) == h.n) {
			n = (int)h.n;
		} else {
			free(*out);
			*out = NULL;
		}
	}
	fclose(f);
	return n;
}

bool imc_list_save(const char *name, const imm_photo *p, int n)
{
	return save(name, MARK_PHOTOS, p, sizeof *p, n);
}

int imc_list_load(const char *name, imm_photo **out)
{
	void *v;
	int n = load(name, MARK_PHOTOS, sizeof **out, 1000000, &v);

	*out = v;
	/* Read from a file: its words end where they must */
	for (int i = 0; i < n; i++) (*out)[i].name[sizeof (*out)[i].name - 1] = '\0';
	return n;
}

bool imc_albums_save(const imm_album *a, int n)
{
	return save("albums", MARK_ALBUMS, a, sizeof *a, n);
}

int imc_albums_load(imm_album *out, int max)
{
	void *v;
	int n = load("albums", MARK_ALBUMS, sizeof *out, 100000, &v), k = 0;
	const imm_album *a = v;

	for (int i = 0; i < n && k < max; i++) {
		imm_album x = a[i];

		x.id[IMM_ID_MAX - 1] = x.cover[IMM_ID_MAX - 1] = x.name[IMM_NAME_MAX - 1] = '\0';
		if (imm_uuid(x.id) && (!x.cover[0] || imm_uuid(x.cover))) out[k++] = x;
	}
	free(v);
	return n < 0 ? -1 : k;
}

void imc_clear(const char *root)
{
	struct dirent *e;
	DIR *d;

	LOCK();
	state_free();
	if ((d = opendir(root))) {
		while ((e = readdir(d)))
			if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) unlinkat(dirfd(d), e->d_name, 0);
		closedir(d);
		rmdir(root);
	}
	UNLOCK();
}
