/* SPDX-License-Identifier: GPL-3.0-only */
/* MENU > Storage's numbers: src/storage.h says what and why. */
#include "storage.h"
#include "dscache.h"

#include "atomic.h"
#include "card2.h"
#include "card2lib.h"
#include "gamedel.h"
#include "macfiles.h"
#include "pathat.h"
#include "portinfo.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>
#ifdef __linux__
#include <sched.h>
#include <sys/syscall.h>
#include <sys/sysmacros.h>
#endif

#define CACHE_NAME  "storage.cache"
/* 2: a Mac's files counted in no folder (relist), so a cache of 1, which
 * counted them in their folder's, is walked again once */
#define CACHE_MAGIC "zyperos-storage 2"
#define PATH_MAX_ST 1200

/* ---- small things ---------------------------------------------------------- */

static unsigned long long alloc_of(const struct stat *st)
{
	/* The clusters it holds; a filesystem that does not say has its length */
	if (st->st_blocks > 0) return (unsigned long long)st->st_blocks * 512ull;
	return (unsigned long long)st->st_size;
}

static long long mtime_ns(const struct stat *st)
{
#ifdef __APPLE__
	return (long long)st->st_mtimespec.tv_sec * 1000000000LL + st->st_mtimespec.tv_nsec;
#else
	return (long long)st->st_mtim.tv_sec * 1000000000LL + st->st_mtim.tv_nsec;
#endif
}

static uint64_t fnv(const char *s, uint64_t h)
{
	for (; *s; s++) { h ^= (unsigned char)*s; h *= 1099511628211ull; }
	return h;
}

static uint64_t fnv_lower(const char *s)
{
	uint64_t h = 1469598103934665603ull;

	for (; *s; s++) {
		unsigned char c = (unsigned char)*s;

		if (c >= 'A' && c <= 'Z') c = (unsigned char)(c - 'A' + 'a');
		h ^= c;
		h *= 1099511628211ull;
	}
	return h;
}

static bool ends_ci(const char *s, size_t n, const char *suf)
{
	size_t k = strlen(suf);

	return n >= k && !strcasecmp(s + n - k, suf);
}

/* `src` into `out` of `n`, cut if it must be at a whole UTF-8 character: a
 * title shown on a row, where a cut is drawn as one */
static void utf8_copy(char *out, size_t n, const char *src)
{
	size_t k = strlen(src);

	if (!n) return;
	if (k >= n) {
		k = n - 1;
		while (k && ((unsigned char)src[k] & 0xC0) == 0x80) k--;
	}
	memcpy(out, src, k);
	out[k] = '\0';
}

size_t st_media_suffix(const char *name, bool *video)
{
	/* The longest first: ".png.part" before ".part" would never be asked,
	 * but ".mp4.snap" must not read as ".snap" */
	static const char *const SUF[] = { ".png.part", ".mp4.part", ".mp4.snap", ".png.sgdb",
	                                   ".png.tmp", ".png", ".mp4" };
	size_t n = strlen(name), i;

	for (i = 0; i < sizeof SUF / sizeof SUF[0]; i++)
		if (ends_ci(name, n, SUF[i]) && n > strlen(SUF[i])) {
			if (video) *video = !strncasecmp(SUF[i], ".mp4", 4);
			return strlen(SUF[i]);
		}
	return 0;
}

static bool ext_in(const char *name, const char *const *list)
{
	const char *dot = strrchr(name, '.');

	if (!dot) return false;
	for (; *list; list++)
		if (!strcasecmp(dot + 1, *list)) return true;
	return false;
}

static const char *const AUDIO_EXT[] = { "mp3", "m4a", "m4b", "aac", "flac", "ogg", "opus", "wav", NULL };
static const char *const VIDEO_EXT[] = { "mp4", "m4v", "mkv", "avi", "mov", "webm", NULL };

unsigned long long st_nominal(unsigned long long total)
{
	/* As cards are sold: powers of two to 512 GB, then whole terabytes */
	static const unsigned SOLD[] = { 1, 2, 4, 8, 16, 32, 64, 128, 256, 512, 1000, 1500, 2000, 4000 };
	size_t i;

	for (i = 0; i < sizeof SOLD / sizeof SOLD[0]; i++) {
		unsigned long long p = (unsigned long long)SOLD[i] * 1000 * 1000 * 1000;

		if (total <= p && total * 10 >= p * 9) return p;
	}
	return total;
}

/* ---- a string map, open addressing, values owned by the caller ------------- */

typedef struct {
	char **keys;
	void **vals;
	size_t cap, n;
} smap;

static void **smap_slot(smap *m, const char *key, bool add)
{
	size_t i;

	if (add && (m->n + 1) * 2 > m->cap) {
		smap o = *m;
		size_t cap = o.cap ? o.cap * 2 : 1024, k;

		m->keys = calloc(cap, sizeof *m->keys);
		m->vals = calloc(cap, sizeof *m->vals);
		if (!m->keys || !m->vals) {
			free(m->keys);
			free(m->vals);
			*m = o;
			return NULL;
		}
		m->cap = cap;
		m->n = 0;
		for (k = 0; k < o.cap; k++)
			if (o.keys[k]) {
				for (i = fnv(o.keys[k], 1469598103934665603ull) & (cap - 1); m->keys[i]; i = (i + 1) & (cap - 1)) {}
				m->keys[i] = o.keys[k];
				m->vals[i] = o.vals[k];
				m->n++;
			}
		free(o.keys);
		free(o.vals);
	}
	if (!m->cap) return NULL;
	for (i = fnv(key, 1469598103934665603ull) & (m->cap - 1); m->keys[i]; i = (i + 1) & (m->cap - 1))
		if (!strcmp(m->keys[i], key)) return &m->vals[i];
	if (!add) return NULL;
	if (!(m->keys[i] = strdup(key))) return NULL;
	m->vals[i] = NULL;
	m->n++;
	return &m->vals[i];
}

/* Every value freed with `fr`, and the map emptied */
static void smap_clear(smap *m, void (*fr)(void *))
{
	size_t i;

	for (i = 0; i < m->cap; i++)
		if (m->keys[i]) {
			if (fr) fr(m->vals[i]);
			free(m->keys[i]);
		}
	free(m->keys);
	free(m->vals);
	memset(m, 0, sizeof *m);
}

/* ---- the folders, as last walked -------------------------------------------- */

typedef struct {
	long long mtime;                 /* ns */
	long listed;                     /* unix s it was listed at */
	unsigned long long own, video;   /* its own files: all, and video snaps among them */
	int audio_n, video_n;            /* its own songs and films */
	char *kids;                      /* its folders' names, each ending in NUL */
	size_t kids_len;
	bool seen;                       /* walked this time */
	/* Its folder there and not listed: opening or reading it failed (EIO
	 * on a card whose filesystem is damaged, a folder the kernel refuses).
	 * What it holds is not known: never taken as empty, never written to
	 * the cache, listed again at the next walk. */
	bool unread;
} dnode;

static void dnode_free(void *v)
{
	dnode *d = v;

	if (d) free(d->kids);
	free(d);
}

/* A game's bytes, and the folders' times they were counted at */
typedef struct {
	st_game_size sz;
	unsigned long long sig;
	bool seen;
} gnode;

/* A system's slower answers: its unused art, against its .media's time and
 * its games' names; its states' games, against its states folder's time;
 * and the time its games were sized at */
typedef struct {
	char *name;
	unsigned long long bytes;
	long newest;
} sbase;

typedef struct {
	char folder[ST_FOLDER];
	long long media_mt;
	uint64_t names_sig;
	bool have_unused;
	unsigned long long unused;
	int ucovers, usnaps;
	long long states_mt;
	bool have_bases;
	sbase *bases;
	int nbases;
	unsigned long long sizes_sig;
} sysc;

/* A system on the second card, as its listing found it: where it is under
 * the card ("roms/psx"), its system (the system card's folder for it) and
 * its games there */
typedef struct {
	char folder[ST_FOLDER];
	char system[ST_FOLDER];
	int count;
} st2_sys;

/* A card's measure: what its walk keeps, what it last published, and its
 * thread. One for the system card and one for the second (src/card2.h), so
 * each card has its own memory and cache. The walk's own state only the
 * thread that walks touches (the map of games, read by st_game, under
 * g_mu); what is published is under g_mu. */
typedef struct {
	smap dirs;
	smap games;                       /* "folder\tfile" -> gnode */
	sysc sc[ST_MAX_SYS];
	int nsc;
	unsigned long long other_prev;
	bool have_prev;
	bool cache_read;
	char card_root[PATH_MAX_ST];
	int listed;                       /* folders listed by the last refresh */
	st_orphan orph[ST_ORPHANS];       /* the Ports shelf's, under g_mu */
	int norph;
	st_media *media[STM_KINDS];       /* the media folders' items, under g_mu */
	int nmedia[STM_KINDS];
	st_card pub;
	atomic_int cancel;                /* the page asks the walk to end */
	pthread_t th;
	bool th_on, th_done;
	char cache_name[64];              /* its cache, in the shared folder */
	/* A card that can hold links (the second card can be ext4): every
	 * folder walked is opened from the card's own descriptor, part by part,
	 * with no link followed (src/pathat.h); a link is neither followed nor
	 * counted. Off for the system card, which the system made. */
	bool at;
	int root_fd;
	/* The second card's systems and Games on Both Cards, as its listing
	 * last found them (src/card2lib.h), kept with its cache */
	st2_sys s2[ST_MAX_SYS];
	int ns2;
	bool have_s2;
	int unread_n;
	char unread[ST2_UNREAD][ST_FOLDER];
	unsigned long long both;
	int both_games;
} st_store;

static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static st_store g_store[2];
#define SYS_STORE (&g_store[0])
#define SEC_STORE (&g_store[1])

static sysc *sys_cache(st_store *w, const char *folder)
{
	int i;

	for (i = 0; i < w->nsc; i++)
		if (!strcmp(w->sc[i].folder, folder)) return &w->sc[i];
	if (w->nsc >= ST_MAX_SYS) return NULL;
	memset(&w->sc[w->nsc], 0, sizeof w->sc[w->nsc]);
	snprintf(w->sc[w->nsc].folder, sizeof w->sc[w->nsc].folder, "%s", folder);
	return &w->sc[w->nsc++];
}

static void bases_free(sysc *c)
{
	int i;

	for (i = 0; i < c->nbases; i++) free(c->bases[i].name);
	free(c->bases);
	c->bases = NULL;
	c->nbases = 0;
	c->have_bases = false;
}

/* A path as the cache keeps it: under the card, from it */
static const char *rel_of(st_store *w, const char *abs)
{
	size_t n = strlen(w->card_root);

	if (n && !strncmp(abs, w->card_root, n) && abs[n] == '/') return abs + n + 1;
	return abs;
}

/* A path under the card from the card's root: "" for the root itself */
static const char *rel_in(st_store *w, const char *abs)
{
	return strcmp(abs, w->card_root) ? rel_of(w, abs) : "";
}

/* A folder's lstat: on a card that can hold links, each part of the way
 * from the card's root with no link followed (a link on the way is no
 * folder of the card's) */
static int lstat_in(st_store *w, const char *abs, struct stat *st)
{
	return w->at ? at_lstat(w->root_fd, rel_in(w, abs), st) : lstat(abs, st);
}

/* A folder opened for its listing, as lstat_in reaches it */
static DIR *opendir_in(st_store *w, const char *abs)
{
	DIR *dir;
	int fd;

	if (!w->at) return opendir(abs);
	if ((fd = at_dir(w->root_fd, rel_in(w, abs), false)) < 0) return NULL;
	if (!(dir = fdopendir(fd))) close(fd);
	return dir;
}

/* List a folder again: its files' bytes and its folders' names */
static dnode *relist(st_store *w, const char *abs, long long mt)
{
	void **slot = smap_slot(&w->dirs, rel_of(w, abs), true);
	dnode *d;
	DIR *dir;
	struct dirent *e;
	int fd;

	if (!slot) return NULL;
	if (!(d = *slot)) {
		if (!(d = calloc(1, sizeof *d))) return NULL;
		*slot = d;
	}
	w->listed++;
	free(d->kids);
	d->kids = NULL;
	d->kids_len = 0;
	d->own = d->video = 0;
	d->audio_n = d->video_n = 0;
	d->mtime = mt;
	d->listed = (long)time(NULL);
	d->unread = false;
	if (!(dir = opendir_in(w, abs))) {
		/* Gone since its lstat: nothing there. Anything else (EIO, EACCES):
		 * there and not read */
		d->unread = errno != ENOENT && errno != ENOTDIR && errno != ELOOP;
		return d;
	}
	fd = dirfd(dir);
	for (;;) {
		errno = 0;
		if (!(e = readdir(dir))) {
			/* The listing cut short by an error: what was read is not all
			 * it holds */
			if (errno) d->unread = true;
			break;
		}
		struct stat st;

		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
		/* A Mac's files (src/macfiles.h) are nothing's: not a system's,
		 * art's, media's or ZyperOS's, so their room is Other's, and its
		 * Spotlight index is not walked (on a damaged card it can sit on a
		 * game folder's clusters) */
		if (macfile_name(e->d_name)) continue;
		if (fstatat(fd, e->d_name, &st, AT_SYMLINK_NOFOLLOW) != 0) continue;
		if (S_ISDIR(st.st_mode)) {
			size_t k = strlen(e->d_name) + 1;
			char *nk = realloc(d->kids, d->kids_len + k);

			if (!nk) continue;
			memcpy(nk + d->kids_len, e->d_name, k);
			d->kids = nk;
			d->kids_len += k;
		} else if (S_ISREG(st.st_mode)) {
			bool video = false;
			unsigned long long b = alloc_of(&st);

			d->own += b;
			if (st_media_suffix(e->d_name, &video) && video) d->video += b;
			if (ext_in(e->d_name, AUDIO_EXT)) d->audio_n++;
			else if (ext_in(e->d_name, VIDEO_EXT)) d->video_n++;
		}
	}
	closedir(dir);
	return d;
}

