/* SPDX-License-Identifier: GPL-3.0-only */
/* The player's Immich server. See src/immichd.h. */
#include "immichd.h"

#include "db.h"
#include "immichcache.h"
#include "immichfind.h"
#include "immichpics.h"
#include "immichup.h"
#include "library.h"
#include "platform.h"
#include "shotname.h"

#include <arpa/inet.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define SYSTEMS 128
/* The files asked about together, put into the album together and written
 * into the list together */
#define GROUP 16
/* The files refused one after another that end a run: a full server refuses
 * every one, and each is sent whole before it says so */
#define REFUSED_ROW 3
/* A small reply, and a list of albums */
#define SMALL_MAX  (64L * 1024)
#define ALBUMS_MAX (4L * 1024 * 1024)
#define ALBUMS_N   1024
#define ASK_S 30
/* What ends a sign-in is never cut short, so it is not waited for long */
#define END_S 8

/* Where a file's words wait for curl: /tmp, RAM on the device. A check has a
 * folder of its own, to see every one go. */
#ifndef IMMICHD_TMP
#define IMMICHD_TMP "/tmp"
#endif

#define K(name) IMMICHD_KEY_PREFIX name

static struct {
	/* The account, as the settings keep it */
	bool on;
	immichd_account acc;
	char keyid[IMM_ID_MAX], name[IMM_NAME_MAX], album[IMM_ID_MAX];
	bool backup, refused;
	immichd_show show;
	char (*chosen)[IMM_ID_MAX];
	int nchosen;
	/* The launcher's facts */
	char self[64];
	char folder[SYSTEMS][64], sysname[SYSTEMS][64];
	int nsys;
	immichd_facts f;
	bool in_game, ending;
	/* The backup */
	pthread_t th;
	bool th_on, due, again, take;
	bool running, closing;      /* a run is under way; the account is going, and none may begin */
	immup_list *list;
	immichd_state st;
	int done, total;
	uint64_t *no;               /* files a server would not have, by a hash of their path, till Back Up Now */
	int nno;
	bool changed;               /* something the frame shows is new */
	/* A job of the player's */
	pthread_t job_th;
	bool job_on;
	immichd_job job;
	/* What a sign-in made, before it is kept */
	immichd_account got;
	char got_keyid[IMM_ID_MAX], got_name[IMM_NAME_MAX], got_version[24];
	long photos;
	int to_send;                /* the card's files it does not have */
	imm_album *albums;
	int nalbums;                /* -1: not read */
	/* The search */
	pthread_t find_th;
	bool find_on, finding;
	unsigned found[IMMF_MAX];
	int nfound, find_port;
	bool shot;
} g = { .nalbums = -1, .show = IMMICHD_NONE };

static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
#define LOCK() pthread_mutex_lock(&mu)
#define UNLOCK() pthread_mutex_unlock(&mu)

static void got_delete(void);

/* Asked by a request ten times a second, from any thread */
static atomic_bool g_halt, g_cut, g_find_stop;
/* The network the handheld is on is not the account's (immichd_away) */
static atomic_bool g_away;
/* Each job has a number, and one is told to stop by its own: the next begins
 * at once, on a thread that waits for the one before it, so the frame never
 * waits for a server */
static atomic_uint g_job_no, g_job_stop_no;
static _Thread_local unsigned my_job;
/* When the launcher began to end, in ms; 0 for not */
static atomic_long g_end_at;

/* `g_cut`: this run ends (Back Up Screenshots off, the account gone) */
static bool halted(void *ctx)
{
	(void)ctx;
	return atomic_load(&g_halt) || atomic_load(&g_cut) || atomic_load(&g_away);
}

static bool job_stopped(void *ctx)
{
	(void)ctx;
	return atomic_load(&g_halt) || atomic_load(&g_job_stop_no) >= my_job;
}

/* For what a job must not leave half done (a key it had made): nothing stops
 * it but the launcher's end, and that waits this long for it */
#define END_GRACE_MS 2500
static long mono_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static bool end_stopped(void *ctx)
{
	const long at = atomic_load(&g_end_at);

	(void)ctx;
	return at && mono_ms() - at > END_GRACE_MS;
}

static bool find_stopped(void *ctx)
{
	(void)ctx;
	return atomic_load(&g_halt) || atomic_load(&g_find_stop);
}

bool immichd_halted(void) { return atomic_load(&g_halt); }

static void halt_set(void)
{
	atomic_store(&g_halt, g.in_game || g.ending);
}

static void wipe(void *p, size_t n)
{
	volatile char *v = p;

	while (n--) *v++ = 0;
}

/* ---- the settings ------------------------------------------------------- */

static void account_load(void)
{
	char v[32], show[16], *list;
	size_t cap = (size_t)IMMICHD_CHOSEN * IMM_ID_MAX + 1;

	db_get_str(db_dev(), K("url"), g.acc.url, sizeof g.acc.url, "");
	db_get_str(db_dev(), K("key"), g.acc.key, sizeof g.acc.key, "");
	if (!g.acc.url[0] || !g.acc.key[0]) return;
	db_get_str(db_dev(), K("user"), g.acc.user, sizeof g.acc.user, "");
	db_get_str(db_dev(), K("version"), v, sizeof v, "2.0.0");
	if (!imm_uuid(g.acc.user) || !imm_version_parse(v, &g.acc.v)) return;
	db_get_str(db_dev(), K("keyid"), g.keyid, sizeof g.keyid, "");
	db_get_str(db_dev(), K("name"), g.name, sizeof g.name, "");
	db_get_str(db_dev(), K("album"), g.album, sizeof g.album, "");
	db_get_str(db_dev(), K("wifi"), g.acc.wifi, sizeof g.acc.wifi, "");
	g.backup = db_get_int(db_dev(), K("backup"), 1) != 0;
	g.refused = db_get_int(db_dev(), K("again"), 0) != 0;
	/* Nothing shows unless the player said so: a value of no kind is None */
	db_get_str(db_dev(), K("show"), show, sizeof show, "none");
	g.show = !strcmp(show, "all") ? IMMICHD_ALL : !strcmp(show, "some") ? IMMICHD_SOME : IMMICHD_NONE;
	free(g.chosen);
	g.nchosen = 0;
	if ((g.chosen = malloc((size_t)IMMICHD_CHOSEN * sizeof *g.chosen)) && (list = malloc(cap))) {
		db_get_str(db_dev(), K("albums"), list, cap, "");
		for (char *s = strtok(list, ","); s && g.nchosen < IMMICHD_CHOSEN; s = strtok(NULL, ","))
			if (imm_uuid(s)) snprintf(g.chosen[g.nchosen++], sizeof *g.chosen, "%s", s);
		free(list);
	}
	g.on = true;
}

static void show_save(void)
{
	static const char *const WORD[] = { "all", "some", "none" };
	size_t cap = (size_t)g.nchosen * IMM_ID_MAX + 1, at = 0;
	char *list = malloc(cap);

	db_set_str(db_dev(), K("show"), WORD[g.show]);
	if (!list) return;
	*list = '\0';
	for (int i = 0; i < g.nchosen; i++) at += (size_t)snprintf(list + at, cap - at, "%s%s", i ? "," : "", g.chosen[i]);
	db_set_str(db_dev(), K("albums"), list);
	free(list);
}

static void show_put(immichd_show s, const char (*album)[IMM_ID_MAX], int n)
{
	g.show = s;
	if (s == IMMICHD_SOME) {
		if (!g.chosen) g.chosen = malloc((size_t)IMMICHD_CHOSEN * sizeof *g.chosen);
		g.nchosen = 0;
		for (int i = 0; g.chosen && i < n && i < IMMICHD_CHOSEN; i++) snprintf(g.chosen[g.nchosen++], sizeof *g.chosen, "%s", album[i]);
	}
	show_save();
}

