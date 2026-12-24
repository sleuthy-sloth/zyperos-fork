/* SPDX-License-Identifier: GPL-3.0-only */
/* Album's model. See src/album.h. */
#include "album.h"

#include "macfiles.h"
#include "recproto.h"
#include "shotname.h"
#include "spawn.h"
#include "vidstill.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

bool alb_listed(const char *name)
{
	static const char *const ends[] = { ".png", ".jpg", ".jpeg" };
	size_t n;

	if (card_hidden_name(name)) return false;
	n = strlen(name);
	for (size_t i = 0; i < sizeof ends / sizeof *ends; i++) {
		size_t e = strlen(ends[i]);

		if (n > e && !strcasecmp(name + n - e, ends[i])) return true;
	}
	return false;
}

void alb_head_of(long when, long now, alb_group g, alb_head *out)
{
	long day, ago = shot_days_before(when, now);
	int ny, h, mi, s;

	if (ago < 0) { when = now; ago = 0; }
	day = when / 86400;
	shot_parts(when, &out->year, &out->mon, &out->day, &h, &mi, &s);
	shot_parts(now, &ny, &h, &mi, &s, &h, &mi);
	/* 2000-01-01, day 0, was a Saturday */
	out->wday = (int)((day + 6) % 7);
	out->dated = false;
	if (g == ALB_G_YEARS) {
		out->kind = ALB_H_YEAR;
		out->key = 1000000 + out->year;
	} else if (g == ALB_G_MONTHS) {
		out->kind = ALB_H_MONTH;
		out->key = 2000000 + out->year * 12L + out->mon;
		out->dated = out->year != ny;
	} else if (ago <= 0) {
		out->kind = ALB_H_TODAY;
		out->key = 4000000;
	} else if (g == ALB_G_DAYS || ago < ALB_HEAD_DAYS) {
		out->kind = ago == 1 ? ALB_H_YESTERDAY : ago < 7 ? ALB_H_WEEKDAY : ALB_H_DAY;
		out->key = 3000000 + day;
		out->dated = g == ALB_G_DAYS && out->year != ny;
	} else if (out->year == ny) {
		out->kind = ALB_H_MONTH;
		out->key = 2000000 + out->year * 12L + out->mon;
	} else {
		out->kind = ALB_H_YEAR;
		out->key = 1000000 + out->year;
	}
}

/* ---- the scan ------------------------------------------------------------- */

/* `count`: how many alone, no item kept and no file looked at */
typedef struct { alb_item *it; int n, cap; bool full, count; const atomic_bool *stop; } alb_list;

/* No more to be read: out of memory, or told to stop */
static bool list_over(const alb_list *l)
{
	return l->full || (l->stop && atomic_load_explicit(l->stop, memory_order_relaxed));
}

static alb_item *list_add(alb_list *l)
{
	if (l->n == l->cap) {
		int cap = l->cap ? l->cap * 2 : 256;
		alb_item *g = realloc(l->it, (size_t)cap * sizeof *g);

		if (!g) { l->full = true; return NULL; }
		l->it = g;
		l->cap = cap;
	}
	memset(&l->it[l->n], 0, sizeof *l->it);
	return &l->it[l->n++];
}