typedef struct {
	unsigned long long bytes, video;
	int audio_n, video_n;
} tsum;

/* A folder and everything in it, from the cache where its time has not
 * moved. `trust` takes the cache as it is, with no look at the card;
 * `force` lists every folder again. `skip_media` leaves out the folder's own
 * .media, which is measured as the system's art. False when the walk was
 * asked to end. */
static bool walk(st_store *w, const char *abs, bool skip_media, bool trust, bool force, tsum *out)
{
	dnode *d;
	char *kids, *k;
	size_t len;

	if (w->cancel) return false;
	if (trust) {
		void **slot = smap_slot(&w->dirs, rel_of(w, abs), false);

		if (!slot || !(d = *slot)) return true;
	} else {
		struct stat st;
		void **slot;
		long long mt;

		if (lstat_in(w, abs, &st) != 0 || !S_ISDIR(st.st_mode)) return true;
		mt = mtime_ns(&st);
		slot = smap_slot(&w->dirs, rel_of(w, abs), false);
		d = slot ? *slot : NULL;
		/* Listed within ST_RACY_S of its own time: a change in that same
		 * moment could be in the time and not in the listing */
		if (!d || d->unread || force || d->mtime != mt || d->mtime / 1000000000LL + ST_RACY_S >= d->listed)
			d = relist(w, abs, mt);
		if (!d) return true;
		d->seen = true;
	}
	out->bytes += d->own;
	out->video += d->video;
	out->audio_n += d->audio_n;
	out->video_n += d->video_n;
	if (!d->kids_len) return true;
	/* A copy: walking a folder below may grow the map, never this node,
	 * but its list is relisted in place when its folder is walked again */
	len = d->kids_len;
	if (!(kids = malloc(len))) return true;
	memcpy(kids, d->kids, len);
	for (k = kids; k < kids + len; k += strlen(k) + 1) {
		char child[PATH_MAX_ST];

		if (skip_media && !strcmp(k, ".media")) continue;
		if (snprintf(child, sizeof child, "%s/%s", abs, k) >= (int)sizeof child) continue;
		if (!walk(w, child, false, trust, force, out)) { free(kids); return false; }
	}
	free(kids);
	return true;
}

/* A folder's node as the walk last listed it, NULL for none */
static dnode *node_of(st_store *w, const char *abs)
{
	void **slot = smap_slot(&w->dirs, rel_of(w, abs), false);

	return slot ? *slot : NULL;
}

/* Whether the walk's listing of `d` holds a folder named `name`: a folder
 * gone since keeps its node in the map until the cache is pruned */
static bool has_kid(const dnode *d, const char *name)
{
	const char *k;

	for (k = d ? d->kids : NULL; k && k < d->kids + d->kids_len; k += strlen(k) + 1)
		if (!strcmp(k, name)) return true;
	return false;
}

/* The .dsperate in `abs` (src/dscache.h), its own files' bytes */
static unsigned long long ds_own(st_store *w, const char *abs)
{
	char p[PATH_MAX_ST];
	dnode *d;

	if (!has_kid(node_of(w, abs), DSC_DIR) ||
	    snprintf(p, sizeof p, "%s/" DSC_DIR, abs) >= (int)sizeof p || !(d = node_of(w, p)))
		return 0;
	return d->own;
}

/* The DS copies in a system's folder, from the walk's listings: its
 * .dsperate and each folder of games' */
static unsigned long long ds_copies_of(st_store *w, const char *abs)
{
	dnode *d = node_of(w, abs);
	unsigned long long sum = ds_own(w, abs);
	char p[PATH_MAX_ST];
	char *k;

	for (k = d ? d->kids : NULL; k && k < d->kids + d->kids_len; k += strlen(k) + 1) {
		if (k[0] == '.') continue;
		if (snprintf(p, sizeof p, "%s/%s", abs, k) >= (int)sizeof p) continue;
		sum += ds_own(w, p);
	}
	return sum;
}

static long long dir_mtime(st_store *w, const char *abs, bool trust)
{
	struct stat st;

	if (trust) {
		void **slot = smap_slot(&w->dirs, rel_of(w, abs), false);

		return slot && *slot ? ((dnode *)*slot)->mtime : 0;
	}
	return lstat_in(w, abs, &st) == 0 ? mtime_ns(&st) : 0;
}

/* Everything in a folder, uncached: a game that is a folder */
static unsigned long long tree_bytes(const char *abs)
{
	unsigned long long sum = 0;
	DIR *dir = opendir(abs);
	struct dirent *e;

	if (!dir) return 0;
	while ((e = readdir(dir))) {
		char p[PATH_MAX_ST];
		struct stat st;

		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
		if (snprintf(p, sizeof p, "%s/%s", abs, e->d_name) >= (int)sizeof p) continue;
		if (lstat(p, &st) != 0) continue;
		if (S_ISDIR(st.st_mode)) sum += tree_bytes(p);
		else if (S_ISREG(st.st_mode)) sum += alloc_of(&st);
	}
	closedir(dir);
	return sum;
}

/* A game's folder: from the walk's own listings, just made, when it has
 * them; else read here */
static unsigned long long folder_bytes(st_store *w, const char *abs)
{
	void **slot = smap_slot(&w->dirs, rel_of(w, abs), false);
	tsum t = { 0 };

	if (!slot || !*slot) return tree_bytes(abs);
	walk(w, abs, false, true, false, &t);
	return t.bytes;
}

/* ---- the card's size ------------------------------------------------------- */

static void card_size(const char *card, st_card *c)
{
	struct statvfs v;
	unsigned long long fs = 0;

	c->total = c->free = c->partitions = 0;
	if (statvfs(card, &v) == 0) {
		fs = (unsigned long long)v.f_blocks * v.f_frsize;
		c->free = (unsigned long long)v.f_bavail * v.f_frsize;
	}
	c->total = fs;
#ifdef __linux__
	{
		/* The device under the card's filesystem, and the partitions
		 * beside it: the boot and the two system slots */
		struct stat st;
		/* realpath writes up to PATH_MAX whatever the path is: glibc's
		 * fortified one aborts on a smaller buffer */
		char p[160], real[PATH_MAX], buf[32];
		unsigned long long part = 0, disk = 0;
		FILE *f;

		if (stat(card, &st) != 0) return;
		snprintf(p, sizeof p, "/sys/dev/block/%u:%u", major(st.st_dev), minor(st.st_dev));
		if (!realpath(p, real)) return;
		snprintf(p, sizeof p, "%.100s/size", real);
		if ((f = fopen(p, "r"))) { if (fgets(buf, sizeof buf, f)) part = strtoull(buf, NULL, 10); fclose(f); }
		snprintf(p, sizeof p, "%.100s/partition", real);
		if (access(p, F_OK) != 0) return;            /* the whole device: nothing beside it */
		snprintf(p, sizeof p, "%.100s/../size", real);
		if ((f = fopen(p, "r"))) { if (fgets(buf, sizeof buf, f)) disk = strtoull(buf, NULL, 10); fclose(f); }
		if (disk > part && part > 0) {
			c->total = disk * 512ull;
			c->partitions = (disk - part) * 512ull;
		}
	}
#endif
}

/* ---- a system's games: names, art, states ---------------------------------- */

typedef struct {
	const st_game_in *g;
	int n;
} glist;

static int ci_cmp(const void *a, const void *b)
{
	return strcasecmp(*(const char *const *)a, *(const char *const *)b);
}

/* Its games' names, sorted for a look-up, and their signature */
static const char **names_of(const char *folder, const st_game_in *g, int n, int *count,
                             uint64_t *sig)
{
	const char **v = malloc((size_t)(n > 0 ? n : 1) * sizeof *v);
	int i, k = 0;
	uint64_t s = 0;

	if (!v) { *count = 0; return NULL; }
	for (i = 0; i < n; i++)
		if (!strcmp(g[i].folder, folder)) {
			v[k++] = g[i].name;
			s += fnv_lower(g[i].name);
		}
	qsort(v, (size_t)k, sizeof *v, ci_cmp);
	*count = k;
	if (sig) *sig = s * 31 + (uint64_t)k;
	return v;
}

static bool has_name(const char **v, int n, const char *name)
{
	return n > 0 && bsearch(&name, v, (size_t)n, sizeof *v, ci_cmp) != NULL;
}

/* One folder's files of no game on its shelf: counted, or deleted too */
static unsigned long long unused_in(const char *dir, const char **names, int nn, bool del,
                                    int *covers, int *snaps)
{
	DIR *d;
	struct dirent *e;
	unsigned long long sum = 0;

	if (!(d = opendir(dir))) return 0;
	while ((e = readdir(d))) {
		char p[PATH_MAX_ST], stem[PATH_MAX_ST];
		struct stat st;
		bool video = false;
		size_t suf, n;

		/* A dotfile is no cover: a Mac's "._" twin, the folder's own */
		if (card_hidden_name(e->d_name)) continue;
		if (!(suf = st_media_suffix(e->d_name, &video))) continue;
		n = strlen(e->d_name) - suf;
		snprintf(stem, sizeof stem, "%.*s", (int)n, e->d_name);
		if (has_name(names, nn, stem)) continue;
		if (snprintf(p, sizeof p, "%s/%s", dir, e->d_name) >= (int)sizeof p) continue;
		if (lstat(p, &st) != 0 || !S_ISREG(st.st_mode)) continue;
		if (del && unlink(p) != 0) continue;
		sum += alloc_of(&st);
		if (video) (*snaps)++;
		else (*covers)++;
	}
	closedir(d);
	return sum;
}

/* Its .media's files of no game on its shelf, and its .media/.before's (the
 * covers Cover and Video put aside, DESIGN.md 11.34): counted, or deleted
 * too, the emptied .before with them */
static unsigned long long unused_art(const char *roms, const char *folder,
                                     const char **names, int nn, bool del,
                                     int *covers, int *snaps)
{
	char dir[PATH_MAX_ST];
	unsigned long long sum;

	*covers = *snaps = 0;
	if (snprintf(dir, sizeof dir, "%s/%s/.media", roms, folder) >= (int)sizeof dir) return 0;
	sum = unused_in(dir, names, nn, del, covers, snaps);
	if (snprintf(dir, sizeof dir, "%s/%s/.media/.before", roms, folder) >= (int)sizeof dir) return sum;
	sum += unused_in(dir, names, nn, del, covers, snaps);
	if (del) rmdir(dir);
	return sum;
}

/* "<base>.<slot>.state", ".bmp" or ".lang" (the language a DS game's Auto was
 * left in, src/dsresume.h): its base's length, 0 when it is not one */
static size_t state_base_len(const char *name)
{
	static const char *const SLOTS[] = { "auto", "1", "2", "3", "4", "5", "6", "undo" };
	size_t n = strlen(name), i;

	if (ends_ci(name, n, ".state")) n -= 6;
	else if (ends_ci(name, n, ".bmp")) n -= 4;
	else if (ends_ci(name, n, ".lang")) n -= 5;
	else return 0;
	for (i = 0; i < sizeof SLOTS / sizeof SLOTS[0]; i++) {
		size_t k = strlen(SLOTS[i]);

		if (n > k + 1 && name[n - k - 1] == '.' && !strncasecmp(name + n - k, SLOTS[i], k))
			return n - k - 1;
	}
	return 0;
}

static int base_index(sbase *v, int n, const char *name)
{
	int i;

	for (i = 0; i < n; i++)
		if (!strcasecmp(v[i].name, name)) return i;
	return -1;
}

/* A states folder's games: each one's bytes and its newest file */
static sbase *list_bases(const char *dir, int *count)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	sbase *v = NULL;
	int n = 0, cap = 0;

	*count = 0;
	if (!d) return NULL;
	while ((e = readdir(d))) {
		char p[PATH_MAX_ST], base[PATH_MAX_ST];
		struct stat st;
		size_t bl = state_base_len(e->d_name);
		int at;

		if (!bl || e->d_name[0] == '.') continue;
		if (snprintf(p, sizeof p, "%s/%s", dir, e->d_name) >= (int)sizeof p) continue;
		if (lstat(p, &st) != 0 || !S_ISREG(st.st_mode)) continue;
		snprintf(base, sizeof base, "%.*s", (int)bl, e->d_name);
		if ((at = base_index(v, n, base)) < 0) {
			if (n == cap) {
				sbase *nv = realloc(v, (size_t)(cap ? cap * 2 : 32) * sizeof *v);

				if (!nv) continue;
				v = nv;
				cap = cap ? cap * 2 : 32;
			}
			if (!(v[n].name = strdup(base))) continue;
			v[n].bytes = 0;
			v[n].newest = 0;
			at = n++;
		}
		v[at].bytes += alloc_of(&st);
		if ((long)st.st_mtime > v[at].newest) v[at].newest = (long)st.st_mtime;
	}
	closedir(d);
	*count = n;
	return v;
}

/* Whether a game's states are old: none written for ST_OLD_S, and no game
 * on its shelf that keeps them was played in that time */
static bool base_old(const sbase *b, const char *folder, const st_game_in *g, int n, long now)
{
	int i;

	if (b->newest >= now - ST_OLD_S) return false;
	for (i = 0; i < n; i++)
		if (!strcmp(g[i].folder, folder) &&
		    !strcasecmp(gd_state_base(g[i].file, g[i].name, g[i].hooked), b->name) &&
		    g[i].last_played >= now - ST_OLD_S)
			return false;
	return true;
}

/* ---- a game's bytes ------------------------------------------------------- */

static bool under(const char *path, const char *root)
{
	size_t n = strlen(root);

	return !strncmp(path, root, n) && path[n] == '/';
}

/* A game's stem as Saves/ names it: its file's base without the last
 * extension (src/gamedel.c's stem_of) */