static void account_drop(void)
{
	static const char *const KEYS[] = { K("url"), K("key"), K("keyid"), K("user"), K("name"), K("version"), K("album"),
	                                    K("backup"), K("again"), K("show"), K("albums"), K("wifi") };

	for (size_t i = 0; i < sizeof KEYS / sizeof *KEYS; i++) db_del(db_dev(), KEYS[i]);
	g.on = g.refused = false;
	wipe(&g.acc, sizeof g.acc);
	g.keyid[0] = g.name[0] = g.album[0] = '\0';
	g.nchosen = 0;
	g.show = IMMICHD_NONE;
	immup_free(g.list);
	g.list = NULL;
	g.st = IMMICHD_OFF;
	g.changed = true;
	atomic_store(&g_away, false);
}

/* ---- a request ----------------------------------------------------------- */

static bool ask(const char *url, const char *head, net_method m, const char *path, const char *json, long max, int secs,
                bool (*stop)(void *), void *ctx, net_reply *out)
{
	char full[IMM_URL_MAX + 256];
	net_req q = { .method = m, .url = full, .header = { head, "Accept: application/json" }, .json = json,
	              .timeout_s = secs, .max = max, .stop = stop, .ctx = ctx };

	/* Not begun at all, where it would be stopped */
	if (stop && stop(ctx)) {
		memset(out, 0, sizeof *out);
		out->exit = -1;
		out->stopped = true;
		return false;
	}
	snprintf(full, sizeof full, "%s/api%s", url, path);
	return net_request(&q, out);
}

bool immichd_ask(const immichd_account *a, net_method m, const char *path, const char *json, long max,
                 bool (*stop)(void *), void *ctx, net_reply *out)
{
	char head[IMM_KEY_MAX + 16];
	bool ok;

	snprintf(head, sizeof head, "x-api-key: %s", a->key);
	ok = ask(a->url, head, m, path, json, max, ASK_S, stop, ctx, out);
	wipe(head, sizeof head);
	return ok;
}

bool immichd_there(immichd_account *a, bool (*stop)(void *), void *ctx)
{
	imm_version v;
	net_reply r;
	bool ok;

	ok = ask(a->url, NULL, NET_GET, "/server/version", NULL, SMALL_MAX, 15, stop, ctx, &r) && r.body &&
	     imm_version_read(r.body, r.len, &v) && imm_version_ok(&v);
	free(r.body);
	if (!ok) return false;
	if (memcmp(&v, &a->v, sizeof v)) {
		char t[24];

		a->v = v;
		imm_version_text(&v, t, sizeof t);
		LOCK();
		if (g.on && !strcmp(g.acc.url, a->url)) {
			g.acc.v = v;
			db_set_str(db_dev(), K("version"), t);
		}
		UNLOCK();
	}
	return true;
}

static bool away_locked(void)
{
	return imm_url_plain(g.acc.url) && (!g.acc.wifi[0] || strcmp(g.acc.wifi, g.f.wifi));
}

/* What a job outside the backup asks with, `ctx` the immichd_account it is
 * for, kept yet or not: a server with no lock hears no more of it once the
 * handheld is on another network than the one it was begun or signed in on.
 * A sign-in may be on one with no name; a kept account's home is never that
 * (away_locked), which is asked before this. */
static bool moved(void *ctx)
{
	const immichd_account *a = ctx;
	bool m;

	if (!imm_url_plain(a->url)) return false;
	LOCK();
	m = strcmp(a->wifi, g.f.wifi) != 0;
	UNLOCK();
	return m;
}

static bool job_cut(void *ctx) { return job_stopped(NULL) || moved(ctx); }
static bool end_cut(void *ctx) { return end_stopped(NULL) || moved(ctx); }

/* After either of the two changed */
static void away_set(void)
{
	atomic_store(&g_away, g.on && away_locked());
}

/* A way to the server now, that its key may go */
static bool way_locked(void)
{
	return g.f.network && !(g.on && away_locked());
}

bool immichd_account_now(immichd_account *a)
{
	bool on;

	LOCK();
	on = g.on && !g.refused && !away_locked();
	if (on) *a = g.acc;
	UNLOCK();
	return on;
}

void immichd_refused(void)
{
	LOCK();
	if (g.on && !g.refused) {
		g.refused = true;
		db_set_int(db_dev(), K("again"), 1);
		fprintf(stderr, "immich: the server does not know this handheld's key any more\n");
		g.changed = true;
	}
	UNLOCK();
}

bool immichd_network(void)
{
	bool n;

	LOCK();
	n = way_locked();
	UNLOCK();
	return n;
}

bool immichd_away(void)
{
	bool w;

	LOCK();
	w = g.on && g.f.network && away_locked();
	UNLOCK();
	return w;
}

void immichd_home(char *out, size_t n)
{
	LOCK();
	snprintf(out, n, "%s", g.acc.wifi);
	UNLOCK();
}

void immichd_cache_dir(char *out, size_t n)
{
	snprintf(out, n, "%s/album/immich", P_USERDATA);
}

/* ---- the backup ----------------------------------------------------------- */

static uint64_t path_hash(const char *s)
{
	uint64_t h = 14695981039346656037ull;

	for (; *s; s++) h = (h ^ (unsigned char)*s) * 1099511628211ull;
	return h;
}

static bool not_taken(const char *path)
{
	uint64_t h = path_hash(path);

	for (int i = 0; i < g.nno; i++)
		if (g.no[i] == h) return true;
	return false;
}

static void not_taken_add(const char *path)
{
	uint64_t *n = realloc(g.no, (size_t)(g.nno + 1) * sizeof *n);

	if (!n) return;
	g.no = n;
	g.no[g.nno++] = path_hash(path);
}

static void say(immichd_state st, int done, int total)
{
	LOCK();
	if (g.st != st || g.done != done || g.total != total) g.changed = true;
	g.st = st;
	g.done = done;
	g.total = total;
	UNLOCK();
}

/* "Super Metroid · Super Nintendo", what is said beside a file in Immich */
static void about(const char *path, char *out, size_t n)
{
	char folder[64], part[256], title[256];
	const char *sys = NULL;

	immup_takes(path, part, sizeof part, NULL);
	immup_folder(path, folder, sizeof folder);
	LOCK();
	for (int i = 0; i < g.nsys && !sys; i++)
		if (!strcmp(g.folder[i], folder[0] ? folder : "OpenBOR")) sys = g.sysname[i];
	UNLOCK();
	if (!strcmp(folder, SHOT_LAUNCHER_DIR)) {
		snprintf(out, n, "%s", SHOT_LAUNCHER_DIR);
		return;
	}
	lib_title(part, title, sizeof title);
	snprintf(out, n, "%s \xc2\xb7 %s", title, sys ? sys : folder[0] ? folder : "OpenBOR");
}

/* A wall clock's seconds since 1970, and its zone's minutes then */
static long long unix_of(long when, int *off_min)
{
	int y, mo, d, h, mi, s;
	struct tm tm;
	time_t t;

	memset(&tm, 0, sizeof tm);
	shot_parts(when, &y, &mo, &d, &h, &mi, &s);
	tm.tm_year = y - 1900;
	tm.tm_mon = mo - 1;
	tm.tm_mday = d;
	tm.tm_hour = h;
	tm.tm_min = mi;
	tm.tm_sec = s;
	tm.tm_isdst = -1;
	t = mktime(&tm);
	localtime_r(&t, &tm);
	*off_min = (int)(tm.tm_gmtoff / 60);
	return (long long)t;
}