/* A file's own time as shot_secs keeps one: its wall clock */
static long stat_when(const struct stat *st)
{
	struct tm tm;
	time_t t = st->st_mtime;
	long when;

	localtime_r(&t, &tm);
	when = shot_secs(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
	return when < 0 ? 0 : when;
}

static long file_when(const char *path)
{
	struct stat st;

	return stat(path, &st) != 0 ? -1 : stat_when(&st);
}

/* A recording's length and shape, into its item; none for a file that is
 * no video, which is listed all the same: it can still be deleted */
static void video_facts(const char *path, alb_item *it)
{
	/* Never through a link, as no picture is listed by one */
	const int fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
	FILE *f = fd >= 0 ? fdopen(fd, "rb") : NULL;
	vidstill v;

	if (!f) {
		if (fd >= 0) close(fd);
		return;
	}
	if (vidstill_read(f, &v) && v.w <= 0xffff && v.h <= 0xffff) {
		it->ms = (unsigned)v.ms;
		it->vw = (unsigned short)v.w;
		it->vh = (unsigned short)v.h;
	}
	fclose(f);
}

/* zyrec makes the cut recording `path` whole from the list beside it
 * (src/zyrec/cut.h): 0 for whole, 1 where it cannot be, anything else for not
 * now, a card that takes no index or no zyrec here among them. It writes the index alone, so it is as quick for an hour as for a
 * minute. */
static int part_finish(const char *card, const char *path)
{
	char bin[1200];
	char *argv[] = { bin, "--finish", (char *)path, NULL };

	snprintf(bin, sizeof bin, "%s/ZyperOS/zyrec", card);
	if (access(bin, X_OK) != 0) return 2;
	return spawn_capture(argv, NULL, 0, 120);
}

/* A recording's own while it is written, or after a cut: its file or its list */
static bool part_left(const char *name)
{
	const size_t n = strlen(name), e = sizeof RECP_PART - 1;

	return n > 1 + e + 4 && name[0] == '.' && !strncasecmp(name + n - e - 4, ".mp4", 4) &&
	       (!strcmp(name + n - e, RECP_PART) || !strcmp(name + n - e, RECP_LIST));
}

/* A recording its zyrec let go of before it had its name (album.h). Whole, it
 * gets it, in `named`, and true is said; cut short, it is made whole first, and
 * is gone where there is too little of it. One a zyrec still has is left
 * alone, as a game's goes on while the launcher starts again. Its list goes
 * with it, and one with no recording too. */
static bool part_end(const char *card, const char *path, int dir, const char *name, char *named, size_t cap)
{
	const size_t n = strlen(name), e = sizeof RECP_PART - 1;
	char to[256], list[256], full[1536];
	struct stat st;
	vidstill v;
	bool whole = false, over = false, got = false;
	FILE *f;
	int fd, d2;

	_Static_assert(sizeof RECP_PART == sizeof RECP_LIST, "one length for both");
	if (n >= sizeof list) return false;
	if (!strcmp(name + n - e, RECP_LIST)) {
		snprintf(to, sizeof to, "%.*s%s", (int)(n - e), name, RECP_PART);
		if (fstatat(dir, to, &st, AT_SYMLINK_NOFOLLOW) != 0 && errno == ENOENT) unlinkat(dir, name, 0);
		return false;
	}
	snprintf(list, sizeof list, "%.*s%s", (int)(n - e), name, RECP_LIST);
	if ((fd = openat(dir, name, O_RDONLY | O_CLOEXEC | O_NOFOLLOW)) < 0) return false;
	if (flock(fd, LOCK_EX | LOCK_NB) == 0) {
		if (fstatat(dir, list, &st, AT_SYMLINK_NOFOLLOW) != 0) {
			over = errno == ENOENT;
		} else if (snprintf(full, sizeof full, "%s/%s", path, name) < (int)sizeof full) {
			/* zyrec takes the lock itself. One in its way is another look at
			 * the same folder, which ends it. */
			flock(fd, LOCK_UN);
			over = part_finish(card, full) == 1;
			if (flock(fd, LOCK_EX | LOCK_NB) != 0) {
				close(fd);
				return false;
			}
		}
		if ((d2 = dup(fd)) >= 0) {
			if ((f = fdopen(d2, "rb"))) {
				whole = vidstill_read(f, &v);
				fclose(f);
			} else {
				close(d2);
			}
		}
		snprintf(to, sizeof to, "%.*s", (int)(n - e - 1), name + 1);
		/* Never over a file that has the name */
		if (whole && fstatat(dir, to, &st, AT_SYMLINK_NOFOLLOW) != 0 && errno == ENOENT) {
			if (renameat(dir, name, dir, to) == 0) {
				unlinkat(dir, list, 0);
				got = snprintf(named, cap, "%s", to) < (int)cap;
			}
		} else if (!whole && over) {
			unlinkat(dir, name, 0);
			unlinkat(dir, list, 0);
		}
	}
	close(fd);
	return got;
}

/* The shot `name` in the folder `rel` of the card, open as `d`, onto the list;
 * false where the list takes no more */
static bool one_shot(DIR *d, const char *dir, const char *rel, const char *name, bool openbor, int owner, alb_list *l)
{
	char game[256];
	struct stat st;
	alb_item *it;
	long when = 0;

	if (openbor) {
		if (!shot_parse_openbor(name, game, sizeof game, NULL)) return true;
		if (!l->count) {
			if (fstatat(dirfd(d), name, &st, 0) != 0) return true;
			when = stat_when(&st);
		}
	} else if (!shot_parse(name, game, sizeof game, &when)) {
		return true;
	}
	if (strlen(rel) + 1 + strlen(name) >= sizeof it->path) return true;
	if (l->count) { l->n++; return true; }
	if (!(it = list_add(l))) return false;
	snprintf(it->path, sizeof it->path, "%s/%s", rel, name);
	it->when = when;
	it->owner = (short)owner;
	it->glen = (unsigned short)strlen(game);
	it->kind = ALB_SHOT;
	if (vidstill_named(name)) {
		char p[1536];

		it->kind = ALB_VIDEO;
		snprintf(p, sizeof p, "%s/%s", dir, name);
		video_facts(p, it);
	}
	return true;
}

/* alb_kept's: the page looks off the frame, and the home asks */
static struct { pthread_mutex_t lock; char rel[600]; } g_kept = { .lock = PTHREAD_MUTEX_INITIALIZER };

static void kept(const char *rel, const char *name)
{
	pthread_mutex_lock(&g_kept.lock);
	if (!g_kept.rel[0]) snprintf(g_kept.rel, sizeof g_kept.rel, "%s/%s", rel, name);
	pthread_mutex_unlock(&g_kept.lock);
}

bool alb_kept(char *rel, size_t n)
{
	bool is;

	pthread_mutex_lock(&g_kept.lock);
	is = g_kept.rel[0] && snprintf(rel, n, "%s", g_kept.rel) < (int)n;
	g_kept.rel[0] = '\0';
	pthread_mutex_unlock(&g_kept.lock);
	return is;
}

/* One folder of shots, `rel` from the card's root. What a recording left is
 * looked at after the rest: one that gets its name then is in no folder
 * read before, and goes onto the list by it. */
static void scan_shots(const char *card, const char *rel, bool openbor, int owner, alb_list *l)
{
	char dir[1024], named[256];
	struct dirent *e;
	bool left = false;
	DIR *d;

	snprintf(dir, sizeof dir, "%s/%s", card, rel);
	if (!(d = opendir(dir))) return;
	while (!list_over(l) && (e = readdir(d))) {
		if (card_hidden_name(e->d_name)) left |= part_left(e->d_name);
		else if (!one_shot(d, dir, rel, e->d_name, openbor, owner, l)) break;
	}
	if (left && !list_over(l)) {
		rewinddir(d);
		while (!list_over(l) && (e = readdir(d)))
			if (part_left(e->d_name) && part_end(card, dir, dirfd(d), e->d_name, named, sizeof named)) {
				kept(rel, named);
				if (!one_shot(d, dir, rel, named, openbor, owner, l)) break;
			}
	}
	closedir(d);
}

static void scan_pictures(const char *card, const char *rel, int depth, alb_list *l)
{
	char dir[1024], sub[512];
	struct dirent *e;
	struct stat st;
	DIR *d;

	snprintf(dir, sizeof dir, "%s/%s", card, rel);
	if (!(d = opendir(dir))) return;
	while (!list_over(l) && (e = readdir(d))) {
		alb_item *it;

		if (card_hidden_name(e->d_name)) continue;
		if (strlen(rel) + 1 + strlen(e->d_name) >= sizeof it->path) continue;
		/* Counted by its name, where the folder says what kind it is */
		if (l->count && e->d_type == DT_REG) {
			l->n += alb_listed(e->d_name);
			continue;
		}
		/* A link is no picture of this card's */
		if (fstatat(dirfd(d), e->d_name, &st, AT_SYMLINK_NOFOLLOW) != 0) continue;
		if (S_ISDIR(st.st_mode)) {
			if (depth < ALB_PICTURES_DEPTH) {
				snprintf(sub, sizeof sub, "%s/%s", rel, e->d_name);
				scan_pictures(card, sub, depth + 1, l);
			}
			continue;
		}
		if (!S_ISREG(st.st_mode) || !alb_listed(e->d_name)) continue;
		if (l->count) { l->n++; continue; }
		if (!(it = list_add(l))) break;
		snprintf(it->path, sizeof it->path, "%s/%s", rel, e->d_name);
		it->when = stat_when(&st);
		it->owner = -1;
		it->kind = ALB_PIC;
	}
	closedir(d);
}

static int newest_first(const void *x, const void *y)
{
	const alb_item *a = x, *b = y;

	return a->when != b->when ? (a->when > b->when ? -1 : 1) : strcmp(a->path, b->path);
}

/* Every folder Album has pictures in */
static void scan_all(const char *card, const alb_sys *sys, int nsys, int openbor, alb_list *l)
{
	char rel[512];

	for (int si = 0; si < nsys; si++) {
		int k;

		if (!sys[si].folder || !sys[si].folder[0]) continue;
		for (k = 0; k < si; k++)
			if (sys[k].folder && !strcmp(sys[k].folder, sys[si].folder)) break;
		if (k == si) {
			snprintf(rel, sizeof rel, "%s/%s", SHOT_DIR, sys[si].folder);
			scan_shots(card, rel, false, si, l);
		}
		if (si == openbor) scan_shots(card, SHOT_OPENBOR_DIR, true, si, l);
	}
	snprintf(rel, sizeof rel, "%s/%s", SHOT_DIR, SHOT_LAUNCHER_DIR);
	scan_shots(card, rel, false, -1, l);
	scan_pictures(card, ALB_PICTURES_DIR, 1, l);
}

int alb_scan(const char *card, const alb_sys *sys, int nsys, int openbor, const atomic_bool *stop, alb_item **out)
{
	alb_list l = { .stop = stop };

	*out = NULL;
	scan_all(card, sys, nsys, openbor, &l);
	if (list_over(&l)) { free(l.it); return -1; }
	if (!l.n) { free(l.it); return 0; }
	qsort(l.it, (size_t)l.n, sizeof *l.it, newest_first);
	*out = l.it;
	return l.n;
}

int alb_count(const char *card, const alb_sys *sys, int nsys, int openbor)
{
	alb_list l = { .count = true };

	scan_all(card, sys, nsys, openbor, &l);
	return l.n;
}

int alb_put_in(alb_item **it, int *n, const alb_item *x)
{
	alb_item *g = realloc(*it, (size_t)(*n + 1) * sizeof *g);
	int lo = 0, hi = *n;

	if (!g) return -1;
	*it = g;
	while (lo < hi) {
		int mid = (lo + hi) / 2;

		if (newest_first(&g[mid], x) < 0) lo = mid + 1;
		else hi = mid;
	}
	memmove(&g[lo + 1], &g[lo], (size_t)(*n - lo) * sizeof *g);
	g[lo] = *x;
	(*n)++;
	return lo;
}

/* ---- the albums ----------------------------------------------------------- */

const char *alb_base(const alb_item *it)
{
	const char *s = strrchr(it->path, '/');

	return s ? s + 1 : it->path;
}

static bool same_game(const alb_album *a, const alb_item *it)
{
	return alb_of_game(it) && it->owner == a->owner && it->glen && strlen(a->game) == it->glen &&
	       !memcmp(a->game, alb_base(it), it->glen);
}

bool alb_in_album(const alb_album *a, const alb_item *it)
{
	switch (a->kind) {
	case ALB_A_FAV: return it->fav && !it->days;
	case ALB_A_PICS: return it->kind == ALB_PIC && !it->days;
	case ALB_A_VIDEOS: return it->kind == ALB_VIDEO && !it->days;
	case ALB_A_GAME: return same_game(a, it) && !it->days;
	case ALB_A_DELETED: return it->days > 0;
	}
	return false;
}

int alb_albums(const alb_item *it, int n, const alb_item *del, int ndel, alb_album *out, int cap)
{
	int na = 0, games;

	if (cap < 4) return 0;
	memset(out, 0, (size_t)cap * sizeof *out);
	out[na] = (alb_album){ .kind = ALB_A_FAV, .owner = -1, .first = -1 };
	out[na + 1] = (alb_album){ .kind = ALB_A_PICS, .owner = -1, .first = -1 };
	out[na + 2] = (alb_album){ .kind = ALB_A_VIDEOS, .owner = -1, .first = -1 };
	for (int i = 0; i < n; i++)
		for (int k = 0; k < 3; k++)
			if (alb_in_album(&out[na + k], &it[i])) {
				if (!out[na + k].count++) out[na + k].first = i;
			}
	na += out[na + 2].count ? 3 : 2;
	games = na;
	for (int i = 0; i < n; i++) {
		int k;

		if (!alb_of_game(&it[i]) || !it[i].glen || it[i].glen >= sizeof out->game) continue;
		for (k = games; k < na; k++)
			if (same_game(&out[k], &it[i])) break;
		if (k == na) {
			if (na >= cap - 1) continue;   /* room for Recently Deleted, always */
			out[na] = (alb_album){ .kind = ALB_A_GAME, .owner = it[i].owner, .first = i };
			memcpy(out[na].game, alb_base(&it[i]), it[i].glen);
			na++;
		}
		out[k].count++;
	}
	out[na] = (alb_album){ .kind = ALB_A_DELETED, .owner = -1, .count = ndel, .first = ndel > 0 && del ? 0 : -1 };
	return na + 1;
}

/* ---- favorites ------------------------------------------------------------ */

static int by_path(const void *x, const void *y)
{
	return strcmp((*(alb_item *const *)x)->path, (*(alb_item *const *)y)->path);
}

typedef struct { const char *card; alb_item **ix; int n; char (*stale)[sizeof ALB_FAV_KEY + sizeof ((alb_item *)0)->path]; int nstale, cap; } fav_walk;

static bool fav_each(const char *key, const char *value, void *ctx)
{
	fav_walk *w = ctx;
	alb_item k, *kp = &k, **hit;
	char p[1536];

	(void)value;
	snprintf(k.path, sizeof k.path, "%s", key + sizeof ALB_FAV_KEY - 1);
	hit = w->n ? bsearch(&kp, w->ix, (size_t)w->n, sizeof *w->ix, by_path) : NULL;
	if (hit) {
		(*hit)->fav = 1;
		return true;
	}
	/* Not read, and there: its system has no games on the card now. Its
	 * mark waits for them. */
	snprintf(p, sizeof p, "%s/%s", w->card, k.path);
	if (access(p, F_OK) == 0) return true;
	/* Not to be told now (a card with errors): it is not gone */
	if (errno != ENOENT && errno != ENOTDIR) return true;
	if (w->nstale < w->cap) snprintf(w->stale[w->nstale++], sizeof *w->stale, "%s", key);
	return true;
}

void alb_fav_load(db *lib, const char *card, alb_item *it, int n)
{
	fav_walk w = { .card = card, .n = n, .cap = 64 };

	for (int i = 0; i < n; i++) it[i].fav = 0;
	if (!lib) return;
	w.ix = n ? malloc((size_t)n * sizeof *w.ix) : NULL;
	w.stale = malloc((size_t)w.cap * sizeof *w.stale);
	if ((n && !w.ix) || !w.stale) { free(w.ix); free(w.stale); return; }
	for (int i = 0; i < n; i++) w.ix[i] = &it[i];
	if (n) qsort(w.ix, (size_t)n, sizeof *w.ix, by_path);
	db_each_prefix(lib, ALB_FAV_KEY, fav_each, &w);
	/* The key of a file that is gone (deleted on a computer): dropped, a
	 * few a read, after the walk */
	for (int i = 0; i < w.nstale; i++) db_del(lib, w.stale[i]);
	free(w.ix);
	free(w.stale);
}

bool alb_fav_set(db *lib, alb_item *it, bool on)
{
	char key[sizeof ALB_FAV_KEY + sizeof it->path];

	if (!lib) return false;
	snprintf(key, sizeof key, "%s%s", ALB_FAV_KEY, it->path);
	if (on ? !db_set_int(lib, key, 1) : (db_has(lib, key) && !db_del(lib, key))) return false;
	it->fav = on;
	return true;
}

/* ---- Recently Deleted ----------------------------------------------------- */

typedef struct {
	long day;
	long seen;       /* the day alb_purge first found it over, or dated ahead; 0 for neither */
	char path[sizeof ((alb_item *)0)->path];
} del_line;

/* A path Album itself could have written: from the card's root, no part of
 * it ".." or empty, and a picture's or a recording's name at its end */
static bool del_path_ok(const char *p)
{
	const char *s = p, *base = p;

	if (!*p || *p == '/') return false;
	while (*s) {
		const char *e = strchr(s, '/');
		size_t len = e ? (size_t)(e - s) : strlen(s);

		if (!len || (len == 2 && s[0] == '.' && s[1] == '.') || (len == 1 && s[0] == '.')) return false;
		base = s;
		if (!e) break;
		s = e + 1;
	}
	return alb_listed(base) || (!card_hidden_name(base) && shot_parse(base, NULL, 0, NULL));
}

static void del_file_path(const char *card, const char *rel, char *out, size_t n)
{
	snprintf(out, n, "%s/%s/%s", card, ALB_DELETED_DIR, rel);
}

/* The list's good lines whose file is in .album/deleted, in the file's
 * order (the oldest delete first); how many, -1 with no memory or a card
 * that would not give the list, which is no empty one: what is written after
 * would drop every line */
static int del_read(const char *card, del_line **out)
{
	char p[1536], line[512];
	del_line *l = NULL;
	int n = 0, cap = 0;
	FILE *f;

	*out = NULL;
	snprintf(p, sizeof p, "%s/%s", card, ALB_DELETED_LIST);
	if (!(f = fopen(p, "r"))) return errno == ENOENT || errno == ENOTDIR ? 0 : -1;
	while (fgets(line, sizeof line, f)) {
		char *tab = strchr(line, '\t'), *end;
		size_t len = strlen(line);
		long day, seen = 0;

		if (!len || line[len - 1] != '\n' || !tab) continue;
		line[len - 1] = 0;
		if (len > 1 && line[len - 2] == '\r') line[len - 2] = 0;
		day = strtol(line, &end, 10);
		if (end != line && *end == ',') seen = strtol(end + 1, &end, 10);
		if (end != tab || end == line || day < 0 || strlen(tab + 1) >= sizeof l->path || !del_path_ok(tab + 1)) continue;
		del_file_path(card, tab + 1, p, sizeof p);
		if (access(p, F_OK) != 0 && (errno == ENOENT || errno == ENOTDIR)) continue;
		if (n == cap) {
			del_line *g = realloc(l, (size_t)(cap ? cap * 2 : 32) * sizeof *g);

			if (!g) { free(l); fclose(f); return -1; }
			l = g;
			cap = cap ? cap * 2 : 32;
		}
		l[n].day = day;
		l[n].seen = seen > 0 ? seen : 0;
		snprintf(l[n].path, sizeof l[n].path, "%s", tab + 1);
		n++;
	}
	if (ferror(f)) { free(l); fclose(f); return -1; }
	fclose(f);
	*out = l;
	return n;
}

static bool make_dirs(const char *path)
{
	char b[1536];

	snprintf(b, sizeof b, "%s", path);
	for (char *s = b + 1; *s; s++) {
		if (*s != '/') continue;
		*s = 0;
		if (mkdir(b, 0755) != 0 && errno != EEXIST) return false;
		*s = '/';
	}
	return true;
}

/* The folder of `path` synced: what was renamed into it is there after a
 * power cut. A card whose file system has none of it is no failure. */
static void dir_sync(const char *path)
{
	char b[1600], *s;
	int fd;

	snprintf(b, sizeof b, "%s", path);
	if (!(s = strrchr(b, '/'))) return;
	*s = 0;
	if ((fd = open(b, O_RDONLY | O_CLOEXEC)) < 0) return;
	(void)fsync(fd);
	close(fd);
}

/* The list written whole, beside itself, synced, then put in its place */
static bool del_write(const char *card, const del_line *l, int n)
{
	char p[1536], tmp[1600];
	bool ok = true;
	FILE *f;

	snprintf(p, sizeof p, "%s/%s", card, ALB_DELETED_LIST);
	snprintf(tmp, sizeof tmp, "%s.new", p);
	if (!make_dirs(p) || !(f = fopen(tmp, "w"))) return false;
	for (int i = 0; i < n; i++)
		if ((l[i].seen ? fprintf(f, "%ld,%ld\t%s\n", l[i].day, l[i].seen, l[i].path) : fprintf(f, "%ld\t%s\n", l[i].day, l[i].path)) < 0) ok = false;
	if (fflush(f) != 0 || fsync(fileno(f)) != 0) ok = false;
	if (fclose(f) != 0) ok = false;
	if (ok && rename(tmp, p) != 0) ok = false;
	if (!ok) unlink(tmp);
	/* Its name on the card too, before a file moves on its word */
	if (ok) dir_sync(p);
	return ok;
}

/* The list without `path`'s line (every line of it), written */
static bool del_drop(const char *card, const char *path)
{
	del_line *l;
	int n = del_read(card, &l), k = 0;
	bool ok;

	if (n < 0) return false;
	for (int i = 0; i < n; i++)
		if (strcmp(l[i].path, path)) l[k++] = l[i];
	ok = del_write(card, l, k);
	free(l);
	return ok;
}

/* The folders a file left empty in .album/deleted, taken away up to it */
static void del_tidy(const char *card, const char *rel)
{
	char p[1536], top[1536];

	del_file_path(card, rel, p, sizeof p);
	snprintf(top, sizeof top, "%s/%s", card, ALB_DELETED_DIR);
	for (;;) {
		char *s = strrchr(p, '/');

		if (!s) return;
		*s = 0;
		if (strlen(p) <= strlen(top) || rmdir(p) != 0) return;
	}
}

/* Where a number goes in a name of Album's: after the game, before a
 * screenshot's time or OpenBOR's own number, so it is still a name Album
 * takes; at the end of any other picture's */
static const char *number_at(const char *rel)
{
	const char *base = strrchr(rel, '/'), *dot = strrchr(rel, '.');

	base = base ? base + 1 : rel;
	if (shot_parse(base, NULL, 0, NULL)) return dot - strlen(" 2026-01-01 00.00.00");
	if (shot_parse_openbor(base, NULL, 0, NULL)) return rel + strlen(rel) - SHOT_OPENBOR_TAIL_LEN;
	return dot;
}

/* A file of `rel` already in .album/deleted, out of the way of another: as
 * "<name> (2).png" or the next free number, there and in the list. The new
 * line is written before the file is renamed, the old one kept until the
 * next write drops it, so a power cut leaves the file with a line. */
static bool del_aside(const char *card, const char *rel)
{
	char from[1536], to[1536], back[1536], name[sizeof ((del_line *)0)->path];
	const char *dot = number_at(rel);
	del_line *l, *g;
	int n, at = -1, k;
	bool ok;

	for (k = 2; k < 1000; k++) {
		if (snprintf(name, sizeof name, "%.*s (%d)%s", (int)(dot - rel), rel, k, dot) >= (int)sizeof name) return false;
		del_file_path(card, name, to, sizeof to);
		snprintf(back, sizeof back, "%s/%s", card, name);
		if (access(to, F_OK) != 0 && access(back, F_OK) != 0) break;
	}
	if (k == 1000 || (n = del_read(card, &l)) < 0) return false;
	for (int i = 0; i < n; i++)
		if (!strcmp(l[i].path, rel)) at = i;
	if (!(g = realloc(l, (size_t)(n + 1) * sizeof *g))) { free(l); return false; }
	l = g;
	/* One with no line (its list was lost) has its days from now: day 0 is
	 * no right clock's, and alb_purge dates it again */
	l[n].day = at >= 0 ? l[at].day : 0;
	l[n].seen = 0;
	snprintf(l[n].path, sizeof l[n].path, "%s", name);
	/* At the old one's place in the order */
	if (at >= 0) {
		del_line x = l[n];

		memmove(&l[at + 2], &l[at + 1], (size_t)(n - at - 1) * sizeof *l);
		l[at + 1] = x;
	}
	del_file_path(card, rel, from, sizeof from);
	ok = del_write(card, l, n + 1) && rename(from, to) == 0;
	free(l);
	return ok;
}

bool alb_delete(db *lib, const char *card, const alb_item *it, long today)
{
	char from[1536], to[1536];
	del_line *l;
	int n;

	if (!del_path_ok(it->path)) return false;
	snprintf(from, sizeof from, "%s/%s", card, it->path);
	del_file_path(card, it->path, to, sizeof to);
	if (access(from, F_OK) != 0) return false;
	if (access(to, F_OK) == 0 && !del_aside(card, it->path)) return false;
	/* Its line first: del_read keeps only lines whose file is there, so it
	 * is written by hand here, after the lines that are good */
	if ((n = del_read(card, &l)) < 0) return false;
	{
		del_line *g = realloc(l, (size_t)(n + 1) * sizeof *g);
		bool ok;

		if (!g) { free(l); return false; }
		l = g;
		l[n].day = today;
		l[n].seen = 0;
		snprintf(l[n].path, sizeof l[n].path, "%s", it->path);
		ok = del_write(card, l, n + 1) && make_dirs(to) && rename(from, to) == 0;
		if (!ok) {
			/* The card would not have it: the list as it was */
			del_write(card, l, n);
			free(l);
			del_tidy(card, it->path);
			return false;
		}
		free(l);
	}
	if (lib) {
		alb_item k = *it;

		alb_fav_set(lib, &k, false);
	}
	return true;
}

bool alb_restore(const char *card, const alb_item *it)
{
	char from[1536], to[1536];

	if (!del_path_ok(it->path)) return false;
	del_file_path(card, it->path, from, sizeof from);
	snprintf(to, sizeof to, "%s/%s", card, it->path);
	if (access(to, F_OK) == 0 || !make_dirs(to) || rename(from, to) != 0) return false;
	del_tidy(card, it->path);
	del_drop(card, it->path);
	return true;
}

bool alb_forever(const char *card, const alb_item *it)
{
	char p[1536];

	if (!del_path_ok(it->path)) return false;
	del_file_path(card, it->path, p, sizeof p);
	if (unlink(p) != 0) return false;
	del_tidy(card, it->path);
	del_drop(card, it->path);
	return true;
}

int alb_deleted(const char *card, long today, alb_item **out)
{
	char p[1536], game[256];
	del_line *l;
	alb_item *it;
	int n = del_read(card, &l);

	*out = NULL;
	if (n <= 0) return n;
	if (!(it = calloc((size_t)n, sizeof *it))) { free(l); return -1; }
	/* The one deleted last first: the list's order, turned round */
	for (int i = 0; i < n; i++) {
		const del_line *d = &l[n - 1 - i];
		long age = today - d->day, when = 0;
		alb_item *x = &it[i];

		snprintf(x->path, sizeof x->path, "%s", d->path);
		x->owner = -1;
		x->days = (short)(age <= 0 ? ALB_KEEP_DAYS : age >= ALB_KEEP_DAYS ? 1 : ALB_KEEP_DAYS - age);
		if (shot_parse(alb_base(x), game, sizeof game, &when) || shot_parse_openbor(alb_base(x), game, sizeof game, NULL)) {
			x->kind = ALB_SHOT;
			x->glen = (unsigned short)strlen(game);
			if (vidstill_named(x->path)) {
				x->kind = ALB_VIDEO;
				del_file_path(card, d->path, p, sizeof p);
				video_facts(p, x);
			}
		} else {
			x->kind = ALB_PIC;
		}
		if (!when) {
			del_file_path(card, d->path, p, sizeof p);
			when = file_when(p);
		}
		x->when = when < 0 ? 0 : when;
	}
	free(l);
	*out = it;
	return n;
}

int alb_purge(const char *card, long today, bool clock_ok)
{
	char p[1536];
	del_line *l;
	int n, k = 0, gone = 0;
	const long set = shot_secs(2026, 1, 1, 0, 0, 0) / 86400;
	bool dated = false;

	if (!clock_ok || (n = del_read(card, &l)) <= 0) return 0;
	for (int i = 0; i < n; i++) {
		long age, seen = 0;

		/* A day no right clock wrote: its 30 days start now */
		if (l[i].day < set) {
			l[i].day = today;
			dated = true;
		}
		age = today - l[i].day;
		/* On its last day, or of a day still to come: said today, and
		 * believed on another day that says it too */
		if (age < 0 || age >= ALB_KEEP_DAYS - 1) seen = l[i].seen && l[i].seen <= today ? l[i].seen : today;
		if (age < 0 && seen < today) {
			l[i].day = today;
			seen = 0;
		}
		if (seen != l[i].seen) {
			l[i].seen = seen;
			dated = true;
		}
		if (age < ALB_KEEP_DAYS || seen == today) { l[k++] = l[i]; continue; }
		del_file_path(card, l[i].path, p, sizeof p);
		if (unlink(p) != 0) { l[k++] = l[i]; continue; }
		del_tidy(card, l[i].path);
		gone++;
	}
	if (gone || dated) del_write(card, l, k);
	free(l);
	return gone;
}