static uint64_t stem_hash(const char *file)
{
	const char *b = strrchr(file, '/'), *dot;
	char stem[PATH_MAX_ST];

	b = b ? b + 1 : file;
	dot = strrchr(b, '.');
	snprintf(stem, sizeof stem, "%.*s", dot && dot != b ? (int)(dot - b) : (int)strlen(b), b);
	return fnv_lower(stem);
}

typedef struct {
	uint64_t h;
	int i;
} hix;

static int hix_cmp(const void *a, const void *b)
{
	const hix *x = a, *y = b;

	return x->h < y->h ? -1 : x->h > y->h;
}

/* The games a plan holds this one against. Of all the card's, only these
 * can share a file with it (src/gamedel.c's shares_*): its own folder's,
 * and other folders' games of its stem, whose saves are its saves. Asked
 * of every game on the card, a plan per game would be the card squared. */
static int others_of(const st_game_in *all, int n, int self, int lo, int hi,
                     const hix *hs, gd_other *out)
{
	const st_game_in *g = &all[self];
	uint64_t h = stem_hash(g->file);
	int no = 0, a = 0, b = n, i;

	for (i = lo; i < hi; i++)
		if (i != self) out[no++] = (gd_other){ all[i].folder, all[i].file, all[i].name, all[i].hooked,
		                                       all[i].dir };
	while (a < b) {
		int m = (a + b) / 2;

		if (hs[m].h < h) a = m + 1;
		else b = m;
	}
	for (i = a; i < n && hs[i].h == h; i++) {
		const st_game_in *o = &all[hs[i].i];

		if (hs[i].i == self || !strcmp(o->folder, g->folder)) continue;
		out[no++] = (gd_other){ o->folder, o->file, o->name, o->hooked, o->dir };
	}
	return no;
}

static void size_game(st_store *w, const st_paths *p, const st_game_in *g, const gd_other *others, int no,
                      gd_plan *plan, st_game_size *out)
{
	char saves[PATH_MAX_ST], states[PATH_MAX_ST], romdir[PATH_MAX_ST], media[PATH_MAX_ST];
	gd_card card;
	gd_game gg;
	int i;

	memset(out, 0, sizeof *out);
	snprintf(saves, sizeof saves, "%s/Saves", p->card);
	snprintf(states, sizeof states, "%s/.zyperos", p->shared);
	snprintf(romdir, sizeof romdir, "%s/%s", p->roms, g->folder);
	/* A folder too long for its path has no game here to size */
	if (snprintf(media, sizeof media, "%s/.media", romdir) >= (int)sizeof media) return;
	/* No Cheats/ root: a game's cheat files are a few KB, not a size the
	 * page has a part of its bar for (src/cheats.h) */
	card = (gd_card){ p->roms, saves, states, NULL, false };
	gg = (gd_game){ g->folder, g->tag, g->core, g->exts, g->file, g->name, g->dir };
	if (!gd_plan_make(&card, &gg, others, no, plan) &&
	    plan->why != GD_RUNTIME && plan->why != GD_PORT_UNKNOWN) {
		/* A BIOS set, or a sheet that leads away: the file alone. PortMaster
		 * and a port nothing names folders for are refused too, and their
		 * plans are what they hold: PortMaster's folder, the script alone */
		struct stat st;
		char f[PATH_MAX_ST];

		if (snprintf(f, sizeof f, "%s/%s", romdir, g->file) < (int)sizeof f &&
		    lstat(f, &st) == 0 && S_ISREG(st.st_mode))
			out->games = out->bytes = alloc_of(&st);
		return;
	}
	for (i = 0; i < plan->n; i++) {
		struct stat st;
		unsigned long long b = 0;

		if (plan->kind[i] == GD_EMPTY_DIR || lstat(plan->path[i], &st) != 0) continue;
		if (S_ISDIR(st.st_mode)) {
			if (plan->kind[i] == GD_TREE) b = folder_bytes(w, plan->path[i]);
		} else if (S_ISREG(st.st_mode)) {
			b = alloc_of(&st);
		}
		if (under(plan->path[i], media))        out->art += b;
		else if (under(plan->path[i], saves))   out->saves += b;
		else if (under(plan->path[i], states))  out->states += b;
		else                                    out->games += b;
		out->bytes += b;
	}
}

/* ---- the cache ------------------------------------------------------------- */

static void cache_path(st_store *w, const st_paths *p, char *out, size_t n)
{
	snprintf(out, n, "%s/%s", p->shared, w->cache_name);
}

static bool clean_name(const char *s)
{
	return !strchr(s, '\n') && !strchr(s, '\t');
}

static void cache_write(st_store *w, const st_paths *p)
{
	char path[PATH_MAX_ST];
	FILE *f;
	size_t i;
	int k, j;

	cache_path(w, p, path, sizeof path);
	if (!(f = atomic_open(path, 0644))) return;
	fprintf(f, "%s\n", CACHE_MAGIC);
	fprintf(f, "C %llu %d\n", w->other_prev, w->have_prev ? 1 : 0);
	for (i = 0; i < w->dirs.cap; i++) {
		dnode *d = w->dirs.vals[i];
		char *kd;
		int nk = 0;
		bool ok;

		if (!w->dirs.keys[i] || !d || d->unread || !clean_name(w->dirs.keys[i])) continue;
		ok = true;
		for (kd = d->kids; kd && kd < d->kids + d->kids_len; kd += strlen(kd) + 1, nk++)
			if (!clean_name(kd)) ok = false;
		/* A folder with a name the file cannot hold is listed again */
		if (!ok) continue;
		fprintf(f, "D %lld %ld %llu %llu %d %d %d\t%s\n", d->mtime, d->listed, d->own, d->video,
		        d->audio_n, d->video_n, nk, w->dirs.keys[i]);
		for (kd = d->kids; kd && kd < d->kids + d->kids_len; kd += strlen(kd) + 1)
			fprintf(f, "K\t%s\n", kd);
	}
	for (i = 0; i < w->games.cap; i++) {
		gnode *g = w->games.vals[i];

		if (!w->games.keys[i] || !g || strchr(w->games.keys[i], '\n')) continue;
		fprintf(f, "G %llu %llu %llu %llu %llu %llu\t%s\n", g->sz.bytes, g->sz.games, g->sz.saves,
		        g->sz.states, g->sz.art, g->sig, w->games.keys[i]);
	}
	for (k = 0; k < w->nsc; k++) {
		sysc *c = &w->sc[k];

		fprintf(f, "Y %llu\t%s\n", c->sizes_sig, c->folder);
		if (c->have_unused)
			fprintf(f, "U %lld %llu %llu %d %d\t%s\n", c->media_mt, (unsigned long long)c->names_sig,
			        c->unused, c->ucovers, c->usnaps, c->folder);
		if (c->have_bases) {
			int nb = 0;

			for (j = 0; j < c->nbases; j++) if (clean_name(c->bases[j].name)) nb++;
			fprintf(f, "S %lld %d\t%s\n", c->states_mt, nb, c->folder);
			for (j = 0; j < c->nbases; j++)
				if (clean_name(c->bases[j].name))
					fprintf(f, "B %llu %ld\t%s\n", c->bases[j].bytes, c->bases[j].newest, c->bases[j].name);
		}
	}
	/* The second card's listing: its systems, and its copies of the
	 * system card's games */
	if (w->have_s2) {
		for (k = 0; k < w->ns2; k++)
			if (clean_name(w->s2[k].folder) && clean_name(w->s2[k].system))
				fprintf(f, "P %d\t%s\t%s\n", w->s2[k].count, w->s2[k].system, w->s2[k].folder);
		fprintf(f, "W %llu %d\n", w->both, w->both_games);
		/* Its folders that cannot be read: how many, then the names kept */
		fprintf(f, "X %d\n", w->unread_n);
		for (k = 0; k < w->unread_n && k < ST2_UNREAD; k++)
			if (clean_name(w->unread[k])) fprintf(f, "Z\t%s\n", w->unread[k]);
	}
	if (ferror(f)) atomic_abort(f, path);
	else atomic_commit(f, path);
}

static void forget_all(st_store *w)
{
	int k;

	smap_clear(&w->dirs, dnode_free);
	pthread_mutex_lock(&g_mu);
	smap_clear(&w->games, free);
	pthread_mutex_unlock(&g_mu);
	for (k = 0; k < w->nsc; k++) bases_free(&w->sc[k]);
	w->nsc = 0;
	w->have_prev = false;
	w->other_prev = 0;
	w->ns2 = 0;
	w->have_s2 = false;
	w->both = 0;
	w->both_games = 0;
	w->unread_n = 0;
}

/* The cache into memory. Anything it does not understand drops all of it:
 * a wrong number is worse than a walk. */
static bool cache_read(st_store *w, const st_paths *p)
{
	char path[PATH_MAX_ST], *line = NULL;
	size_t cap = 0;
	ssize_t len;
	FILE *f;
	dnode *d = NULL;
	int kids_left = 0, bases_left = 0, nz = 0;
	sysc *sc = NULL;
	bool ok = true, first = true;

	cache_path(w, p, path, sizeof path);
	if (!(f = fopen(path, "r"))) return false;
	while (ok && (len = getline(&line, &cap, f)) > 0) {
		char *tab;

		if (line[len - 1] == '\n') line[--len] = '\0';
		if (first) { ok = !strcmp(line, CACHE_MAGIC); first = false; continue; }
		tab = strchr(line, '\t');
		if (kids_left > 0) {
			size_t k;
			char *nk;

			if (line[0] != 'K' || !tab) { ok = false; break; }
			k = strlen(tab + 1) + 1;
			if (!(nk = realloc(d->kids, d->kids_len + k))) { ok = false; break; }
			memcpy(nk + d->kids_len, tab + 1, k);
			d->kids = nk;
			d->kids_len += k;
			kids_left--;
			continue;
		}
		if (bases_left > 0) {
			sbase *b;

			if (line[0] != 'B' || !tab) { ok = false; break; }
			b = &sc->bases[sc->nbases];
			if (sscanf(line, "B %llu %ld", &b->bytes, &b->newest) != 2 || !(b->name = strdup(tab + 1))) {
				ok = false;
				break;
			}
			sc->nbases++;
			if (--bases_left == 0) sc->have_bases = true;
			continue;
		}
		if (line[0] == 'C') {
			int have = 0;

			ok = sscanf(line, "C %llu %d", &w->other_prev, &have) == 2;
			w->have_prev = have != 0;
		} else if (line[0] == 'D' && tab) {
			void **slot;

			if (!(slot = smap_slot(&w->dirs, tab + 1, true)) || !(d = calloc(1, sizeof *d))) { ok = false; break; }
			dnode_free(*slot);
			*slot = d;
			ok = sscanf(line, "D %lld %ld %llu %llu %d %d %d", &d->mtime, &d->listed, &d->own, &d->video,
			            &d->audio_n, &d->video_n, &kids_left) == 7 && kids_left >= 0;
		} else if (line[0] == 'G' && tab) {
			gnode *g = calloc(1, sizeof *g);
			void **slot;

			if (!g || sscanf(line, "G %llu %llu %llu %llu %llu %llu", &g->sz.bytes, &g->sz.games,
			                 &g->sz.saves, &g->sz.states, &g->sz.art, &g->sig) != 6) {
				free(g);
				ok = false;
				break;
			}
			pthread_mutex_lock(&g_mu);
			slot = smap_slot(&w->games, tab + 1, true);
			if (slot) { free(*slot); *slot = g; }
			pthread_mutex_unlock(&g_mu);
			if (!slot) { free(g); ok = false; }
		} else if (line[0] == 'Y' && tab) {
			ok = (sc = sys_cache(w, tab + 1)) && sscanf(line, "Y %llu", &sc->sizes_sig) == 1;
		} else if (line[0] == 'U' && tab) {
			unsigned long long sig;

			ok = (sc = sys_cache(w, tab + 1)) &&
			     sscanf(line, "U %lld %llu %llu %d %d", &sc->media_mt, &sig, &sc->unused,
			            &sc->ucovers, &sc->usnaps) == 5;
			if (ok) { sc->names_sig = sig; sc->have_unused = true; }
		} else if (line[0] == 'P' && tab) {
			char *tab2 = strchr(tab + 1, '\t');
			st2_sys *y = w->ns2 < ST_MAX_SYS ? &w->s2[w->ns2] : NULL;

			ok = y && tab2 && sscanf(line, "P %d", &y->count) == 1;
			if (ok) {
				*tab2 = '\0';
				snprintf(y->system, sizeof y->system, "%s", tab + 1);
				snprintf(y->folder, sizeof y->folder, "%s", tab2 + 1);
				w->ns2++;
			}
		} else if (line[0] == 'W') {
			ok = sscanf(line, "W %llu %d", &w->both, &w->both_games) == 2;
			w->have_s2 = ok;
		} else if (line[0] == 'X') {
			ok = sscanf(line, "X %d", &w->unread_n) == 1 && w->unread_n >= 0;
			nz = 0;
		} else if (line[0] == 'Z' && tab) {
			if (nz < ST2_UNREAD) snprintf(w->unread[nz++], sizeof w->unread[0], "%s", tab + 1);
		} else if (line[0] == 'S' && tab) {
			ok = (sc = sys_cache(w, tab + 1)) && sscanf(line, "S %lld %d", &sc->states_mt, &bases_left) == 2 &&
			     bases_left >= 0;
			if (ok) {
				bases_free(sc);
				if (bases_left == 0) sc->have_bases = true;
				else ok = (sc->bases = calloc((size_t)bases_left, sizeof *sc->bases)) != NULL;
			}
		} else {
			ok = false;
		}
	}
	free(line);
	fclose(f);
	if (!ok || kids_left || bases_left) {
		fprintf(stderr, "storage: %s is not one this reads; measuring the card again\n", path);
		forget_all(w);
		return false;
	}
	return true;
}

/* ---- one refresh ----------------------------------------------------------- */

static void publish(st_store *w, const st_card *c)
{
	unsigned gen;

	pthread_mutex_lock(&g_mu);
	gen = w->pub.gen;
	w->pub = *c;
	w->pub.gen = gen + 1;
	pthread_mutex_unlock(&g_mu);
}