/* The words beside a file, in a file of their own for curl to send */
static bool sidecar(const char *path, long when, int off_min, char *out, size_t n)
{
	static atomic_uint seq;
	char words[600], xmp[2048];
	bool ok;
	FILE *f;

	about(path, words, sizeof words);
	if (!imm_sidecar(words, when, off_min, xmp, sizeof xmp)) return false;
	snprintf(out, n, "%s/zyperos-immich-%ld-%u.xmp", IMMICHD_TMP, (long)getpid(), (unsigned)atomic_fetch_add(&seq, 1));
	unlink(out);
	if (!(f = fopen(out, "wx"))) return false;
	ok = fputs(xmp, f) >= 0;
	return fclose(f) == 0 && ok;
}

/* One file sent. 1 and its id; 0, the server would not have it; -1, no
 * answer, or told to stop; -2, the key is no key any more. */
static int send_one(const immichd_account *a, const immup_file *f, char *id)
{
	char path[1536], xmp[128], made[40], url[IMM_URL_MAX + 32], head[IMM_KEY_MAX + 16], sum[64];
	const char *name = strrchr(f->path, '/') + 1, *dot = strrchr(name, '.');
	bool video = !strcasecmp(dot, ".mp4"), words;
	int n = 0, out = 0, off;
	net_part part[8];
	net_reply r;
	net_req q;

	snprintf(path, sizeof path, "%s/%s", P_CARD, f->path);
	imm_utc(unix_of(f->when, &off), made, sizeof made);
	/* The words first: a server names a form's files by its `filename`
	 * where it has read one, so there is none, and each file says its own */
	if ((words = sidecar(f->path, f->when, off, xmp, sizeof xmp)))
		part[n++] = (net_part){ .name = "sidecarData", .file = xmp, .as = "about.xmp", .type = "application/xml" };
	if (a->v.major < 3) {
		part[n++] = (net_part){ .name = "deviceAssetId", .value = f->path };
		part[n++] = (net_part){ .name = "deviceId", .value = "ZyperOS" };
	}
	part[n++] = (net_part){ .name = "fileCreatedAt", .value = made };
	part[n++] = (net_part){ .name = "fileModifiedAt", .value = made };
	part[n++] = (net_part){ .name = "assetData", .file = path, .as = name, .type = video ? "video/mp4" : "image/png" };
	snprintf(url, sizeof url, "%s/api/assets", a->url);
	snprintf(head, sizeof head, "x-api-key: %s", a->key);
	snprintf(sum, sizeof sum, "x-immich-checksum: %s", f->sha);
	q = (net_req){ .method = NET_POST, .url = url, .header = { head, "Accept: application/json", sum }, .part = part,
	               .nparts = n, .max = SMALL_MAX, .stop = halted };
	net_request(&q, &r);
	wipe(head, sizeof head);
	if (words) unlink(xmp);
	if (r.body && imm_upload_read(r.body, r.len, id, IMM_ID_MAX)) out = 1;
	else if (r.http == 401 || r.http == 403) out = -2;
	/* Nothing answered, or something before the server that says it is not
	 * there or has too much to do: nothing about this file */
	else if (!r.http || r.http == 429 || (r.http >= 502 && r.http <= 504) || (r.http >= 300 && r.http < 400)) out = -1;
	free(r.body);
	return out;
}

/* The album, found by its name or made. "" when the server would not. */
static int album_id(const immichd_account *a, char *id)
{
	imm_album *all = malloc((size_t)ALBUMS_N * sizeof *all);
	char body[128];
	net_reply r = { 0 };
	int n = -1;

	*id = '\0';
	if (all && immichd_ask(a, NET_GET, "/albums", NULL, ALBUMS_MAX, halted, NULL, &r) && r.body) n = imm_albums_read(r.body, r.len, all, ALBUMS_N);
	free(r.body);
	for (int i = 0; i < n && !*id; i++)
		if (!strcmp(all[i].name, IMMICHD_ALBUM)) snprintf(id, IMM_ID_MAX, "%s", all[i].id);
	free(all);
	if (n < 0) return -1;
	if (!*id) {
		imm_album_body(IMMICHD_ALBUM, body, sizeof body);
		if (immichd_ask(a, NET_POST, "/albums", body, SMALL_MAX, halted, NULL, &r) && r.body) imm_album_read(r.body, r.len, id, IMM_ID_MAX);
		free(r.body);
	}
	if (!*id) return -1;
	LOCK();
	snprintf(g.album, sizeof g.album, "%s", id);
	db_set_str(db_dev(), K("album"), id);
	UNLOCK();
	return 0;
}

/* These pictures into the album. One that is there already is there. */
static bool into_album(const immichd_account *a, const char (*id)[IMM_ID_MAX], int n)
{
	char album[IMM_ID_MAX], body[GROUP * 40 + 32], path[96];
	bool known;

	if (!n) return true;
	LOCK();
	snprintf(album, sizeof album, "%s", g.album);
	UNLOCK();
	known = album[0] != '\0';
	if (!imm_ids_body(id, n, body, sizeof body)) return false;
	/* The one it was last put in, or, where that is gone, the one there is */
	for (int k = 0; k < 2; k++) {
		net_reply r;
		int http;

		if (!known && album_id(a, album) != 0) return false;
		snprintf(path, sizeof path, "/albums/%.36s/assets", album);
		immichd_ask(a, NET_PUT, path, body, SMALL_MAX * 4, halted, NULL, &r);
		http = r.http;
		free(r.body);
		if (http >= 200 && http <= 299) return true;
		if (!known || (http != 400 && http != 404)) return false;
		known = false;
	}
	return false;
}

/* A run's end, said */
typedef enum { RUN_ALL, RUN_STOPPED, RUN_NO_SERVER, RUN_SIGN_IN, RUN_CARD } run_end;

/* The files that wait, sent: how many went, and how many still wait */
static run_end send_all(const immichd_account *a, immup_file *f, int n, int *left, int *sent)
{
	int row = 0, done = 0;

	*left = n;
	*sent = 0;
	for (int at = 0; at < n; at += GROUP) {
		int m = n - at < GROUP ? n - at : GROUP, nid = 0, nline = 0, nask = 0;
		char has[GROUP][IMM_ID_MAX], ids[GROUP][IMM_ID_MAX], sha[GROUP][41], body[GROUP * 80 + 32];
		immup_file line[GROUP];
		int who[GROUP];
		run_end end = RUN_ALL;
		net_reply r;

		for (int i = 0; i < m; i++) {
			immup_file *x = &f[at + i];
			char path[1536];
			bool same;

			snprintf(path, sizeof path, "%s/%s", P_CARD, x->path);
			x->sha[0] = '\0';
			if (!immup_sha(path, x->sha, halted, NULL)) {
				/* Deleted since it was listed, or not to be read */
				if (halted(NULL)) return RUN_STOPPED;
				x->sha[0] = '\0';
				(*left)--;
				if (access(path, F_OK) == 0) {
					LOCK();
					not_taken_add(x->path);
					UNLOCK();
				}
				continue;
			}
			LOCK();
			same = immup_has_sha(g.list, x->sha);
			UNLOCK();
			/* The same picture under another name (a renamed game's):
			 * there already */
			if (same) {
				line[nline++] = *x;
				LOCK();
				immup_note(g.list, x);
				UNLOCK();
				(*left)--;
			} else {
				who[nask] = i;
				memcpy(sha[nask++], x->sha, 41);
			}
		}
		if (nask) {
			imm_check_body(sha, nask, body, sizeof body);
			immichd_ask(a, NET_POST, "/assets/bulk-upload-check", body, SMALL_MAX, halted, NULL, &r);
			if (!r.body || !imm_check_read(r.body, r.len, nask, has)) {
				int http = r.http;

				free(r.body);
				return halted(NULL) ? RUN_STOPPED : http == 401 || http == 403 ? RUN_SIGN_IN : RUN_NO_SERVER;
			}
			free(r.body);
		}
		for (int i = 0; i < nask && end == RUN_ALL; i++) {
			immup_file *x = &f[at + who[i]];
			int k = has[i][0] ? 1 : send_one(a, x, has[i]);

			if (k == 1) {
				memcpy(ids[nid++], has[i], IMM_ID_MAX);
				line[nline++] = *x;
				LOCK();
				immup_note(g.list, x);
				UNLOCK();
				row = 0;
				(*left)--;
				(*sent)++;
			} else if (k == 0) {
				LOCK();
				not_taken_add(x->path);
				UNLOCK();
				(*left)--;
				/* It refuses one after another: it is full, or takes
				 * nothing, and the rest would fare the same */
				if (++row == REFUSED_ROW) end = RUN_STOPPED;
			} else {
				end = halted(NULL) ? RUN_STOPPED : k == -2 ? RUN_SIGN_IN : RUN_NO_SERVER;
			}
			done++;
			if (end == RUN_ALL) say(IMMICHD_BUSY, done, n);
		}
		/* Their lines only once they are in the album: a run that ends
		 * before it finds them again by their SHA-1 */
		if (nid && !into_album(a, ids, nid)) return halted(NULL) ? RUN_STOPPED : RUN_NO_SERVER;
		if (!immup_add(P_CARD, line, nline)) return RUN_CARD;
		if (row == REFUSED_ROW) {
			LOCK();
			for (int i = at; i < n; i++)
				if (!immup_has(g.list, f[i].path) && !not_taken(f[i].path)) not_taken_add(f[i].path);
			UNLOCK();
			fprintf(stderr, "immich: the server refused %d files in a row, the rest are left\n", REFUSED_ROW);
			return RUN_ALL;
		}
		if (end != RUN_ALL) return end;
	}
	return RUN_ALL;
}

/* One look at the card, and a run where it can be */
static void run(void)
{
	immichd_account a;
	immup_file *f = NULL;
	immup_list *l;
	immup_whose whose;
	immichd_facts facts;
	int n, all, keep = 0, left, refused = 0, sent = 0;
	bool take, again, known, away;
	run_end end;

	LOCK();
	a = g.acc;
	take = g.take;
	again = g.again;
	g.take = g.again = false;
	if (again) g.nno = 0;
	UNLOCK();
	whose = immup_read(P_CARD, a.user, &l);
	if (!l) return;
	if (whose == IMMUP_OTHER && take) whose = IMMUP_NEW;
	if (whose == IMMUP_UNREAD || (whose == IMMUP_NEW && !immup_begin(P_CARD, a.user, a.url))) {
		immup_free(l);
		say(IMMICHD_CARD, 0, 0);
		return;
	}
	all = immup_waiting(P_CARD, l, &f);
	if (all < 0) {
		immup_free(l);
		say(IMMICHD_CARD, 0, 0);
		return;
	}
	LOCK();
	immup_free(g.list);
	/* Another account's card has no list here: nothing on it is ours to
	 * mark as waiting */
	g.list = whose == IMMUP_OTHER ? NULL : l;
	facts = g.f;
	away = away_locked();
	known = !g.refused;
	for (int i = 0; i < all; i++) {
		if (not_taken(f[i].path)) refused++;
		else f[keep++] = f[i];
	}
	g.changed = true;
	UNLOCK();
	n = keep;
	if (whose == IMMUP_OTHER) {
		immup_free(l);
		free(f);
		say(IMMICHD_OTHER_CARD, 0, all);
		return;
	}
	if (!known) say(IMMICHD_SIGN_IN, 0, n);
	else if (n <= 0) say(refused ? IMMICHD_NOT_TAKEN : IMMICHD_DONE, 0, refused);
	else if (!facts.network) say(IMMICHD_NO_NETWORK, 0, n);
	else if (away) say(IMMICHD_AWAY, 0, n);
	else if (facts.battery >= 0 && facts.battery < IMMICHD_LOW && !facts.charging) say(IMMICHD_BATTERY, 0, n);
	else {
		say(IMMICHD_BUSY, 0, n);
		left = n;
		if (!immichd_there(&a, halted, NULL)) end = halted(NULL) ? RUN_STOPPED : RUN_NO_SERVER;
		else end = send_all(&a, f, n, &left, &sent);
		LOCK();
		/* Stopped for a game, or as it ends: what waits goes on after */
		if (end == RUN_STOPPED && !atomic_load(&g_cut)) g.due = true;
		refused = g.nno;
		UNLOCK();
		fprintf(stderr, "immich: %d of %d files backed up%s\n", sent, n,
		        end == RUN_STOPPED ? ", stopped" : end == RUN_NO_SERVER ? ", the server did not answer"
		        : end == RUN_SIGN_IN ? ", the key was refused" : end == RUN_CARD ? ", the card would not have the list" : "");
		if (end == RUN_SIGN_IN) immichd_refused();
		say(end == RUN_SIGN_IN ? IMMICHD_SIGN_IN : end == RUN_CARD ? IMMICHD_CARD : end == RUN_NO_SERVER ? IMMICHD_NO_SERVER
		    : end == RUN_STOPPED ? IMMICHD_BUSY : refused ? IMMICHD_NOT_TAKEN : IMMICHD_DONE,
		    0, end == RUN_ALL ? refused : left);
	}
	free(f);
}

static void *worker(void *arg)
{
	(void)arg;
	LOCK();
	while (!g.ending) {
		if (g.due && g.on && g.backup && !g.in_game) {
			g.due = false;
			g.running = true;
			UNLOCK();
			run();
			LOCK();
			g.running = false;
			pthread_cond_broadcast(&cv);
			continue;
		}
		pthread_cond_wait(&cv, &mu);
	}
	UNLOCK();
	return NULL;
}

/* The run there is, ended and waited for, and none begun until `closing` is
 * false again: the account is about to be another, or none. Under `mu`. */
static void run_close_locked(void)
{
	g.closing = true;
	g.due = false;
	atomic_store(&g_cut, true);
	while (g.running) pthread_cond_wait(&cv, &mu);
}

/* A look asked for, its thread at its first need. Under `mu`. */
static void look_locked(void)
{
	if (g.shot || !g.on || !g.backup || g.ending || g.closing) return;
	g.due = true;
	atomic_store(&g_cut, false);
	if (!g.th_on) {
		if (pthread_create(&g.th, NULL, worker, NULL) == 0) g.th_on = true;
		else fprintf(stderr, "immich: no thread for the backup\n");
	}
	pthread_cond_broadcast(&cv);
}

void immichd_look(void)
{
	LOCK();
	look_locked();
	UNLOCK();
}

void immichd_now(void)
{
	LOCK();
	g.again = true;
	look_locked();
	UNLOCK();
}

void immichd_take_card(void)
{
	LOCK();
	g.take = true;
	look_locked();
	UNLOCK();
}

bool immichd_backup(void)
{
	return g.on && g.backup;
}

void immichd_set_backup(bool on)
{
	LOCK();
	g.backup = on;
	db_set_int(db_dev(), K("backup"), on);
	if (on) {
		look_locked();
	} else {
		atomic_store(&g_cut, true);
		g.due = false;
		g.st = IMMICHD_OFF;
	}
	g.changed = true;
	UNLOCK();
}