void st_totals(st_card *c)
{
	unsigned long long used, measured = 0;
	int i, k;

	memset(c->cat, 0, sizeof c->cat);
	c->unused_art = c->old_states = c->ds_copies = 0;
	c->unused_covers = c->unused_snaps = c->old_state_games = 0;
	for (i = 0; i < c->nsys; i++) {
		c->cat[STC_GAMES] += c->sys[i].games;
		c->cat[STC_ART] += c->sys[i].covers + c->sys[i].snaps;
		c->unused_art += c->sys[i].unused_art;
		c->unused_covers += c->sys[i].unused_covers;
		c->unused_snaps += c->sys[i].unused_snaps;
		c->old_states += c->sys[i].old_states;
		c->old_state_games += c->sys[i].old_state_games;
		c->ds_copies += c->sys[i].ds_copies;
	}
	c->cat[STC_SAVES] = c->saves + c->states;
	c->cat[STC_MEDIA] = c->music + c->videos + c->books + c->bgm;
	c->cat[STC_ZYPEROS] = c->zyperos + c->emulators + c->partitions;
	for (k = 0; k < STC_OTHER; k++) measured += c->cat[k];
	used = c->total > c->free ? c->total - c->free : 0;
	c->cat[STC_OTHER] = used > measured ? used - measured : 0;
}

typedef struct {
	st_paths p;
	st_systems s;
	const st_game_in *g;
	int n;
	long now;
} job_view;

static unsigned long long root_bytes(st_store *w, const char *abs, bool trust, bool force, bool *cut, tsum *ts)
{
	tsum t = { 0 };

	if (!walk(w, abs, false, trust, force, &t)) *cut = true;
	if (ts) *ts = t;
	return t.bytes;
}

/* The folders the Ports shelf's scripts name (src/portinfo.h), and always
 * PortMaster's: none of them is an orphan, and none is one to delete */
static int ports_claimed(const char *dir, const st_game_in *g, int n, const char *folder,
                         char (*out)[PI_NAME], int max)
{
	pi_port *ports = malloc(PI_MAX * sizeof *ports);
	int np = ports ? pi_scan(dir, ports, PI_MAX) : 0, m = 0, k;

	if (max > 0) snprintf(out[m++], PI_NAME, "PortMaster");
	for (k = 0; k < n && ports && m < max; k++) {
		if (strcmp(g[k].folder, folder)) continue;
		m += pi_folders(dir, ports, np, g[k].file, out + m, max - m);
	}
	free(ports);
	return m;
}

static bool claimed_by(char (*claimed)[PI_NAME], int n, const char *name)
{
	int i;

	for (i = 0; i < n; i++)
		if (!strcasecmp(claimed[i], name)) return true;
	return false;
}

/* The Ports shelf's folders no script on it names, from the walk's own
 * listings, titled by their port.json */
static void ports_orphans(st_store *w, const job_view *j)
{
	char dir[PATH_MAX_ST], (*claimed)[PI_NAME];
	pi_port *ports;
	st_orphan found[ST_ORPHANS];
	void **slot;
	dnode *d;
	char *kids = NULL, *k;
	size_t len = 0;
	int nc, np, nf = 0;

	snprintf(dir, sizeof dir, "%s/%s", j->p.roms, j->s.ports);
	claimed = malloc(PI_MAX * sizeof *claimed);
	ports = malloc(PI_MAX * sizeof *ports);
	if (!claimed || !ports) { free(claimed); free(ports); return; }
	nc = ports_claimed(dir, j->g, j->n, j->s.ports, claimed, PI_MAX);
	np = pi_scan(dir, ports, PI_MAX);
	if ((slot = smap_slot(&w->dirs, rel_of(w, dir), false)) && (d = *slot) && d->kids_len &&
	    (kids = malloc(d->kids_len))) {
		len = d->kids_len;
		memcpy(kids, d->kids, len);
	}
	for (k = kids; k && k < kids + len && nf < ST_ORPHANS; k += strlen(k) + 1) {
		char sub[PATH_MAX_ST];
		const pi_port *pt;
		tsum t = { 0 };

		if (k[0] == '.' || claimed_by(claimed, nc, k)) continue;
		if (snprintf(sub, sizeof sub, "%s/%s", dir, k) >= (int)sizeof sub) continue;
		walk(w, sub, false, true, false, &t);
		memset(&found[nf], 0, sizeof found[nf]);
		snprintf(found[nf].folder, sizeof found[nf].folder, "%s", k);
		if ((pt = pi_of_folder(ports, np, k))) utf8_copy(found[nf].title, sizeof found[nf].title, pt->title);
		found[nf].bytes = t.bytes;
		nf++;
	}
	free(kids);
	free(claimed);
	free(ports);
	pthread_mutex_lock(&g_mu);
	memcpy(w->orph, found, (size_t)nf * sizeof *found);
	w->norph = nf;
	pthread_mutex_unlock(&g_mu);
}

const char *st_media_root(st_media_kind k)
{
	return k == STM_MUSIC ? "Music" : k == STM_VIDEOS ? "Videos" : "Audiobooks";
}

static bool media_add(st_media **v, int *n, int *cap, const char *rel, const char *name,
                      const char *parent, unsigned long long bytes, int count, bool folder)
{
	st_media *m;

	if (*n == *cap) {
		int nc = *cap ? *cap * 2 : 64;
		st_media *nv = realloc(*v, (size_t)nc * sizeof *nv);

		if (!nv) return false;
		*v = nv;
		*cap = nc;
	}
	m = &(*v)[*n];
	memset(m, 0, sizeof *m);
	/* A path that does not fit is no item: cut short it would name another
	 * file or folder, and st_delete_media deletes what an item names */
	if (snprintf(m->rel, sizeof m->rel, "%s", rel) >= (int)sizeof m->rel) return false;
	(*n)++;
	snprintf(m->name, sizeof m->name, "%s", name);
	snprintf(m->parent, sizeof m->parent, "%s", parent);
	m->bytes = bytes;
	m->count = count;
	m->folder = folder;
	return true;
}

/* A name without its last extension */
static void bare(const char *name, char *out, size_t n)
{
	const char *dot = strrchr(name, '.');

	snprintf(out, n, "%.*s", dot && dot != name ? (int)(dot - name) : (int)strlen(name), name);
}

/* A folder's dnode, as the walk left it: NULL when it has none */
static dnode *dir_node(st_store *w, const char *abs)
{
	void **slot = smap_slot(&w->dirs, rel_of(w, abs), false);

	return slot ? *slot : NULL;
}

/* Whether a folder has a folder inside that is not hidden */
static bool has_folders(const dnode *dn)
{
	const char *kd;

	for (kd = dn ? dn->kids : NULL; kd && kd < dn->kids + dn->kids_len; kd += strlen(kd) + 1)
		if (kd[0] != '.') return true;
	return false;
}

/* One media folder's items: its top read here, every folder's bytes from
 * the walk's listings (the root was walked just before), so the cache's
 * pass has them as the card's does */
static void media_items(st_store *w, const char *card, st_media_kind k)
{
	char rootp[PATH_MAX_ST];
	st_media *v = NULL;
	int n = 0, cap = 0;
	DIR *d;
	struct dirent *e;
	bool video = k == STM_VIDEOS;

	snprintf(rootp, sizeof rootp, "%s/%s", card, st_media_root(k));
	if ((d = opendir(rootp))) {
		while ((e = readdir(d)) && !w->cancel) {
			char p[PATH_MAX_ST], nm[ST_FOLDER];
			struct stat st;

			if (card_hidden_name(e->d_name)) continue;
			if (snprintf(p, sizeof p, "%s/%s", rootp, e->d_name) >= (int)sizeof p) continue;
			if (lstat(p, &st) != 0) continue;
			if (S_ISREG(st.st_mode)) {
				/* A track or a film at the top; any other file is the rest */
				if (!(video ? ext_in(e->d_name, VIDEO_EXT) : ext_in(e->d_name, AUDIO_EXT))) continue;
				bare(e->d_name, nm, sizeof nm);
				media_add(&v, &n, &cap, e->d_name, nm, "", alloc_of(&st), 1, false);
			} else if (S_ISDIR(st.st_mode)) {
				dnode *dn = dir_node(w, p);
				char *kd;

				/* An artist's or an author's folder - folders and no track of
				 * its own - holds albums or books; any other folder at the top
				 * is one, as each of Videos' is */
				if (!video && dn && dn->audio_n == 0 && has_folders(dn)) {
					size_t len = dn->kids_len;
					char *kids = malloc(len);

					if (!kids) continue;
					memcpy(kids, dn->kids, len);
					for (kd = kids; kd < kids + len; kd += strlen(kd) + 1) {
						char sub[PATH_MAX_ST], rel[2 * ST_FOLDER + 2];
						tsum t = { 0 };

						if (kd[0] == '.') continue;
						if (snprintf(sub, sizeof sub, "%s/%s", p, kd) >= (int)sizeof sub) continue;
						walk(w, sub, false, true, false, &t);
						if (snprintf(rel, sizeof rel, "%s/%s", e->d_name, kd) >= (int)sizeof rel) continue;
						media_add(&v, &n, &cap, rel, kd, e->d_name, t.bytes, t.audio_n, true);
					}
					free(kids);
				} else {
					tsum t = { 0 };

					walk(w, p, false, true, false, &t);
					media_add(&v, &n, &cap, e->d_name, e->d_name, "", t.bytes,
					          video ? t.video_n : t.audio_n, true);
				}
			}
		}
		closedir(d);
	}
	pthread_mutex_lock(&g_mu);
	free(w->media[k]);
	w->media[k] = v;
	w->nmedia[k] = n;
	pthread_mutex_unlock(&g_mu);
}

/* The books in Audiobooks at `path`, as the walk listed it: a folder or a
 * file at its top */
static int books_in(st_store *w, const char *path)
{
	void **slot = smap_slot(&w->dirs, rel_of(w, path), false);
	dnode *d = slot ? *slot : NULL;
	char *kd;
	int nb = 0;

	if (d) {
		for (kd = d->kids; kd && kd < d->kids + d->kids_len; kd += strlen(kd) + 1)
			if (kd[0] != '.') nb++;
		nb += d->audio_n;
	}
	return nb;
}

/* Everything, once: from the cache alone with `trust`, else from the card.
 * Publishes as it goes when `live`. False when it was asked to end. */