immichd_state immichd_status(int *done, int *total)
{
	immichd_state s;

	LOCK();
	/* The key gone is said with the backup off too: the photos need it */
	s = !g.on ? IMMICHD_OFF : g.refused ? IMMICHD_SIGN_IN : !g.backup ? IMMICHD_OFF : g.st;
	/* Why it waits is as the network is now */
	if (s == IMMICHD_NO_SERVER || s == IMMICHD_NO_NETWORK || s == IMMICHD_AWAY) {
		if (!g.f.network) s = IMMICHD_NO_NETWORK;
		else if (!g.shot && away_locked()) s = IMMICHD_AWAY;
	}
	*done = g.done;
	*total = g.total;
	UNLOCK();
	return s;
}

immichd_at immichd_where(const char *path)
{
	immichd_at at = IMMICHD_AT_UNKNOWN;

	if (!g.on || !g.backup) return at;
	LOCK();
	if (g.list && immup_takes(path, NULL, 0, NULL)) at = immup_has(g.list, path) ? IMMICHD_AT_THERE : IMMICHD_AT_WAITS;
	UNLOCK();
	return at;
}

bool immichd_waits(const char *path)
{
	return immichd_where(path) == IMMICHD_AT_WAITS;
}

bool immichd_moving(int *pct)
{
	bool b;

	if (!g.on) return false;
	LOCK();
	b = g.backup && g.st == IMMICHD_BUSY;
	*pct = b && g.total > 0 ? g.done * 100 / g.total : 0;
	UNLOCK();
	return b;
}

/* ---- the launcher's side ---------------------------------------------------- */

void immichd_load(void)
{
	LOCK();
	account_load();
	/* What waits is known once the card is looked at: at the first network,
	 * or as Album opens */
	g.st = IMMICHD_DONE;
	UNLOCK();
}

void immichd_init(const char *self, const immichd_system *sys, int n)
{
	LOCK();
	snprintf(g.self, sizeof g.self, "%s", self && *self ? self : "handheld");
	g.nsys = 0;
	for (int i = 0; i < n && g.nsys < SYSTEMS; i++) {
		snprintf(g.folder[g.nsys], sizeof *g.folder, "%s", sys[i].folder);
		snprintf(g.sysname[g.nsys++], sizeof *g.sysname, "%s", sys[i].name);
	}
	g.f.battery = -1;
	UNLOCK();
}

/* Where the handheld is now. The account's own network again after another's
 * is news of what waits. */
static void facts_locked(const immichd_facts *f)
{
	const bool way = way_locked();

	g.f = *f;
	away_set();
	if (way == way_locked()) return;
	g.changed = true;
	if (!way) look_locked();
}

void immichd_wifi(const char *name)
{
	immichd_facts f;

	LOCK();
	f = g.f;
	snprintf(f.wifi, sizeof f.wifi, "%s", name);
	if (!g.shot && strcmp(f.wifi, g.f.wifi)) facts_locked(&f);
	UNLOCK();
}

bool immichd_tick(const immichd_facts *f, bool home)
{
	bool redraw, came;

	if (g.shot) return false;
	LOCK();
	/* On the shelf's own pass no game runs, however the last one ended; a
	 * menu over a paused game ticks too */
	if (home && g.in_game) {
		g.in_game = false;
		halt_set();
		look_locked();
	}
	/* A network is news of what waits */
	came = f->network && !g.f.network;
	/* A charger put in, or a battery over the line, where one waited for it */
	if (g.st == IMMICHD_BATTERY && (f->charging || f->battery >= IMMICHD_LOW)) came = true;
	facts_locked(f);
	if (came) look_locked();
	redraw = g.changed;
	g.changed = false;
	UNLOCK();
	return redraw;
}

void immichd_game_begin(void)
{
	LOCK();
	g.in_game = true;
	halt_set();
	UNLOCK();
}

void immichd_game_end(void)
{
	LOCK();
	if (g.in_game) {
		g.in_game = false;
		halt_set();
		/* A game can end somewhere else than it began: not known to be
		 * home before the next look at the Wi-Fi (immichd_tick) */
		g.f.wifi[0] = '\0';
		away_set();
		look_locked();
	}
	UNLOCK();
}

void immichd_quit(void)
{
	bool th, job, find;

	LOCK();
	atomic_store(&g_end_at, mono_ms());
	g.ending = true;
	halt_set();
	th = g.th_on;
	job = g.job_on;
	find = g.find_on;
	g.th_on = g.job_on = g.find_on = false;
	pthread_cond_broadcast(&cv);
	UNLOCK();
	if (th) pthread_join(g.th, NULL);
	if (job) pthread_join(g.job_th, NULL);
	if (find) pthread_join(g.find_th, NULL);
	/* A sign-in done and not kept as the launcher ends */
	got_delete();
}

/* ---- the account ------------------------------------------------------------ */

bool immichd_on(void) { return g.on; }

void immichd_name(char *out, size_t n)
{
	LOCK();
	snprintf(out, n, "%s", g.name);
	UNLOCK();
}

void immichd_url(char *out, size_t n)
{
	LOCK();
	snprintf(out, n, "%s", g.acc.url);
	UNLOCK();
}

void immichd_key_name(char *out, size_t n)
{
	snprintf(out, n, "ZyperOS, %s", g.self);
}

immichd_show immichd_shows(void)
{
	return g.on ? g.show : IMMICHD_NONE;
}

bool immichd_chosen(const char *album)
{
	bool in = false;

	LOCK();
	for (int i = 0; i < g.nchosen && !in; i++) in = !strcmp(g.chosen[i], album);
	UNLOCK();
	return in;
}

int immichd_nchosen(void) { return g.nchosen; }

void immichd_set_shows(immichd_show s, const char (*album)[IMM_ID_MAX], int n)
{
	LOCK();
	if (g.on) show_put(s, album, n);
	else g.show = s;
	g.changed = true;
	UNLOCK();
}

/* ---- the search ------------------------------------------------------------- */

static void *finder(void *arg)
{
	unsigned own[8], got[IMMF_MAX];
	int n = net_addresses(own, 8), port = IMM_PORT, k;

	(void)arg;
#ifdef ZYPEROS_DESK
	/* tools/immich-walk-check.py: this computer's own loopback, and the
	 * stand-in's port on it */
	if (getenv("ZYPEROS_DESK_IMMICH_PORT")) {
		own[0] = 0x7f000002u;
		n = 1;
		port = atoi(getenv("ZYPEROS_DESK_IMMICH_PORT"));
	}
#endif
	k = immf_look(own, n, port, got, IMMF_MAX, find_stopped, NULL);
	LOCK();
	for (int i = 0; i < k; i++) g.found[i] = got[i];
	g.nfound = k;
	g.find_port = port;
	g.finding = false;
	g.changed = true;
	UNLOCK();
	fprintf(stderr, "immich: %d servers on this network\n", k);
	return NULL;
}

static void find_end(void)
{
	pthread_t t;
	bool on;

	LOCK();
	on = g.find_on;
	t = g.find_th;
	g.find_on = false;
	UNLOCK();
	if (!on) return;
	atomic_store(&g_find_stop, true);
	pthread_join(t, NULL);
	atomic_store(&g_find_stop, false);
}

void immichd_find(void)
{
	if (g.shot) return;
	find_end();
	LOCK();
	g.nfound = 0;
	g.finding = g.find_on = pthread_create(&g.find_th, NULL, finder, NULL) == 0;
	UNLOCK();
}

int immichd_found(char (*url)[IMM_URL_MAX], int max, bool *looking)
{
	int n = 0;

	LOCK();
	*looking = g.finding;
	for (int i = 0; i < g.nfound && n < max; i++) {
		struct in_addr in = { .s_addr = htonl(g.found[i]) };
		char ip[INET_ADDRSTRLEN];

		inet_ntop(AF_INET, &in, ip, sizeof ip);
		snprintf(url[n++], IMM_URL_MAX, "http://%s:%d", ip, g.find_port);
	}
	UNLOCK();
	return n;
}

/* ---- the jobs ----------------------------------------------------------------- */

typedef struct {
	unsigned no;
	pthread_t before;          /* the job there was, waited for here */
	bool has_before;
	void (*fn)(void *);
	char url[IMM_URL_MAX], email[256], password[256];
	char wifi[IMMICHD_WIFI_MAX];
	char id[IMM_ID_MAX];
} job_arg;

/* A job that another took the place of says nothing */
static bool job_old_locked(void)
{
	return my_job && my_job != atomic_load(&g_job_no);
}

static void job_say(immichd_job j)
{
	LOCK();
	if (!job_old_locked()) {
		g.job = j;
		g.changed = true;
	}
	UNLOCK();
}

static void *job_thread(void *arg)
{
	job_arg *a = arg;

	my_job = a->no;
	if (a->has_before) pthread_join(a->before, NULL);
	a->fn(a);
	wipe(a, sizeof *a);
	free(a);
	return NULL;
}

static void job_start(job_arg *a)
{
	pthread_t t;

	if (!a) { job_say(IMMICHD_J_REFUSED); return; }
	LOCK();
	atomic_store(&g_job_stop_no, atomic_load(&g_job_no));
	a->no = atomic_fetch_add(&g_job_no, 1) + 1;
	a->before = g.job_th;
	a->has_before = g.job_on;
	g.job = IMMICHD_J_WORKING;
	if (pthread_create(&t, NULL, job_thread, a) == 0) {
		g.job_th = t;
		g.job_on = true;
	} else {
		g.job = IMMICHD_J_REFUSED;
		wipe(a, sizeof *a);
		free(a);
	}
	UNLOCK();
}

immichd_job immichd_job_now(void)
{
	immichd_job j;

	LOCK();
	j = g.job;
	UNLOCK();
	return j;
}

void immichd_job_stop(void)
{
	LOCK();
	atomic_store(&g_job_stop_no, atomic_load(&g_job_no));
	UNLOCK();
}

/* Why a request with no answer had none */
static immichd_job silence(const net_reply *r)
{
	if (r->stopped) return IMMICHD_J_STOPPED;
	/* curl's words for a certificate it will not take, and for a lock the
	 * two could not agree on */
	return r->exit == 60 || r->exit == 51 || r->exit == 35 || r->exit == 58 || r->exit == 83 ? IMMICHD_J_BAD_LOCK : IMMICHD_J_NO_ANSWER;
}

/* The account's albums, with whichever credential `head` is */
static void albums_read(immichd_account *a, const char *head)
{
	imm_album *all = malloc((size_t)ALBUMS_N * sizeof *all);
	net_reply r = { 0 };
	int n = -1;

	if (all && ask(a->url, head, NET_GET, "/albums", NULL, ALBUMS_MAX, ASK_S, job_cut, a, &r) && r.body) n = imm_albums_read(r.body, r.len, all, ALBUMS_N);
	free(r.body);
	LOCK();
	free(g.albums);
	g.albums = n >= 0 ? all : NULL;
	g.nalbums = n;
	UNLOCK();
	if (n < 0) free(all);
}

/* A key on its server that this handheld does not have: said by its name,
 * which is what the player can look for there, and never by itself */
static void key_left(void)
{
	char name[96];

	immichd_key_name(name, sizeof name);
	fprintf(stderr, "immich: a key named \"%s\" is still on the server, which did not answer\n", name);
}

/* A key was asked for and no answer to it came: the server can have made it
 * all the same. The session can see the account's keys, so those with this
 * handheld's name go, but for the one it has. */
static void keys_lost(immichd_account *a, const char *head, const char *name)
{
	char id[8][IMM_ID_MAX], own[IMM_ID_MAX], path[80];
	net_reply r;
	int n = -1;

	ask(a->url, head, NET_GET, "/api-keys", NULL, SMALL_MAX * 4, END_S, end_cut, a, &r);
	if (r.body) n = imm_keys_read(r.body, r.len, name, id, 8);
	free(r.body);
	LOCK();
	snprintf(own, sizeof own, "%s", g.on ? g.keyid : "");
	UNLOCK();
	for (int i = 0; i < n; i++) {
		if (!strcmp(id[i], own)) continue;
		snprintf(path, sizeof path, "/api-keys/%.36s", id[i]);
		ask(a->url, head, NET_DELETE, path, NULL, SMALL_MAX, END_S, end_cut, a, &r);
		if (!r.http) n = -1;
		free(r.body);
	}
	if (n < 0) key_left();
}

/* How many files of the card `user` does not have, by the list the backup
 * goes by; a card with no list, or another account's, has them all to go */
static int card_waits(const char *user)
{
	immup_list *l = NULL;
	immup_file *f = NULL;
	int n;

	immup_read(P_CARD, user, &l);
	n = immup_waiting(P_CARD, l, &f);
	free(f);
	immup_free(l);
	return n > 0 ? n : 0;
}

/* The sign-in itself, from the server's version on. What it made is in `g`
 * when it is DONE, and nowhere when it is not. */
static immichd_job sign_in(job_arg *a)
{
	immichd_job end = IMMICHD_J_REFUSED;
	char body[1400], head[IMM_TOKEN_MAX + 32], name[96], id[IMM_ID_MAX] = "", key[IMM_KEY_MAX] = "", path[80];
	imm_version v;
	imm_login in;
	net_reply r;
	long photos = -1;
	immichd_account at = { 0 };

	snprintf(at.url, sizeof at.url, "%s", a->url);
	snprintf(at.wifi, sizeof at.wifi, "%s", a->wifi);

	/* Is it Immich, and new enough: asked with nothing of the player's */
	if (!ask(a->url, NULL, NET_GET, "/server/ping", NULL, SMALL_MAX, 15, job_cut, &at, &r)) return silence(&r);
	if (!r.body || !imm_ping_read(r.body, r.len)) { free(r.body); return IMMICHD_J_NOT_IMMICH; }
	free(r.body);
	if (!ask(a->url, NULL, NET_GET, "/server/version", NULL, SMALL_MAX, 15, job_cut, &at, &r)) return silence(&r);
	/* The greeting is older than this question: a server that has the one
	 * and not the other is an old one */
	if (!r.body || !imm_version_read(r.body, r.len, &v)) { free(r.body); return IMMICHD_J_OLD; }
	free(r.body);
	LOCK();
	imm_version_text(&v, g.got_version, sizeof g.got_version);
	UNLOCK();
	if (!imm_version_ok(&v)) return IMMICHD_J_OLD;

	if (!imm_login_body(a->email, a->password, body, sizeof body)) { wipe(body, sizeof body); return IMMICHD_J_WRONG; }
	wipe(a->password, sizeof a->password);
	ask(a->url, NULL, NET_POST, "/auth/login", body, SMALL_MAX, ASK_S, job_cut, &at, &r);
	wipe(body, sizeof body);
	if (!r.http) return silence(&r);
	/* 400: what was typed as the email is none */
	if (r.http == 401 || r.http == 400) return IMMICHD_J_WRONG;
	if (!r.body || !imm_login_read(r.body, r.len, &in)) { net_reply_wipe(&r); return IMMICHD_J_REFUSED; }
	net_reply_wipe(&r);
	snprintf(head, sizeof head, "Authorization: Bearer %s", in.token);
	wipe(in.token, sizeof in.token);

	immichd_key_name(name, sizeof name);
	if (!job_cut(&at) && imm_key_body(name, body, sizeof body)) {
		/* Never cut short by B: a server asked for a key makes it, and
		 * its answer is what says which one is to be taken back */
		ask(a->url, head, NET_POST, "/api-keys", body, SMALL_MAX, END_S, end_cut, &at, &r);
		if (r.body && imm_key_read(r.body, r.len, id, sizeof id, key, sizeof key)) end = IMMICHD_J_DONE;
		else {
			if (!r.http) {
				end = silence(&r);
				fprintf(stderr, "immich: no answer to the key asked for, \"%s\"\n", name);
			}
			keys_lost(&at, head, name);
		}
		net_reply_wipe(&r);
	}
	if (end == IMMICHD_J_DONE) {
		if (ask(a->url, head, NET_GET, "/assets/statistics", NULL, SMALL_MAX, ASK_S, job_cut, &at, &r) && r.body) photos = imm_stats_read(r.body, r.len);
		free(r.body);
		albums_read(&at, head);
	}
	if (job_cut(&at)) end = IMMICHD_J_STOPPED;
	/* Stopped with a key made: that one goes. These two end the sign-in, so
	 * nothing stops them, and neither is waited for long. */
	if (id[0] && end != IMMICHD_J_DONE) {
		snprintf(path, sizeof path, "/api-keys/%.36s", id);
		ask(a->url, head, NET_DELETE, path, NULL, SMALL_MAX, END_S, end_cut, &at, &r);
		if (!r.http) key_left();
		free(r.body);
	}
	ask(a->url, head, NET_POST, "/auth/logout", NULL, SMALL_MAX, END_S, end_cut, &at, &r);
	free(r.body);
	wipe(head, sizeof head);
	if (end == IMMICHD_J_DONE) {
		int files = card_waits(in.user);

		LOCK();
		g.to_send = files;
		snprintf(g.got.url, sizeof g.got.url, "%s", a->url);
		snprintf(g.got.key, sizeof g.got.key, "%s", key);
		snprintf(g.got.user, sizeof g.got.user, "%s", in.user);
		g.got.v = v;
		snprintf(g.got.wifi, sizeof g.got.wifi, "%s", a->wifi);
		snprintf(g.got_keyid, sizeof g.got_keyid, "%s", id);
		snprintf(g.got_name, sizeof g.got_name, "%s", in.name);
		g.photos = photos;
		UNLOCK();
	}
	wipe(key, sizeof key);
	return end;
}