static bool measure(st_store *w, const job_view *j, st_card *c, bool trust, bool force, bool live)
{
	char path[PATH_MAX_ST], saves[PATH_MAX_ST], states[PATH_MAX_ST];
	bool cut = false;
	gd_plan *plan = NULL;
	gd_other *others = NULL;
	hix *hs = NULL;
	tsum ts;
	int i, k;

	snprintf(saves, sizeof saves, "%s/Saves", j->p.card);
	snprintf(states, sizeof states, "%s/.zyperos", j->p.shared);
	if (!trust) card_size(j->p.card, c);
	c->nsys = 0;
	for (i = 0; i < j->s.n && i < ST_MAX_SYS; i++) {
		memset(&c->sys[i], 0, sizeof c->sys[i]);
		snprintf(c->sys[i].folder, sizeof c->sys[i].folder, "%s", j->s.folders[i]);
	}
	c->nsys = i;

	/* The roots that are not a system's */
	snprintf(path, sizeof path, "%s/Music", j->p.card);
	c->music = root_bytes(w, path, trust, force, &cut, &ts);
	c->nmusic = ts.audio_n;
	snprintf(path, sizeof path, "%s/Videos", j->p.card);
	c->videos = root_bytes(w, path, trust, force, &cut, &ts);
	c->nvideos = ts.video_n;
	snprintf(path, sizeof path, "%s/Audiobooks", j->p.card);
	c->books = root_bytes(w, path, trust, force, &cut, NULL);
	c->nbooks = books_in(w, path);
	/* The menu music: its own folder at the top of the card (src/bgm.h) */
	snprintf(path, sizeof path, "%s/Menu Music", j->p.card);
	c->bgm = root_bytes(w, path, trust, force, &cut, &ts);
	c->nbgm = ts.audio_n;
	/* The media pages' items, now the roots are walked */
	for (i = 0; i < STM_KINDS && !cut; i++) media_items(w, j->p.card, (st_media_kind)i);
	snprintf(path, sizeof path, "%s/Bios", j->p.card);
	c->bios = root_bytes(w, path, trust, force, &cut, NULL);
	c->zyperos = root_bytes(w, j->p.root, trust, force, &cut, NULL);
	snprintf(path, sizeof path, "%s/Emulators", j->p.card);
	c->emulators = root_bytes(w, path, trust, force, &cut, NULL);
	c->saves = root_bytes(w, saves, trust, force, &cut, NULL);
	c->states = root_bytes(w, states, trust, force, &cut, NULL);
	if (cut) return false;
	if (live && !c->measured) { st_totals(c); publish(w, c); }

	/* Each system's folders */
	for (i = 0; i < c->nsys; i++) {
		st_sys *s = &c->sys[i];
		tsum t = { 0 };

		/* The first walk says where it is */
		snprintf(c->at, sizeof c->at, "%s", s->folder);
		c->at_done = 0;
		for (k = 0, c->at_total = 0; k < j->n; k++) if (!strcmp(j->g[k].folder, s->folder)) c->at_total++;
		snprintf(path, sizeof path, "%s/%s", j->p.roms, s->folder);
		if (!walk(w, path, true, trust, force, &t)) return false;
		s->games = t.bytes;
		s->ds_copies = ds_copies_of(w, path);
		memset(&t, 0, sizeof t);
		snprintf(path, sizeof path, "%s/%s/.media", j->p.roms, s->folder);
		if (!walk(w, path, false, trust, force, &t)) return false;
		s->snaps = t.video;
		s->covers = t.bytes - t.video;
		memset(&t, 0, sizeof t);
		if (snprintf(path, sizeof path, "%s/%s", states, s->folder) < (int)sizeof path &&
		    !walk(w, path, false, trust, force, &t))
			return false;
		s->states = t.bytes;
		if (live && !c->measured) { st_totals(c); publish(w, c); }
	}

	/* Each system's unused art and old states, against its folders' times */
	for (i = 0; i < c->nsys; i++) {
		st_sys *s = &c->sys[i];
		sysc *sc = sys_cache(w, s->folder);
		const char **names;
		int nn, b;
		uint64_t sig;
		long long mt;

		if (w->cancel) return false;
		if (!sc) continue;
		names = names_of(s->folder, j->g, j->n, &nn, &sig);
		snprintf(path, sizeof path, "%s/%s/.media", j->p.roms, s->folder);
		mt = dir_mtime(w, path, trust);
		if (!trust && (!sc->have_unused || sc->media_mt != mt || sc->names_sig != sig || force)) {
			sc->unused = unused_art(j->p.roms, s->folder, names, nn, false, &sc->ucovers, &sc->usnaps);
			sc->media_mt = mt;
			sc->names_sig = sig;
			sc->have_unused = true;
		}
		free(names);
		if (sc->have_unused) {
			s->unused_art = sc->unused;
			s->unused_covers = sc->ucovers;
			s->unused_snaps = sc->usnaps;
		}
		/* A folder too long for its path: no states of its are listed */
		if (snprintf(path, sizeof path, "%s/%s", states, s->folder) >= (int)sizeof path) path[0] = '\0';
		mt = path[0] ? dir_mtime(w, path, trust) : 0;
		if (!trust && (!sc->have_bases || sc->states_mt != mt || force)) {
			bases_free(sc);
			sc->bases = list_bases(path, &sc->nbases);
			sc->states_mt = mt;
			sc->have_bases = true;
		}
		for (b = 0; b < sc->nbases; b++)
			if (base_old(&sc->bases[b], s->folder, j->g, j->n, j->now)) {
				s->old_states += sc->bases[b].bytes;
				s->old_state_games++;
			}
	}

	/* Each game's bytes: again only for a system whose folders' times moved */
	if (!trust && j->n > 0) {
		plan = malloc(sizeof *plan);
		others = malloc((size_t)j->n * sizeof *others);
		if ((hs = malloc((size_t)j->n * sizeof *hs))) {
			for (k = 0; k < j->n; k++) hs[k] = (hix){ stem_hash(j->g[k].file), k };
			qsort(hs, (size_t)j->n, sizeof *hs, hix_cmp);
		}
	}
	for (i = 0; i < c->nsys; i++) {
		st_sys *s = &c->sys[i];
		sysc *sc = sys_cache(w, s->folder);
		unsigned long long sig;
		int total = 0, done = 0, lo = -1, hi = -1;

		if (!sc) continue;
		snprintf(path, sizeof path, "%s/%s", j->p.roms, s->folder);
		sig = (unsigned long long)dir_mtime(w, path, trust) * 31u;
		snprintf(path, sizeof path, "%s/%s/.media", j->p.roms, s->folder);
		sig = (sig ^ (unsigned long long)dir_mtime(w, path, trust)) * 31u;
		if (snprintf(path, sizeof path, "%s/%s", states, s->folder) < (int)sizeof path)
			sig = (sig ^ (unsigned long long)dir_mtime(w, path, trust)) * 31u;
		sig ^= (unsigned long long)dir_mtime(w, saves, trust);
		/* Its games are together in the list, as the shelves give them */
		for (k = 0; k < j->n; k++)
			if (!strcmp(j->g[k].folder, s->folder)) {
				if (lo < 0) lo = k;
				hi = k + 1;
				total++;
			}
		snprintf(c->at, sizeof c->at, "%s", s->folder);
		c->at_total = total;
		c->at_done = 0;
		for (k = 0; k < j->n; k++) {
			const st_game_in *g = &j->g[k];
			char key[PATH_MAX_ST];
			void **slot;
			gnode *gn;
			unsigned long long gsig = sig;
			const char *slash;

			if (strcmp(g->folder, s->folder)) continue;
			if (w->cancel) { free(plan); free(others); free(hs); return false; }
			snprintf(key, sizeof key, "%s\t%s", g->folder, g->file);
			/* A game that is a folder moves with its own folder too (past
			 * the folders of games it is kept in) */
			if ((slash = strchr(g->file + (g->dir ? g->dir + 1 : 0), '/'))) {
				char gdir[PATH_MAX_ST];

				snprintf(gdir, sizeof gdir, "%s/%s/%.*s", j->p.roms, g->folder, (int)(slash - g->file), g->file);
				gsig = (gsig * 31u) ^ (unsigned long long)dir_mtime(w, gdir, trust);
			} else if (!strcmp(g->tag, "NDS")) {
				/* A zipped DS game moves with the folder DSperate unpacks
				 * it to, which its plan holds (src/dscache.h) */
				char rd[PATH_MAX_ST], dsd[PATH_MAX_ST];

				if (snprintf(rd, sizeof rd, "%s/%s", j->p.roms, g->folder) < (int)sizeof rd &&
				    dsc_dir(rd, g->file, dsd, sizeof dsd))
					gsig = (gsig * 31u) ^ (unsigned long long)dir_mtime(w, dsd, trust);
			}
			pthread_mutex_lock(&g_mu);
			slot = smap_slot(&w->games, key, false);
			gn = slot ? *slot : NULL;
			pthread_mutex_unlock(&g_mu);
			/* A port writes its saves and settings into its own folders,
			 * whose times no signature here follows: its size is made
			 * again each walk, from listings the walk has just made */
			if (!trust && plan && others && hs &&
			    (!gn || gn->sig != gsig || force || (j->s.ports && !strcmp(s->folder, j->s.ports)))) {
				st_game_size sz;
				int no = others_of(j->g, j->n, k, lo, hi, hs, others);

				size_game(w, &j->p, g, others, no, plan, &sz);
				pthread_mutex_lock(&g_mu);
				slot = smap_slot(&w->games, key, true);
				if (slot && !*slot) *slot = calloc(1, sizeof(gnode));
				gn = slot ? *slot : NULL;
				if (gn) { gn->sz = sz; gn->sig = gsig; }
				pthread_mutex_unlock(&g_mu);
			}
			if (gn) {
				gn->seen = true;
				s->saves += gn->sz.saves;
				done++;
			}
			c->at_done++;
			if (live && !c->measured && (c->at_done % 16) == 0) publish(w, c);
		}
		s->games_sized = done;
		sc->sizes_sig = sig;
		if (live && !c->measured) { st_totals(c); publish(w, c); }
	}
	free(plan);
	free(others);
	free(hs);
	if (!trust && j->s.ports) ports_orphans(w, j);
	c->at[0] = '\0';
	c->at_done = c->at_total = 0;
	st_totals(c);
	return true;
}

/* Drop what this walk did not see: folders and games no longer there */
static void prune(st_store *w)
{
	smap keep = { 0 };
	size_t i;

	for (i = 0; i < w->dirs.cap; i++) {
		dnode *d = w->dirs.vals[i];
		void **slot;

		if (!w->dirs.keys[i]) continue;
		if (d && d->seen && (slot = smap_slot(&keep, w->dirs.keys[i], true))) {
			d->seen = false;
			*slot = d;
		} else {
			dnode_free(d);
		}
	}
	smap_clear(&w->dirs, NULL);
	w->dirs = keep;
	memset(&keep, 0, sizeof keep);
	pthread_mutex_lock(&g_mu);
	for (i = 0; i < w->games.cap; i++) {
		gnode *g = w->games.vals[i];
		void **slot;

		if (!w->games.keys[i]) continue;
		if (g && g->seen && (slot = smap_slot(&keep, w->games.keys[i], true))) {
			g->seen = false;
			*slot = g;
		} else {
			free(g);
		}
	}
	smap_clear(&w->games, NULL);
	w->games = keep;
	pthread_mutex_unlock(&g_mu);
}

static void refresh(st_store *w, const job_view *j, bool use_cache)
{
	st_card c;
	bool done;

	snprintf(w->card_root, sizeof w->card_root, "%s", j->p.card);
	snprintf(w->cache_name, sizeof w->cache_name, "%s", CACHE_NAME);
	w->listed = 0;
	pthread_mutex_lock(&g_mu);
	c = w->pub;
	pthread_mutex_unlock(&g_mu);
	if (use_cache && !w->cache_read) {
		w->cache_read = true;
		if (cache_read(w, &j->p)) {
			st_card t;

			memset(&t, 0, sizeof t);
			card_size(j->p.card, &t);
			c = t;
			if (measure(w, j, &c, true, false, false)) {
				c.measured = true;
				c.walking = true;
				publish(w, &c);
			}
		}
	}
	/* With nothing cached, the card's used and free are known at once */
	if (!c.measured) card_size(j->p.card, &c);
	c.walking = true;
	publish(w, &c);
	done = measure(w, j, &c, false, false, true);
	if (done) {
		/* Other moved more than the folders explain: something changed
		 * that their times did not show. Everything again, listed afresh. */
		if (j->p.own_fs && w->have_prev && (c.cat[STC_OTHER] > w->other_prev + ST_UNEXPLAINED ||
		                    w->other_prev > c.cat[STC_OTHER] + ST_UNEXPLAINED)) {
			fprintf(stderr, "storage: Other moved %llu to %llu; listing every folder again\n",
			        w->other_prev, c.cat[STC_OTHER]);
			done = measure(w, j, &c, false, true, true);
		}
	}
	if (done) {
		prune(w);
		w->other_prev = c.cat[STC_OTHER];
		w->have_prev = true;
		c.measured = true;
	}
	c.walking = false;
	publish(w, &c);
	if (use_cache) cache_write(w, &j->p);
}

/* ---- the thread ------------------------------------------------------------ */

typedef struct {
	st_store *w;
	job_view v;
	char *strs;          /* every string the view points at, in one block */
	st_game_in *games;
	bool use_cache;
} job;

static void job_free(job *jb)
{
	if (!jb) return;
	free(jb->strs);
	free(jb->games);
	free(jb);
}

/* Everything the walk will read, copied: the shelf can change under it */
static job *job_make(const st_paths *p, const st_systems *s, const st_game_in *g, int n, long now)
{
	job *jb = calloc(1, sizeof *jb);
	size_t need = 0, at = 0;
	int i;
	char *b;

#define LEN(x) (need += strlen((x) ? (x) : "") + 1)
#define PUT(dst, x) do { size_t k_ = strlen((x) ? (x) : "") + 1; memcpy(b + at, (x) ? (x) : "", k_); (dst) = b + at; at += k_; } while (0)
	if (!jb) return NULL;
	LEN(p->card); LEN(p->roms); LEN(p->shared); LEN(p->root);
	for (i = 0; i < s->n && i < ST_MAX_SYS; i++) LEN(s->folders[i]);
	if (s->ports) LEN(s->ports);
	for (i = 0; i < n; i++) {
		LEN(g[i].folder); LEN(g[i].tag); LEN(g[i].core); LEN(g[i].exts); LEN(g[i].file); LEN(g[i].name);
	}
	if (!(b = jb->strs = malloc(need ? need : 1)) ||
	    (n > 0 && !(jb->games = malloc((size_t)n * sizeof *jb->games)))) {
		job_free(jb);
		return NULL;
	}
	PUT(jb->v.p.card, p->card); PUT(jb->v.p.roms, p->roms);
	PUT(jb->v.p.shared, p->shared); PUT(jb->v.p.root, p->root);
	jb->v.p.own_fs = p->own_fs;
	for (i = 0; i < s->n && i < ST_MAX_SYS; i++) PUT(jb->v.s.folders[i], s->folders[i]);
	jb->v.s.n = i;
	if (s->ports) PUT(jb->v.s.ports, s->ports);
	for (i = 0; i < n; i++) {
		st_game_in *o = &jb->games[i];

		*o = g[i];
		PUT(o->folder, g[i].folder); PUT(o->tag, g[i].tag); PUT(o->core, g[i].core);
		PUT(o->exts, g[i].exts); PUT(o->file, g[i].file); PUT(o->name, g[i].name);
	}
#undef LEN
#undef PUT
	jb->v.g = jb->games;
	jb->v.n = n;
	jb->v.now = now;
	return jb;
}

/* Behind everything: a frame never waits on a walk's thread, nor a read of
 * the card on its reads */
static void walk_behind(void)
{
#ifdef __linux__
	struct sched_param sp = { 0 };

	pthread_setschedparam(pthread_self(), SCHED_IDLE, &sp);
	setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 19);
#ifdef SYS_ioprio_set
	syscall(SYS_ioprio_set, 1 /* IOPRIO_WHO_PROCESS */, (int)syscall(SYS_gettid),
	        (3 << 13) /* IOPRIO_CLASS_IDLE */);
#endif
#endif
}

/* The walk's end, told to the card's next st_refresh */
static void walk_done(st_store *w)
{
	pthread_mutex_lock(&g_mu);
	w->th_done = true;
	pthread_mutex_unlock(&g_mu);
}

static void *worker(void *arg)
{
	job *jb = arg;
	st_store *w = jb->w;

	walk_behind();
	refresh(w, &jb->v, jb->use_cache);
	job_free(jb);
	walk_done(w);
	return NULL;
}

/* Whether a card's walk can start: none under way (one that ended is
 * joined); false while one is, which is left to go on */
static bool walk_free(st_store *w)
{
	bool done;

	pthread_mutex_lock(&g_mu);
	done = w->th_done;
	pthread_mutex_unlock(&g_mu);
	if (w->th_on && !done) return false;
	if (w->th_on) { pthread_join(w->th, NULL); w->th_on = false; }
	return true;
}

/* `fn(arg)` on the card's thread; false when it could not start */
static bool walk_start(st_store *w, void *(*fn)(void *), void *arg)
{
	w->cancel = 0;
	w->th_done = false;
	if (pthread_create(&w->th, NULL, fn, arg) != 0) return false;
	w->th_on = true;
	return true;
}