/* A key off its server by its own right to go, the id its own. True when the
 * server says it is gone, or did not know it. */
static bool key_delete(immichd_account *a, const char *id)
{
	char path[80], head[IMM_KEY_MAX + 16];
	net_reply r;

	if (!a->key[0] || !imm_uuid(id)) return true;
	snprintf(path, sizeof path, "/api-keys/%.36s", id);
	snprintf(head, sizeof head, "x-api-key: %s", a->key);
	ask(a->url, head, NET_DELETE, path, NULL, SMALL_MAX, END_S, end_cut, a, &r);
	wipe(head, sizeof head);
	free(r.body);
	return (r.http >= 200 && r.http <= 299) || r.http == 401 || r.http == 400 || r.http == 404;
}

/* The key a sign-in made and nobody kept, off the server by its own right */
static void got_delete(void)
{
	immichd_account a;
	char id[IMM_ID_MAX];

	LOCK();
	a = g.got;
	snprintf(id, sizeof id, "%s", g.got_keyid);
	wipe(&g.got, sizeof g.got);
	g.got_keyid[0] = '\0';
	UNLOCK();
	if (a.key[0] && !key_delete(&a, id)) key_left();
	wipe(&a, sizeof a);
}

static void sign_in_job(void *arg)
{
	immichd_job end = sign_in(arg);
	static const char *const WORD[] = { "", "", "signed in", "no answer", "its certificate is not trusted", "it is not Immich",
	                                    "it is too old", "the email or the password", "it refused", "stopped" };

	bool left;

	/* Left as its last answer came: seen here or by immichd_forget, under
	 * one lock, and never by neither */
	LOCK();
	left = job_stopped(NULL);
	/* Stopped by a network that changed, and not by the player */
	if (!left && end == IMMICHD_J_STOPPED) end = IMMICHD_J_NO_ANSWER;
	if (!left && !job_old_locked()) {
		g.job = end;
		g.changed = true;
	}
	UNLOCK();
	if (left) {
		got_delete();
		job_say(end = IMMICHD_J_STOPPED);
	}
	fprintf(stderr, "immich: sign-in: %s\n", WORD[end]);
}

void immichd_sign_in(const char *url, const char *email, char *password, const char *wifi)
{
	job_arg *a = calloc(1, sizeof *a);

	if (a) {
		a->fn = sign_in_job;
		snprintf(a->url, sizeof a->url, "%s", url);
		snprintf(a->email, sizeof a->email, "%s", email);
		snprintf(a->password, sizeof a->password, "%s", password);
		snprintf(a->wifi, sizeof a->wifi, "%s", wifi ? wifi : "");
	}
	wipe(password, strlen(password));
	immichd_wifi(wifi ? wifi : "");
	job_start(a);
}

void immichd_signed(char *name, size_t n, long *photos)
{
	LOCK();
	snprintf(name, n, "%s", g.got_name[0] ? g.got_name : g.name);
	*photos = g.photos;
	UNLOCK();
}

void immichd_server_version(char *out, size_t n)
{
	LOCK();
	snprintf(out, n, "%s", g.got_version);
	UNLOCK();
}

int immichd_albums(imm_album *out, int max)
{
	int n;

	LOCK();
	n = g.nalbums < 0 ? -1 : g.nalbums < max ? g.nalbums : max;
	if (n > 0) memcpy(out, g.albums, (size_t)n * sizeof *out);
	UNLOCK();
	return n;
}

static void albums_job(void *arg)
{
	immichd_account a;
	char head[IMM_KEY_MAX + 16];
	bool there;

	(void)arg;
	if (!immichd_account_now(&a)) { job_say(immichd_away() ? IMMICHD_J_NO_ANSWER : IMMICHD_J_REFUSED); return; }
	if ((there = immichd_there(&a, job_cut, &a))) {
		snprintf(head, sizeof head, "x-api-key: %s", a.key);
		albums_read(&a, head);
		wipe(head, sizeof head);
	}
	LOCK();
	there = there && g.nalbums >= 0;
	UNLOCK();
	job_say(job_stopped(NULL) ? IMMICHD_J_STOPPED : there ? IMMICHD_J_DONE : IMMICHD_J_NO_ANSWER);
}

void immichd_albums_ask(void)
{
	job_arg *a = calloc(1, sizeof *a);

	if (g.shot) { free(a); return; }
	if (a) a->fn = albums_job;
	job_start(a);
}

/* Signed in again: the key this handheld had before, taken away by the new
 * one, or it would stay there for nobody */
static void old_key_job(void *arg)
{
	immichd_account a;

	if (immichd_account_now(&a)) key_delete(&a, ((job_arg *)arg)->id);
	wipe(&a, sizeof a);
	job_say(IMMICHD_J_NONE);
}

int immichd_to_send(void)
{
	int n;

	LOCK();
	n = g.on && !strcmp(g.acc.user, g.got.user) ? -1 : g.to_send;
	UNLOCK();
	return n;
}

bool immichd_connect(immichd_show s, const char (*album)[IMM_ID_MAX], int n, bool backup)
{
	char v[24], dir[1024], was[IMM_ID_MAX] = "";
	bool same, ok;

	LOCK();
	if (!g.got.key[0]) { UNLOCK(); return false; }
	same = g.on && !strcmp(g.acc.user, g.got.user);
	UNLOCK();
	if (!same) imp_drop();
	LOCK();
	run_close_locked();
	g.closing = false;
	if (same) {
		snprintf(was, sizeof was, "%s", g.keyid);
	} else {
		/* Another account's pictures are not this one's to show */
		immichd_cache_dir(dir, sizeof dir);
		imc_clear(dir);
		g.album[0] = '\0';
		db_del(db_dev(), K("album"));
		immup_free(g.list);
		g.list = NULL;
		g.backup = backup;
		db_set_int(db_dev(), K("backup"), backup);
	}
	g.acc = g.got;
	snprintf(g.keyid, sizeof g.keyid, "%s", g.got_keyid);
	snprintf(g.name, sizeof g.name, "%s", g.got_name);
	imm_version_text(&g.acc.v, v, sizeof v);
	/* The key last: with it there is an account, and never half of one */
	ok = db_set_str(db_dev(), K("url"), g.acc.url) && db_set_str(db_dev(), K("user"), g.acc.user) &&
	     db_set_str(db_dev(), K("name"), g.name) && db_set_str(db_dev(), K("version"), v) &&
	     db_set_str(db_dev(), K("keyid"), g.keyid) && db_set_str(db_dev(), K("wifi"), g.acc.wifi);
	show_put(s, album, n);
	ok = ok && db_set_str(db_dev(), K("key"), g.acc.key);
	g.refused = false;
	db_del(db_dev(), K("again"));
	g.on = true;
	away_set();
	g.st = IMMICHD_DONE;
	g.nno = 0;
	wipe(&g.got, sizeof g.got);
	g.got_keyid[0] = '\0';
	look_locked();
	g.changed = true;
	UNLOCK();
	if (was[0]) {
		job_arg *a = calloc(1, sizeof *a);

		if (a) {
			a->fn = old_key_job;
			snprintf(a->id, sizeof a->id, "%s", was);
			job_start(a);
		}
	}
	return ok;
}

static void forget_job(void *arg)
{
	(void)arg;
	got_delete();
	job_say(IMMICHD_J_NONE);
}

void immichd_forget(void)
{
	job_arg *a = NULL;
	bool pending;

	if (g.shot) return;
	LOCK();
	atomic_store(&g_job_stop_no, atomic_load(&g_job_no));
	pending = g.job != IMMICHD_J_WORKING && g.got.key[0];
	UNLOCK();
	if (!pending || !(a = calloc(1, sizeof *a))) return;
	a->fn = forget_job;
	job_start(a);
}

static void disconnect_job(void *arg)
{
	immichd_account a;
	char id[IMM_ID_MAX], dir[1024];
	bool gone, away;

	(void)arg;
	LOCK();
	a = g.acc;
	snprintf(id, sizeof id, "%s", g.keyid);
	away = away_locked();
	run_close_locked();
	UNLOCK();
	gone = !away && immichd_there(&a, end_cut, &a) && key_delete(&a, id);
	/* The tab's own thread lets go of the pictures before they go */
	imp_drop();
	LOCK();
	account_drop();
	g.closing = false;
	UNLOCK();
	immichd_cache_dir(dir, sizeof dir);
	imc_clear(dir);
	fprintf(stderr, "immich: disconnected%s\n", gone ? "" : away || moved(&a) ? ", away from home: the server has the key still" : ", the server did not answer and has the key still");
	wipe(&a, sizeof a);
	job_say(gone ? IMMICHD_J_DONE : IMMICHD_J_NO_ANSWER);
}

void immichd_disconnect(void)
{
	job_arg *a = calloc(1, sizeof *a);

	if (g.shot) { free(a); return; }
	if (a) a->fn = disconnect_job;
	job_start(a);
}

/* ---- shots ---------------------------------------------------------------------- */

void immichd_shot(const char *kind)
{
	static const char *const NAMES[] = { "Lisbon 2026", "Family", "Mountains", "At the Table", "The Garden" };
	static const int COUNTS[] = { 312, 4180, 96, 57, 141 };

	LOCK();
	g.shot = g.on = g.backup = true;
	g.refused = false;
	snprintf(g.name, sizeof g.name, "Sam");
	snprintf(g.got_name, sizeof g.got_name, "Sam");
	snprintf(g.got.user, sizeof g.got.user, "new here");
	snprintf(g.got_version, sizeof g.got_version, "1.144.1");
	snprintf(g.acc.url, sizeof g.acc.url, "http://192.168.1.20:2283");
	snprintf(g.self, sizeof g.self, "Pixel 2 7F2A");
	g.photos = 12480;
	g.to_send = strcmp(kind, "backup-none") ? 124 : 0;
	g.show = IMMICHD_ALL;
	g.f = (immichd_facts){ .network = true, .battery = 80, .wifi = "Home" };
	snprintf(g.acc.wifi, sizeof g.acc.wifi, "Home");
	g.st = IMMICHD_DONE;
	g.done = g.total = 0;
	g.found[0] = 0xc0a80114u;
	g.nfound = 1;
	g.find_port = IMM_PORT;
	free(g.albums);
	if ((g.albums = calloc(5, sizeof *g.albums)))
		for (int i = 0; i < 5; i++) {
			imm_album *a = &g.albums[i];

			snprintf(a->id, sizeof a->id, "00000000-0000-4000-8000-00000000000%d", i);
			snprintf(a->cover, sizeof a->cover, "10000000-0000-4000-8000-00000000000%d", i);
			snprintf(a->name, sizeof a->name, "%s", NAMES[i]);
			a->count = COUNTS[i];
		}
	g.nalbums = g.albums ? 5 : -1;
	if (!strcmp(kind, "off")) g.on = false;
	else if (!strcmp(kind, "busy")) g.st = IMMICHD_BUSY, g.done = 2, g.total = 5;
	else if (!strcmp(kind, "no-wifi")) g.st = IMMICHD_NO_NETWORK, g.total = 3, g.f.network = false;
	else if (!strcmp(kind, "away")) g.st = IMMICHD_AWAY, g.total = 3;
	else if (!strcmp(kind, "one-away")) g.st = IMMICHD_AWAY, g.total = 1;
	else if (!strcmp(kind, "sign-in")) g.refused = true;
	else if (!strcmp(kind, "other-card")) g.st = IMMICHD_OTHER_CARD;
	else if (!strcmp(kind, "not-taken")) g.st = IMMICHD_NOT_TAKEN, g.total = 2;
	else if (!strcmp(kind, "no-server")) g.st = IMMICHD_NO_SERVER, g.total = 18;
	else if (!strcmp(kind, "battery")) g.st = IMMICHD_BATTERY, g.total = 4;
	else if (!strcmp(kind, "card")) g.st = IMMICHD_CARD;
	else if (!strcmp(kind, "one-wifi")) g.st = IMMICHD_NO_NETWORK, g.total = 1;
	else if (!strcmp(kind, "one-server")) g.st = IMMICHD_NO_SERVER, g.total = 1;
	else if (!strcmp(kind, "one-battery")) g.st = IMMICHD_BATTERY, g.total = 1;
	else if (!strcmp(kind, "one-not-taken")) g.st = IMMICHD_NOT_TAKEN, g.total = 1;
	else if (!strcmp(kind, "show-one")) g.photos = 1;
	else if (!strcmp(kind, "backup-off")) g.backup = false;
	else if (!strcmp(kind, "none")) g.show = IMMICHD_NONE;
	else if (strstr(kind, "offline")) g.f.network = false;
	else if (!strcmp(kind, "tab-away")) snprintf(g.f.wifi, sizeof g.f.wifi, "Airport");
	/* What waits on a shot's card is what no list says is there: all of it */
	if (g.st == IMMICHD_BUSY || g.st == IMMICHD_NO_NETWORK || g.st == IMMICHD_AWAY) immup_read("/nonexistent", g.acc.user, &g.list);
	UNLOCK();
}