static void walk_stop(st_store *w)
{
	if (!w->th_on) return;
	w->cancel = 1;
	pthread_join(w->th, NULL);
	w->th_on = false;
	w->cancel = 0;
}

static void store_reset(st_store *w)
{
	walk_stop(w);
	forget_all(w);
	w->cache_read = false;
	pthread_mutex_lock(&g_mu);
	memset(&w->pub, 0, sizeof w->pub);
	for (int k = 0; k < STM_KINDS; k++) {
		free(w->media[k]);
		w->media[k] = NULL;
		w->nmedia[k] = 0;
	}
	w->norph = 0;
	pthread_mutex_unlock(&g_mu);
}

void st_refresh(const st_paths *p, const st_systems *s, const st_game_in *games, int n, long now)
{
	st_store *w = SYS_STORE;
	job *jb;

	/* One card is walked at a time: the plans a walk makes are not
	 * reentrant (gd_plan_make), and the page shows one card */
	walk_stop(SEC_STORE);
	if (!walk_free(w)) return;
	if (!(jb = job_make(p, s, games, n, now))) return;
	jb->w = w;
	jb->use_cache = true;
	if (!walk_start(w, worker, jb)) job_free(jb);
}

void st_stop(void)
{
	walk_stop(SYS_STORE);
}

int st_listed(void)
{
	return SYS_STORE->listed;
}

void st_snapshot(st_card *out)
{
	pthread_mutex_lock(&g_mu);
	*out = SYS_STORE->pub;
	pthread_mutex_unlock(&g_mu);
}

bool st_game(const char *folder, const char *file, st_game_size *out)
{
	st_store *w = SYS_STORE;
	char key[PATH_MAX_ST];
	void **slot;
	bool ok = false;

	snprintf(key, sizeof key, "%s\t%s", folder, file);
	pthread_mutex_lock(&g_mu);
	if ((slot = smap_slot(&w->games, key, false)) && *slot) {
		*out = ((gnode *)*slot)->sz;
		ok = true;
	}
	pthread_mutex_unlock(&g_mu);
	return ok;
}

void st_reset(void)
{
	store_reset(SYS_STORE);
}

void st_measure_now(const st_paths *p, const st_systems *s, const st_game_in *games, int n,
                    long now, bool use_cache)
{
	st_store *w = SYS_STORE;
	job *jb;

	walk_stop(SEC_STORE);
	walk_stop(w);
	if (!(jb = job_make(p, s, games, n, now))) return;
	refresh(w, &jb->v, use_cache);
	job_free(jb);
}

/* ---- the second card ------------------------------------------------------- */

bool st2_cache_name(const char *serial, char *out, size_t n)
{
	char clean[48];
	size_t k = 0;

	for (; serial && *serial && k + 1 < sizeof clean; serial++)
		if ((*serial >= '0' && *serial <= '9') || (*serial >= 'A' && *serial <= 'Z') ||
		    (*serial >= 'a' && *serial <= 'z') || *serial == '-')
			clean[k++] = *serial;
	clean[k] = '\0';
	if (n) out[0] = '\0';
	if (!k) return false;
	return snprintf(out, n, "storage-%s.cache", clean) < (int)n;
}

/* A walk of the second card: everything it reads, copied */
typedef struct {
	st_store *w;
	char card[PATH_MAX_ST], serial[64], shared[PATH_MAX_ST], sys_card[PATH_MAX_ST], sys_roms[PATH_MAX_ST];
	st2_paths p;          /* pointing at the copies above */
	st_paths sp;          /* the same, as the cache's functions take them */
	systems_cfg *cfg;
	bool use_cache;
} job2;

static void job2_free(job2 *j)
{
	if (!j) return;
	free(j->cfg);
	free(j);
}

static job2 *job2_make(st_store *w, const st2_paths *p, const systems_cfg *cfg)
{
	job2 *j = calloc(1, sizeof *j);

	if (!j || !(j->cfg = malloc(sizeof *j->cfg))) {
		job2_free(j);
		return NULL;
	}
	*j->cfg = *cfg;
	j->w = w;
	snprintf(j->card, sizeof j->card, "%s", p->card ? p->card : "");
	snprintf(j->serial, sizeof j->serial, "%s", p->serial ? p->serial : "");
	snprintf(j->shared, sizeof j->shared, "%s", p->shared ? p->shared : "");
	snprintf(j->sys_card, sizeof j->sys_card, "%s", p->sys_card ? p->sys_card : "");
	snprintf(j->sys_roms, sizeof j->sys_roms, "%s", p->sys_roms ? p->sys_roms : "");
	j->p = (st2_paths){ j->card, j->serial, j->shared, j->sys_card, j->sys_roms, p->own_fs };
	j->sp = (st_paths){ j->card, j->card, j->shared, j->card, p->own_fs };
	j->use_cache = true;
	return j;
}

static const system_cfg *cfg_of(const systems_cfg *cfg, const char *tag)
{
	for (int i = 0; cfg && i < cfg->count; i++)
		if (!strcmp(cfg->systems[i].tag, tag)) return &cfg->systems[i];
	return NULL;
}

/* The plan of one game's copy on the second card: Delete Game's plan for
 * it there (src/gamedel.h), held against every other game in its folder
 * on that card, then only what is in that folder: its file or its own
 * folder, a disc set's tracks, its art in .media beside it. What the plan
 * would take elsewhere - its saves, its states, which are the system card's
 * copy's too - is never in it. False when Delete Game refuses it. */
static bool copy_plan(const char *root, const card2_shelf *sh, const systems_cfg *cfg, int bi,
                      const char *saves, const char *states, gd_other *others, gd_plan *plan)
{
	const game_entry *e = &sh->both.items[bi];
	const system_cfg *sc = cfg_of(cfg, sh->tag);
	gd_card card = { root, saves, states, NULL, false };
	gd_game g = { sh->folder, sh->tag, sc ? sc->core : "", sh->exts, e->file, e->name, e->dir };
	char mine[PATH_MAX_ST];
	size_t ml;
	int no = 0, k, keep = 0;

	for (k = 0; k < sh->list.count; k++)
		others[no++] = (gd_other){ sh->folder, sh->list.items[k].file, sh->list.items[k].name, sh->hooked,
		                           sh->list.items[k].dir };
	for (k = 0; k < sh->both.count; k++)
		if (k != bi)
			others[no++] = (gd_other){ sh->folder, sh->both.items[k].file, sh->both.items[k].name, sh->hooked,
			                           sh->both.items[k].dir };
	if (!gd_plan_make(&card, &g, others, no, plan)) return false;
	if (snprintf(mine, sizeof mine, "%s/%s/", root, sh->folder) >= (int)sizeof mine) return false;
	ml = strlen(mine);
	for (k = 0; k < plan->n; k++) {
		if (strncmp(plan->path[k], mine, ml)) continue;
		if (keep != k) {
			memcpy(plan->path[keep], plan->path[k], sizeof plan->path[keep]);
			plan->kind[keep] = plan->kind[k];
		}
		keep++;
	}
	plan->n = keep;
	return true;
}

/* ---- a copy on the second card, held to it ----------------------------------
 *
 * The second card can be ext4, so it can hold links, and a link can point
 * at the system card: a games folder that is a link to the system card's
 * Roms/PlayStation lists the system card's own games, every one "on both
 * cards", and a delete through it would take the person's only copy. So a
 * copy is counted and deleted only as the card itself holds it: each of its
 * files reached from the card's root with no link on the way
 * (src/pathat.h), on the card's own filesystem, and never the same file as
 * its twin on the system card (the same path under the system card's folder
 * for the system), by device and inode. A delete names the file in its
 * opened folder (unlinkat), never by a path. */

typedef struct {
	int fd;                     /* the card's mount, from at_root */
	dev_t dev;                  /* its filesystem */
	char games[PATH_MAX_ST];    /* its games root under the mount: "roms", "" */
	const char *root;           /* the same as a path: the plan's paths begin with it */
	const char *sys_roms;       /* the system card's Roms/ */
} c2_card;

static bool c2_open(c2_card *k, const char *mount, const char *root, const char *sys_roms)
{
	struct stat st;

	memset(k, 0, sizeof *k);
	k->fd = at_root(mount);
	if (k->fd < 0 || fstat(k->fd, &st) != 0) {
		if (k->fd >= 0) close(k->fd);
		k->fd = -1;
		return false;
	}
	k->dev = st.st_dev;
	k->root = root;
	k->sys_roms = sys_roms;
	card2_root_shown(root, mount, k->games, sizeof k->games);
	return true;
}

/* Whether a shelf's folder is the card's own: reached from its root with
 * no link on the way. A folder that is a link (to the system card, or
 * anywhere) is no system of the card's: no row, nothing counted, nothing
 * deleted. */
static bool c2_folder_own(const c2_card *k, const char *folder)
{
	char rel[PATH_MAX_ST];
	int fd;

	if (snprintf(rel, sizeof rel, "%s%s%s", k->games, k->games[0] ? "/" : "", folder) >= (int)sizeof rel)
		return false;
	if ((fd = at_dir(k->fd, rel, false)) < 0) return false;
	close(fd);
	return true;
}

/* One path of a game copy's plan, held to the card: its folder opened from
 * the card's root with no link on the way (*pfd) and its name there (*leaf,
 * in `rel`), its lstat; a file or a folder on the card's own filesystem,
 * and not its twin on the system card. For the game's own files (`own`) the
 * twin must be there: without it this copy is the only one. */
static bool copy_held(const c2_card *k, const card2_shelf *sh, const char *path, bool own,
                      char *rel, size_t rn, int *pfd, const char **leaf, struct stat *st)
{
	char twin[PATH_MAX_ST];
	size_t rl = strlen(k->root), fl = strlen(sh->folder);
	const char *under;
	struct stat ts;

	*pfd = -1;
	if (strncmp(path, k->root, rl) || path[rl] != '/' || strncmp(path + rl + 1, sh->folder, fl) ||
	    path[rl + 1 + fl] != '/')
		return false;
	under = path + rl + 1 + fl + 1;
	if (snprintf(rel, rn, "%s%s%s/%s", k->games, k->games[0] ? "/" : "", sh->folder, under) >= (int)rn ||
	    snprintf(twin, sizeof twin, "%s/%s/%s", k->sys_roms, sh->sys_folder, under) >= (int)sizeof twin)
		return false;
	if ((*pfd = at_parent(k->fd, rel, false, leaf)) < 0) return false;
	if (fstatat(*pfd, *leaf, st, AT_SYMLINK_NOFOLLOW) != 0 || st->st_dev != k->dev ||
	    !(S_ISREG(st->st_mode) || S_ISDIR(st->st_mode)) ||
	    (stat(twin, &ts) == 0 ? ts.st_dev == st->st_dev && ts.st_ino == st->st_ino : own)) {
		close(*pfd);
		*pfd = -1;
		return false;
	}
	return true;
}

/* Everything in an opened folder of the card: its plain files' clusters
 * and its folders', nothing of another filesystem, and nothing else (a
 * link, a FIFO, a device node) followed, opened, counted or deleted; with
 * `go`, deleted as it is counted */
static unsigned long long tree_at(int fd, dev_t dev, bool go, int depth)
{
	unsigned long long sum = 0;
	int dfd = fcntl(fd, F_DUPFD_CLOEXEC, 0);
	struct dirent *e;
	DIR *d;

	if (dfd < 0) return 0;
	if (depth > 16 || !(d = fdopendir(dfd))) {
		close(dfd);
		return 0;
	}
	while ((e = readdir(d))) {
		struct stat st;

		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
		if (fstatat(fd, e->d_name, &st, AT_SYMLINK_NOFOLLOW) != 0 || st.st_dev != dev) continue;
		if (S_ISDIR(st.st_mode)) {
			int sub = openat(fd, e->d_name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);

			if (sub < 0) continue;
			sum += tree_at(sub, dev, go, depth + 1);
			close(sub);
			if (go) unlinkat(fd, e->d_name, AT_REMOVEDIR);
		} else if (!S_ISREG(st.st_mode)) {
			/* a link, a FIFO, a device node: never opened, counted or
			 * deleted, so the folder stays with it */
			continue;
		} else if (!go || unlinkat(fd, e->d_name, 0) == 0) {
			sum += alloc_of(&st);
		}
	}
	closedir(d);
	return sum;
}

/* Its art: a plan path in the system's .media, which can be on the second
 * card alone */
static bool copy_art(const c2_card *k, const card2_shelf *sh, const char *path)
{
	size_t rl = strlen(k->root), fl = strlen(sh->folder);

	return strlen(path) > rl + fl + 2 && !strncmp(path + rl + 1 + fl + 1, ".media/", 7);
}

/* A game's copy on the second card counted (`go` false) or deleted: every
 * path of its plan held to the card (copy_held), and the game's own files
 * all of them or none (one whose twin is not on the system card keeps the
 * whole copy where it is). The bytes counted or given back; *whole when the
 * game's own files were all held (and, deleted, all went). */
static unsigned long long copy_at(const c2_card *k, const card2_shelf *sh, const gd_plan *plan, bool go,
                                  bool *whole)
{
	char rel[PATH_MAX_ST];
	unsigned long long sum = 0;
	const char *leaf;
	struct stat st;
	int i, pfd, own_n = 0;

	*whole = false;
	for (i = 0; i < plan->n; i++) {
		if (plan->kind[i] == GD_EMPTY_DIR || copy_art(k, sh, plan->path[i])) continue;
		if (!copy_held(k, sh, plan->path[i], true, rel, sizeof rel, &pfd, &leaf, &st)) return 0;
		close(pfd);
		own_n++;
	}
	if (!own_n) return 0;
	*whole = true;
	for (i = 0; i < plan->n; i++) {
		bool own = !copy_art(k, sh, plan->path[i]) && plan->kind[i] != GD_EMPTY_DIR;
		unsigned long long b = 0;

		if (!copy_held(k, sh, plan->path[i], own, rel, sizeof rel, &pfd, &leaf, &st)) {
			if (own) *whole = false;
			continue;
		}
		if (plan->kind[i] == GD_EMPTY_DIR) {
			/* a folder the copy leaves empty, only when it is */
			if (go && S_ISDIR(st.st_mode)) unlinkat(pfd, leaf, AT_REMOVEDIR);
		} else if (S_ISDIR(st.st_mode)) {
			int sub = plan->kind[i] == GD_TREE
			          ? openat(pfd, leaf, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC) : -1;

			if (sub >= 0) {
				b = tree_at(sub, k->dev, go, 0);
				close(sub);
				if (go && unlinkat(pfd, leaf, AT_REMOVEDIR) != 0 && own) *whole = false;
			}
		} else if (!go) {
			b = alloc_of(&st);
		} else if (unlinkat(pfd, leaf, 0) == 0) {
			b = alloc_of(&st);
		} else if (own) {
			*whole = false;
		}
		sum += b;
		close(pfd);
	}
	return sum;
}

static gd_other *others_for(const card2_listing *l)
{
	int most = 1;

	for (int i = 0; i < l->count; i++)
		if (l->shelves[i].list.count + l->shelves[i].both.count > most)
			most = l->shelves[i].list.count + l->shelves[i].both.count;
	return malloc((size_t)most * sizeof(gd_other));
}

/* The second card's systems and its copies of the system card's games,
 * read from both cards now (src/card2lib.h), into the store. False when
 * the card cannot be read, or the walk was asked to end. */
/* Whether the listing could not read the folder `folder` (a name under its
 * games root) */
static bool unread_has(const card2_listing *l, const char *folder)
{
	for (int i = 0; i < l->unread_n; i++)
		if (!strcmp(l->unread[i], folder)) return true;
	return false;
}

static bool list_read(st_store *w, const job2 *j)
{
	char root[PATH_MAX_ST], shown[PATH_MAX_ST], saves[PATH_MAX_ST], states[PATH_MAX_ST];
	char unread[ST2_UNREAD][ST_FOLDER];
	card2_listing l;
	gd_plan *plan = NULL;
	gd_other *others = NULL;
	unsigned long long both = 0;
	int both_games = 0, i, k, n = 0, nu = 0;
	st2_sys got[ST_MAX_SYS];

	c2_card card;

	if (!card2_games_root(j->p.card, root, sizeof root)) return false;
	if (!card2_listing_read(j->cfg, j->p.sys_roms, root, &l)) return false;
	if (!c2_open(&card, j->p.card, root, j->p.sys_roms)) {
		card2_listing_free(&l);
		return false;
	}
	card2_root_shown(root, j->p.card, shown, sizeof shown);
	/* Its folders that cannot be read, the listing's own list (so the
	 * library and this page say the same): by name, the games root by its
	 * own ("roms", or "/" for the card's top). A name too long to keep
	 * whole is counted and not named. */
	for (i = 0; i < l.unread_n && nu < ST2_UNREAD; i++) {
		const char *name = l.unread[i][0] ? l.unread[i] : shown[0] ? shown : "/";

		if (snprintf(unread[nu], sizeof unread[nu], "%s", name) < (int)sizeof unread[nu]) nu++;
	}
	snprintf(saves, sizeof saves, "%s/Saves", j->p.sys_card);
	snprintf(states, sizeof states, "%s/.zyperos", j->p.shared);
	if (l.both > 0) {
		plan = malloc(sizeof *plan);
		others = others_for(&l);
	}
	for (i = 0; i < l.count && !w->cancel; i++) {
		const card2_shelf *sh = &l.shelves[i];
		char folder[ST_FOLDER];
		bool dup = false;

		/* A folder that is not the card's own (a link) has no row, and
		 * one that cannot be read has its own (Cannot Be Read): never a
		 * system's row with nothing in it */
		if (!c2_folder_own(&card, sh->folder) || unread_has(&l, sh->folder)) continue;
		/* A folder or a system whose name is too long to keep whole has no
		 * row: cut short, it would be another folder's */
		if ((shown[0] ? snprintf(folder, sizeof folder, "%s/%s", shown, sh->folder)
		              : snprintf(folder, sizeof folder, "%s", sh->folder)) >= (int)sizeof folder)
			continue;
		/* One folder, one row: two systems read from the same one (their
		 * EmulationStation names meet) are counted once */
		for (k = 0; k < n; k++) dup = dup || !strcmp(got[k].folder, folder);
		if (!dup && n < ST_MAX_SYS &&
		    snprintf(got[n].system, sizeof got[n].system, "%s", sh->sys_folder) < (int)sizeof got[n].system) {
			snprintf(got[n].folder, sizeof got[n].folder, "%s", folder);
			got[n].count = sh->list.count + sh->both.count;
			n++;
		}
		for (k = 0; k < sh->both.count && plan && others && !w->cancel; k++) {
			bool whole;
			unsigned long long b;

			if (!copy_plan(root, sh, j->cfg, k, saves, states, others, plan)) continue;
			b = copy_at(&card, sh, plan, false, &whole);
			if (whole) {
				both += b;
				both_games++;
			}
		}
	}
	free(plan);
	free(others);
	close(card.fd);
	k = l.unread_n;
	card2_listing_free(&l);
	if (w->cancel) return false;
	memcpy(w->s2, got, (size_t)n * sizeof *got);
	w->ns2 = n;
	memcpy(w->unread, unread, (size_t)nu * sizeof *unread);
	w->unread_n = k;
	w->both = both;
	w->both_games = both_games;
	w->have_s2 = true;
	return true;
}

/* The second card's numbers, from the cache alone with `trust`, else from
 * the card: its media folders, then each system's folder and its art */
static bool measure2(st_store *w, const job2 *j, st_card *c, bool trust, bool force, bool live)
{
	char path[PATH_MAX_ST];
	bool cut = false;
	tsum ts;
	int i;

	if (!trust) {
		card_size(j->p.card, c);
		/* Its other partitions are the card's, and Other's: nothing of the
		 * system's is beside them */
		c->partitions = 0;
	}
	for (i = 0; i < w->ns2; i++) {
		memset(&c->sys[i], 0, sizeof c->sys[i]);
		snprintf(c->sys[i].folder, sizeof c->sys[i].folder, "%s", w->s2[i].folder);
		snprintf(c->sys[i].system, sizeof c->sys[i].system, "%s", w->s2[i].system);
		c->sys[i].count = w->s2[i].count;
	}
	c->nsys = w->ns2;
	c->both = w->both;
	c->both_games = w->both_games;
	c->unread_n = w->unread_n;
	memcpy(c->unread, w->unread, sizeof c->unread);
	c->bgm = c->bios = c->zyperos = c->emulators = c->saves = c->states = 0;
	c->nbgm = 0;
	snprintf(path, sizeof path, "%s/Music", j->p.card);
	c->music = root_bytes(w, path, trust, force, &cut, &ts);
	c->nmusic = ts.audio_n;
	snprintf(path, sizeof path, "%s/Videos", j->p.card);
	c->videos = root_bytes(w, path, trust, force, &cut, &ts);
	c->nvideos = ts.video_n;
	snprintf(path, sizeof path, "%s/Audiobooks", j->p.card);
	c->books = root_bytes(w, path, trust, force, &cut, NULL);
	c->nbooks = books_in(w, path);
	if (cut) return false;
	if (live && !c->measured) { st_totals(c); publish(w, c); }
	for (i = 0; i < c->nsys; i++) {
		st_sys *s = &c->sys[i];
		tsum t = { 0 };

		snprintf(path, sizeof path, "%s/%s", j->p.card, s->folder);
		if (!walk(w, path, true, trust, force, &t)) return false;
		s->games = t.bytes;
		s->ds_copies = ds_copies_of(w, path);
		memset(&t, 0, sizeof t);
		snprintf(path, sizeof path, "%s/%s/.media", j->p.card, s->folder);
		if (!walk(w, path, false, trust, force, &t)) return false;
		s->snaps = t.video;
		s->covers = t.bytes - t.video;
		if (live && !c->measured) { st_totals(c); publish(w, c); }
	}
	c->at[0] = '\0';
	c->at_done = c->at_total = 0;
	st_totals(c);
	return true;
}

/* The second card's walks ended (st2_walks) */
static atomic_uint g_walks2;

static void refresh2(st_store *w, const job2 *j)
{
	st_card c;
	bool done, use_cache = st2_cache_name(j->p.serial, w->cache_name, sizeof w->cache_name);

	snprintf(w->card_root, sizeof w->card_root, "%s", j->p.card);
	w->listed = 0;
	pthread_mutex_lock(&g_mu);
	c = w->pub;
	pthread_mutex_unlock(&g_mu);
	if (use_cache && j->use_cache && !w->cache_read) {
		w->cache_read = true;
		if (cache_read(w, &j->sp) && w->have_s2) {
			st_card t;

			memset(&t, 0, sizeof t);
			card_size(j->p.card, &t);
			t.partitions = 0;
			c = t;
			if (measure2(w, j, &c, true, false, false)) {
				c.measured = true;
				c.walking = true;
				publish(w, &c);
			}
		}
	}
	if (!c.measured) {
		card_size(j->p.card, &c);
		c.partitions = 0;
	}
	c.walking = true;
	publish(w, &c);
	/* Every folder of it walked from its own root, no link followed: it
	 * can be ext4, and a link can point at the system card */
	w->root_fd = at_root(j->p.card);
	w->at = true;
	done = w->root_fd >= 0 && list_read(w, j) && measure2(w, j, &c, false, false, true);
	if (done && j->p.own_fs && w->have_prev &&
	    (c.cat[STC_OTHER] > w->other_prev + ST_UNEXPLAINED || w->other_prev > c.cat[STC_OTHER] + ST_UNEXPLAINED)) {
		fprintf(stderr, "storage: the second card's Other moved %llu to %llu; listing every folder again\n",
		        w->other_prev, c.cat[STC_OTHER]);
		done = measure2(w, j, &c, false, true, true);
	}
	if (done) {
		prune(w);
		w->other_prev = c.cat[STC_OTHER];
		w->have_prev = true;
		c.measured = true;
	}
	if (w->root_fd >= 0) close(w->root_fd);
	w->root_fd = -1;
	w->at = false;
	c.walking = false;
	publish(w, &c);
	if (use_cache && j->use_cache) cache_write(w, &j->sp);
	/* Ended, after its numbers are published: st2_walks moves */
	if (!w->cancel) atomic_fetch_add(&g_walks2, 1);
}

#ifdef ZYPEROS_DESK
/* The walk of the second card held at its beginning while the file
 * ZYPEROS_STORAGE_HOLD names is there, or until it is stopped: the card
 * pulled out while it is read, at no chance of the walk ending first
 * (tools/storage-walk-check.py) */
static void walk_held(const st_store *w)
{
	const char *hold = getenv("ZYPEROS_STORAGE_HOLD");

	while (hold && *hold && !w->cancel && !access(hold, F_OK)) usleep(5000);
}
#endif

static void *worker2(void *arg)
{
	job2 *j = arg;
	st_store *w = j->w;

	walk_behind();
#ifdef ZYPEROS_DESK
	walk_held(w);
#endif
	refresh2(w, j);
	job2_free(j);
	walk_done(w);
	return NULL;
}

/* Another card in the slot than the store last measured: its numbers are
 * not this one's */
static void store_for(st_store *w, const char *serial)
{
	char name[64];

	st2_cache_name(serial, name, sizeof name);
	if (strcmp(name, w->cache_name)) {
		store_reset(w);
		snprintf(w->cache_name, sizeof w->cache_name, "%s", name);
	}
}

void st2_refresh(const st2_paths *p, const systems_cfg *cfg)
{
	st_store *w = SEC_STORE;
	job2 *j;

	walk_stop(SYS_STORE);
	if (!walk_free(w)) return;
	store_for(w, p->serial);
	if (!(j = job2_make(w, p, cfg))) return;
	if (!walk_start(w, worker2, j)) job2_free(j);
}

void st2_stop(void)
{
	walk_stop(SEC_STORE);
}

unsigned st2_walks(void)
{
	return atomic_load(&g_walks2);
}

int st2_listed(void)
{
	return SEC_STORE->listed;
}

void st2_snapshot(st_card *out)
{
	pthread_mutex_lock(&g_mu);
	*out = SEC_STORE->pub;
	pthread_mutex_unlock(&g_mu);
}

void st2_reset(void)
{
	store_reset(SEC_STORE);
	SEC_STORE->cache_name[0] = '\0';
}

void st2_measure_now(const st2_paths *p, const systems_cfg *cfg, bool use_cache)
{
	st_store *w = SEC_STORE;
	job2 *j;

	walk_stop(SYS_STORE);
	walk_stop(w);
	store_for(w, p->serial);
	if (!(j = job2_make(w, p, cfg))) return;
	j->use_cache = use_cache;
	refresh2(w, j);
	job2_free(j);
}

unsigned long long st2_delete_both(const st2_paths *p, const systems_cfg *cfg, int *games)
{
	char root[PATH_MAX_ST], saves[PATH_MAX_ST], states[PATH_MAX_ST];
	card2_listing l;
	gd_plan *plan;
	gd_other *others;
	c2_card card;
	unsigned long long sum = 0;

	*games = 0;
	if (!card2_games_root(p->card, root, sizeof root) || !card2_listing_read(cfg, p->sys_roms, root, &l))
		return 0;
	if (!c2_open(&card, p->card, root, p->sys_roms)) {
		card2_listing_free(&l);
		return 0;
	}
	snprintf(saves, sizeof saves, "%s/Saves", p->sys_card);
	snprintf(states, sizeof states, "%s/.zyperos", p->shared);
	plan = malloc(sizeof *plan);
	others = others_for(&l);
	for (int i = 0; i < l.count && plan && others; i++) {
		const card2_shelf *sh = &l.shelves[i];

		/* a folder that is a link is no system of the card's */
		if (!c2_folder_own(&card, sh->folder)) continue;
		for (int k = 0; k < sh->both.count; k++) {
			bool whole;
			unsigned long long b;

			if (!copy_plan(root, sh, cfg, k, saves, states, others, plan)) {
				fprintf(stderr, "storage: both cards: %s/%s kept: Delete Game refuses it (%d)\n", sh->folder,
				        sh->both.items[k].file, (int)plan->why);
				continue;
			}
			b = copy_at(&card, sh, plan, true, &whole);
			sum += b;
			if (whole) (*games)++;
			else fprintf(stderr, "storage: both cards: %s/%s kept: not the card's own copy, or not all of "
			             "it went\n", sh->folder, sh->both.items[k].file);
		}
	}
	free(plan);
	free(others);
	close(card.fd);
	card2_listing_free(&l);
	return sum;
}

/* ---- the recommendations' work --------------------------------------------- */

unsigned long long st_delete_unused_art(const st_paths *p, const st_systems *s,
                                        const st_game_in *games, int n, int *files)
{
	unsigned long long sum = 0;
	int i;

	*files = 0;
	for (i = 0; i < s->n; i++) {
		int nn, cv = 0, sn = 0;
		const char **names = names_of(s->folders[i], games, n, &nn, NULL);

		sum += unused_art(p->roms, s->folders[i], names, nn, true, &cv, &sn);
		*files += cv + sn;
		free(names);
	}
	return sum;
}

unsigned long long st_delete_old_states(const st_paths *p, const st_systems *s,
                                        const st_game_in *games, int n, long now, int *games_out)
{
	unsigned long long sum = 0;
	int i, b;

	*games_out = 0;
	for (i = 0; i < s->n; i++) {
		char dir[PATH_MAX_ST];
		int nb;
		sbase *v;
		DIR *d;
		struct dirent *e;

		if (snprintf(dir, sizeof dir, "%s/.zyperos/%s", p->shared, s->folders[i]) >= (int)sizeof dir) continue;
		/* Listed now, with each file's own time: the rule is held to the card
		 * as it is at this moment, not as the cache last saw it */
		if (!(v = list_bases(dir, &nb))) continue;
		for (b = 0; b < nb; b++) {
			if (!base_old(&v[b], s->folders[i], games, n, now)) { v[b].bytes = 0; continue; }
			(*games_out)++;
		}
		if ((d = opendir(dir))) {
			while ((e = readdir(d))) {
				char path[PATH_MAX_ST], base[PATH_MAX_ST];
				struct stat st;
				size_t bl = state_base_len(e->d_name);
				int at;

				if (!bl || e->d_name[0] == '.') continue;
				snprintf(base, sizeof base, "%.*s", (int)bl, e->d_name);
				if ((at = base_index(v, nb, base)) < 0 || v[at].bytes == 0) continue;
				if (snprintf(path, sizeof path, "%s/%s", dir, e->d_name) >= (int)sizeof path) continue;
				if (lstat(path, &st) != 0 || !S_ISREG(st.st_mode)) continue;
				if ((long)st.st_mtime >= now - ST_OLD_S) continue;
				if (unlink(path) == 0) sum += alloc_of(&st);
			}
			closedir(d);
		}
		for (b = 0; b < nb; b++) free(v[b].name);
		free(v);
	}
	return sum;
}

int st_orphans(st_orphan *out, int max)
{
	st_store *w = SYS_STORE;
	int n;

	pthread_mutex_lock(&g_mu);
	n = w->norph < max ? w->norph : max;
	memcpy(out, w->orph, (size_t)n * sizeof *out);
	pthread_mutex_unlock(&g_mu);
	return n;
}

/* A folder and everything in it, never following a link; the bytes it held */
static unsigned long long tree_remove(const char *dir, int depth)
{
	unsigned long long sum = 0;
	DIR *d;
	struct dirent *e;

	if (depth > 16 || !(d = opendir(dir))) return 0;
	while ((e = readdir(d))) {
		char p[PATH_MAX_ST];
		struct stat st;

		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
		if (snprintf(p, sizeof p, "%s/%s", dir, e->d_name) >= (int)sizeof p) continue;
		if (lstat(p, &st) != 0) continue;
		if (S_ISDIR(st.st_mode)) sum += tree_remove(p, depth + 1);
		else if (unlink(p) == 0) sum += alloc_of(&st);
	}
	closedir(d);
	rmdir(dir);
	return sum;
}

unsigned long long st_delete_port_folder(const st_paths *p, const st_systems *s,
                                         const st_game_in *games, int n, const char *folder)
{
	char dir[PATH_MAX_ST], sub[PATH_MAX_ST], (*claimed)[PI_NAME];
	struct stat st;
	unsigned long long b;
	int nc;

	char real[PI_NAME];

	if (!s->ports || !folder || !folder[0]) return 0;
	snprintf(dir, sizeof dir, "%s/%s", p->roms, s->ports);
	/* By the listing's own name, and PortMaster's never (src/portinfo.h) */
	if (!pi_real_folder(dir, folder, real, sizeof real) || pi_runtime(real)) return 0;
	if (snprintf(sub, sizeof sub, "%s/%s", dir, real) >= (int)sizeof sub) return 0;
	if (lstat(sub, &st) != 0 || !S_ISDIR(st.st_mode)) return 0;
	/* Held to the shelf as it is now: a script that names it makes it a
	 * port's, and it stays */
	if (!(claimed = malloc(PI_MAX * sizeof *claimed))) return 0;
	nc = ports_claimed(dir, games, n, s->ports, claimed, PI_MAX);
	b = claimed_by(claimed, nc, real) ? 0 : tree_remove(sub, 0);
	free(claimed);
	return b;
}

int st_media_items(st_media_kind k, st_media **out)
{
	st_store *w = SYS_STORE;
	int n;

	*out = NULL;
	if (k < 0 || k >= STM_KINDS) return 0;
	pthread_mutex_lock(&g_mu);
	n = w->nmedia[k];
	if (n > 0 && (*out = malloc((size_t)n * sizeof **out))) memcpy(*out, w->media[k], (size_t)n * sizeof **out);
	else n = 0;
	pthread_mutex_unlock(&g_mu);
	return n;
}

unsigned long long st_delete_media(const st_paths *p, st_media_kind k, const char *rel)
{
	st_store *w = SYS_STORE;
	char path[PATH_MAX_ST];
	const char *c;
	struct stat st;
	unsigned long long b = 0;
	int i, parts = 0;

	if (!rel || !rel[0] || k < 0 || k >= STM_KINDS) return 0;
	/* One or two names, none of them hidden, ".." or empty */
	for (c = rel; *c; ) {
		const char *slash = strchr(c, '/');
		size_t len = slash ? (size_t)(slash - c) : strlen(c);

		if (!len || c[0] == '.' || ++parts > 2) return 0;
		c += len + (slash ? 1 : 0);
		if (slash && !*c) return 0;
	}
	if (snprintf(path, sizeof path, "%s/%s/%s", p->card, st_media_root(k), rel) >= (int)sizeof path) return 0;
	/* Only what the walk found and listed: a path no item names exactly,
	 * whatever it is, is never deleted */
	{
		bool known = false;

		pthread_mutex_lock(&g_mu);
		for (i = 0; i < w->nmedia[k] && !known; i++)
			known = !strcmp(w->media[k][i].rel, rel);
		pthread_mutex_unlock(&g_mu);
		if (!known) return 0;
	}
	/* Neither it nor the folder it is in may be a link */
	if (parts == 2) {
		char up[PATH_MAX_ST];

		snprintf(up, sizeof up, "%s/%s/%.*s", p->card, st_media_root(k),
		         (int)(strchr(rel, '/') - rel), rel);
		if (lstat(up, &st) != 0 || !S_ISDIR(st.st_mode)) return 0;
	}
	if (lstat(path, &st) != 0) return 0;
	if (S_ISDIR(st.st_mode)) b = tree_remove(path, 0);
	else if (S_ISREG(st.st_mode) && unlink(path) == 0) b = alloc_of(&st);
	if (!b) return 0;

	/* Out of the numbers now: the item, its root's bytes, the card's room */
	pthread_mutex_lock(&g_mu);
	for (i = 0; i < w->nmedia[k]; i++)
		if (!strcmp(w->media[k][i].rel, rel)) {
			unsigned long long *root = k == STM_MUSIC ? &w->pub.music : k == STM_VIDEOS ? &w->pub.videos
			                                                                           : &w->pub.books;
			int *count = k == STM_MUSIC ? &w->pub.nmusic : k == STM_VIDEOS ? &w->pub.nvideos : &w->pub.nbooks;
			int gone = k != STM_BOOKS ? w->media[k][i].count : w->media[k][i].parent[0] ? 0 : 1;

			*root = *root > b ? *root - b : 0;
			*count = *count > gone ? *count - gone : 0;
			w->pub.free += b;
			if (w->pub.free > w->pub.total) w->pub.free = w->pub.total;
			memmove(&w->media[k][i], &w->media[k][i + 1], (size_t)(w->nmedia[k] - i - 1) * sizeof w->media[k][i]);
			w->nmedia[k]--;
			st_totals(&w->pub);
			w->pub.gen++;
			break;
		}
	pthread_mutex_unlock(&g_mu);
	return b;
}

/* ---- the lists' orders ----------------------------------------------------- */

static int item_cmp(const st_item *x, const st_item *y, st_sort mode)
{
	int byname = x->title && y->title ? strcasecmp(x->title, y->title) : 0;

	if (mode == ST_SORT_AZ && byname) return byname;
	if (mode == ST_SORT_LAST && x->last != y->last) return x->last > y->last ? -1 : 1;
	if (x->sized != y->sized) return x->sized ? -1 : 1;
	if (x->bytes != y->bytes) return x->bytes > y->bytes ? -1 : 1;
	if (byname) return byname;
	if (x->kind != y->kind) return x->kind < y->kind ? -1 : 1;
	return x->index < y->index ? -1 : x->index > y->index;
}

/* A merge sort, as qsort carries no mode to its comparator and a list of
 * three thousand arcade games is too long for anything slower */
bool st_sort_items(st_item *v, int n, st_sort mode)
{
	st_item *t;
	int w, lo;

	if (!v || n < 2) return true;
	if (!(t = malloc((size_t)n * sizeof *t))) return false;
	for (w = 1; w < n; w *= 2) {
		for (lo = 0; lo < n; lo += 2 * w) {
			int mid = lo + w < n ? lo + w : n, hi = lo + 2 * w < n ? lo + 2 * w : n;
			int a = lo, b = mid, o = lo;

			while (a < mid && b < hi) t[o++] = item_cmp(&v[b], &v[a], mode) < 0 ? v[b++] : v[a++];
			while (a < mid) t[o++] = v[a++];
			while (b < hi) t[o++] = v[b++];
		}
		memcpy(v, t, (size_t)n * sizeof *v);
	}
	free(t);
	return true;
}

st_sort st_sort_next(st_sort mode, bool has_last)
{
	st_sort next = (st_sort)(((int)mode + 1) % ST_SORTS);

	if (next == ST_SORT_LAST && !has_last) next = ST_SORT_SIZE;
	if (mode < 0 || mode >= ST_SORTS) next = ST_SORT_SIZE;
	return next;
}

/* ---- the DS copies' delete --------------------------------------------------- */

static bool ds_copy_name(const char *n)
{
	size_t l = strlen(n);

	return n[0] != '.' &&
	       ((l > 4 && ends_ci(n, l, ".nds")) || (l > 8 && ends_ci(n, l, ".nds.tag")) ||
	        (l > 9 && ends_ci(n, l, ".nds.part")));
}

/* One .dsperate: its copies, tags and leftovers, then itself if empty */
static unsigned long long ds_clear(const char *dir, int *files)
{
	unsigned long long sum = 0;
	struct dirent *e;
	struct stat st;
	DIR *d;

	if (lstat(dir, &st) != 0 || !S_ISDIR(st.st_mode) || !(d = opendir(dir))) return 0;
	while ((e = readdir(d))) {
		char p[PATH_MAX_ST];

		if (!ds_copy_name(e->d_name)) continue;
		if (snprintf(p, sizeof p, "%s/%s", dir, e->d_name) >= (int)sizeof p) continue;
		if (lstat(p, &st) != 0 || !S_ISREG(st.st_mode) || unlink(p) != 0) continue;
		sum += alloc_of(&st);
		if (ends_ci(e->d_name, strlen(e->d_name), ".nds")) (*files)++;
	}
	closedir(d);
	rmdir(dir);
	return sum;
}

unsigned long long st_delete_ds_copies(const st_paths *p, const st_systems *s, int *files)
{
	unsigned long long sum = 0;
	int i;

	*files = 0;
	for (i = 0; i < s->n; i++) {
		char top[PATH_MAX_ST], dir[PATH_MAX_ST];
		struct dirent *e;
		struct stat st;
		DIR *d;

		if (snprintf(top, sizeof top, "%s/%s", p->roms, s->folders[i]) >= (int)sizeof top) continue;
		if (lstat(top, &st) != 0 || !S_ISDIR(st.st_mode)) continue;
		if (snprintf(dir, sizeof dir, "%s/" DSC_DIR, top) < (int)sizeof dir) sum += ds_clear(dir, files);
		if (!(d = opendir(top))) continue;
		while ((e = readdir(d))) {
			char sub[PATH_MAX_ST];

			if (e->d_name[0] == '.') continue;
			if (snprintf(sub, sizeof sub, "%s/%s", top, e->d_name) >= (int)sizeof sub) continue;
			if (lstat(sub, &st) != 0 || !S_ISDIR(st.st_mode)) continue;
			if (snprintf(dir, sizeof dir, "%s/" DSC_DIR, sub) < (int)sizeof dir) sum += ds_clear(dir, files);
		}
		closedir(d);
	}
	return sum;
}
