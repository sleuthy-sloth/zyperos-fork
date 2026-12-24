/* SPDX-License-Identifier: GPL-3.0-only */
/* See card2lib.h. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "card2lib.h"
#include "card2io.h"
#include "folderpick.h"
#include "portinfo.h"
#include "sheet.h"
#include "i18n.h"

#include <dirent.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#ifdef __APPLE__
#include <sys/sysctl.h>
#include <sys/time.h>
#endif
#include <time.h>

/* MP4's shelf's tag (src/mp4keys.h, which this half does not link) */
#define CARD2_MP4_TAG "MP4"

static unsigned ms_now(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (unsigned)(t.tv_sec * 1000u + (unsigned)(t.tv_nsec / 1000000));
}

/* The bytes of a file, or of a folder and everything in it, its links not
 * followed: on the second card with no link on the way (src/card2io.h) */
static unsigned long long tree_bytes(const char *path, int depth)
{
	struct stat st;
	unsigned long long sum = 0;
	DIR *d;
	struct dirent *e;

	if (card2io_stat(path, &st) != 0) return 0;
	if (!S_ISDIR(st.st_mode)) return S_ISREG(st.st_mode) ? (unsigned long long)st.st_size : 0;
	if (depth > LIB_DEPTH || !(d = card2io_opendir(path))) return 0;
	while ((e = readdir(d))) {
		char sub[LIB_PATH * 2];

		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
		snprintf(sub, sizeof sub, "%s/%s", path, e->d_name);
		sum += tree_bytes(sub, depth + 1);
	}
	closedir(d);
	return sum;
}

/* What a game's copy is on a card: its own folder, for a game that is a
 * folder (a disc set's, a hooked shelf's), else its file. `file` is the
 * launch path in the system's folder, `dir` the bytes of it that are only
 * folders it is kept in (game_entry.dir). */
static void copy_path(const char *root, const char *folder, const char *file, unsigned dir,
                      char *out, size_t n)
{
	const char *own = file + (dir < strlen(file) ? dir : 0), *slash;

	if (*own == '/') own++;
	slash = strchr(own, '/');
	if (slash)
		snprintf(out, n, "%s/%s/%.*s", root, folder, (int)(slash - file), file);
	else
		snprintf(out, n, "%s/%s/%s", root, folder, file);
}

/* Whether the system card has this game: the same launch path under its
 * folder for the system. A stat, so it needs no shelf; on the exFAT system
 * card in any case, as everything there is. */
static bool on_system_card(const char *sys_roms, const char *sys_folder, const char *file)
{
	char path[LIB_PATH * 3];
	struct stat st;

	snprintf(path, sizeof path, "%s/%s/%s", sys_roms, sys_folder, file);
	return stat(path, &st) == 0;
}

static bool list_push(game_list *l, int *cap, const game_entry *e)
{
	if (l->count == *cap) {
		int more = *cap ? *cap * 2 : 16;
		game_entry *bigger = realloc(l->items, (size_t)more * sizeof *bigger);

		if (!bigger) return false;
		l->items = bigger;
		*cap = more;
	}
	l->items[l->count++] = *e;
	return true;
}

bool card2_listing_read(const systems_cfg *s, const char *sys_roms, const char *root,
                        card2_listing *out)
{
	roms_dirs dirs = { 0 };
	roms_unread unread = { 0 };
	unsigned t0 = ms_now();
	struct stat st;

	memset(out, 0, sizeof *out);
	snprintf(out->root, sizeof out->root, "%s", root);
	if (!s || card2io_stat(root, &st) != 0 || !S_ISDIR(st.st_mode)) return false;
	roms_dirs_read(root, &dirs);
	if (lib_read_fault(dirs.err)) roms_unread_add(&unread, "");
	for (int i = 0; i < s->count; i++) {
		const system_cfg *sc = &s->systems[i];
		const char *home;
		card2_shelf sh, *grown;
		int keep = 0, cap_both = 0;

		if (!strcmp(sc->tag, CARD2_MP4_TAG) || !sc->home[0]) continue;
		memset(&sh, 0, sizeof sh);
		snprintf(sh.tag, sizeof sh.tag, "%s", sc->tag);
		snprintf(sh.sys_folder, sizeof sh.sys_folder, "%s", sc->folder);
		snprintf(sh.exts, sizeof sh.exts, "%s", sc->exts);
		sh.hooked = lib_shelf_hooked(sc->exts);
		/* ZyperOS's folder as this card spells it: an ext4 card keeps
		 * the case it was given */
		home = roms_dirs_find(&dirs, sc->home);
		lib_folder_choose(root, "card2", root, sc->tag, home ? home : sc->home,
		                  sc->es, sc->exts, &dirs, sh.folder, sizeof sh.folder, &sh.list, &unread);
		/* What was left out of its folder, and what the folder takes, as
		 * the system card's scan says it: a game on the card and not on
		 * the shelf has its reason in the log */
		if (sh.list.skipped > 0) {
			char names[LIB_SKIPS_SHOWN * (LIB_NAME + 4)] = "";
			int shown = sh.list.skipped < LIB_SKIPS_SHOWN ? sh.list.skipped : LIB_SKIPS_SHOWN;

			for (int k = 0; k < shown; k++) {
				size_t at = strlen(names);

				snprintf(names + at, sizeof names - at, "%s\"%s\"", k ? ", " : "", sh.list.skipped_eg[k]);
			}
			fprintf(stderr, "card2: %-16s left out %d in %s (it takes %s): %s%s\n", sc->tag,
			        sh.list.skipped, sh.folder, sc->exts[0] ? sc->exts : "anything", names,
			        sh.list.skipped > shown ? ", and more" : "");
		}
		if (sh.list.count <= 0) {
			lib_free(&sh.list);
			continue;
		}
		/* The games the system card has too, kept apart. On the Ports
		 * shelf, PortMaster's own script is no port: PortMaster and the
		 * runtimes every port runs on are the system card's
		 * (src/portinfo.h), and a copy another system left here is
		 * never started. */
		for (int k = 0; k < sh.list.count; k++) {
			game_entry *e = &sh.list.items[k];

			e->card = 1;
			if (!strcmp(sc->core, "port") && pi_runtime(e->file)) continue;
			if (on_system_card(sys_roms, sh.sys_folder, e->file)) {
				unsigned long long *b;
				char path[LIB_PATH * 3];

				if (!list_push(&sh.both, &cap_both, e)) continue;
				b = realloc(sh.both_bytes, (size_t)cap_both * sizeof *b);
				if (!b) { sh.both.count--; continue; }
				sh.both_bytes = b;
				copy_path(root, sh.folder, e->file, e->dir, path, sizeof path);
				sh.both_bytes[sh.both.count - 1] = tree_bytes(path, 0);
				continue;
			}
			if (keep != k) sh.list.items[keep] = *e;
			keep++;
		}
		sh.list.count = keep;
		/* PortMaster's script alone: no port there */
		if (!keep && !sh.both.count) {
			lib_free(&sh.list);
			lib_free(&sh.both);
			free(sh.both_bytes);
			continue;
		}
		grown = realloc(out->shelves, (size_t)(out->count + 1) * sizeof *grown);
		if (!grown) {
			lib_free(&sh.list);
			lib_free(&sh.both);
			free(sh.both_bytes);
			continue;
		}
		out->shelves = grown;
		out->shelves[out->count++] = sh;
		out->games += sh.list.count;
		out->both += sh.both.count;
	}
	roms_dirs_free(&dirs);
	out->unread = unread.name;
	out->unread_n = unread.n;
	for (int i = 0; i < out->unread_n; i++)
		fprintf(stderr, "card2: %s/%s cannot be read: no games from it\n", root, out->unread[i]);
	out->ms = ms_now() - t0;
	return true;
}

void card2_listing_free(card2_listing *l)
{
	if (!l) return;
	for (int i = 0; i < l->count; i++) {
		lib_free(&l->shelves[i].list);
		lib_free(&l->shelves[i].both);
		free(l->shelves[i].both_bytes);
	}
	free(l->shelves);
	free(l->unread);
	memset(l, 0, sizeof *l);
}

static uint64_t fnv(uint64_t h, const char *s)
{
	for (; *s; s++) h = (h ^ (unsigned char)*s) * 1099511628211ULL;
	return (h ^ 0xff) * 1099511628211ULL;
}

uint64_t card2_listing_digest(const card2_listing *l)
{
	uint64_t sum = 0;

	/* a folder that could not be read, or now can, is a change too */
	for (int i = 0; l && i < l->unread_n; i++) sum += fnv(14695981039346656037ULL ^ 1, l->unread[i]);

	for (int i = 0; l && i < l->count; i++) {
		const card2_shelf *sh = &l->shelves[i];
		uint64_t at = fnv(fnv(14695981039346656037ULL, sh->tag), sh->folder);

		sum += at;
		for (int c = 0; c < 2; c++) {
			const game_list *gl = c ? &sh->both : &sh->list;

			for (int k = 0; k < gl->count; k++)
				sum += fnv(fnv(at ^ (uint64_t)(gl->items[k].dir * 2u + (unsigned)c), gl->items[k].file),
				           gl->items[k].name);
		}
	}
	return sum;
}

card2_shelf *card2_listing_find(card2_listing *l, const char *tag)
{
	for (int i = 0; l && i < l->count; i++)
		if (!strcmp(l->shelves[i].tag, tag)) return &l->shelves[i];
	return NULL;
}

void card2_listing_both_each(const card2_listing *l, void (*fn)(const card2_both *b, void *ctx),
                             void *ctx)
{
	for (int i = 0; l && i < l->count; i++) {
		const card2_shelf *sh = &l->shelves[i];

		for (int k = 0; k < sh->both.count; k++) {
			const game_entry *e = &sh->both.items[k];
			card2_both b = { sh->tag, l->root, sh->folder, sh->sys_folder, e->file, e->name,
			                 e->dir, sh->hooked, sh->both_bytes[k] };

			fn(&b, ctx);
		}
	}
}

int card2_listing_both_count(const card2_listing *l)
{
	return l ? l->both : 0;
}

/* ---- the listing kept for the next launcher of the same boot */

#define KEEP_MAGIC "ZYC2KEEP\n"
#define KEEP_VERSION 1u
/* Bounds a kept file is held to before anything of it is believed */
#define KEEP_MAX_SHELVES 512
#define KEEP_MAX_GAMES   (1 << 20)

static bool is_mounted_state(const card2_state *st)
{
	return st && st->state == CARD2_MOUNTED && st->serial[0];
}

const char *card2_keep_path(void)
{
	const char *p = getenv("ZYPEROS_CARD2_KEEP");

	if (p) return p[0] ? p : NULL;
	/* A host standing in for cardslot keeps nothing unless asked */
	if (getenv("ZYPEROS_CARDSLOT_STATE")) return NULL;
	return "/run/zyperos-card2-listing";
}

bool card2_keep_key_of(const card2_state *st, const char *systems_path, card2_keep_key *k)
{
	struct stat sb;
	FILE *f;

	memset(k, 0, sizeof *k);
	if (!is_mounted_state(st)) return false;
	k->seq = st->seq;
	snprintf(k->serial, sizeof k->serial, "%s", st->serial);
	snprintf(k->dev, sizeof k->dev, "%s", st->dev);
	snprintf(k->mount, sizeof k->mount, "%s", st->mount);
	if ((f = fopen("/proc/sys/kernel/random/boot_id", "r"))) {
		if (!fgets(k->boot, sizeof k->boot, f)) k->boot[0] = '\0';
		fclose(f);
		k->boot[strcspn(k->boot, "\n")] = '\0';
	}
#ifdef __APPLE__
	/* Desktop has no procfs. Its boot time identifies a launcher's session. */
	if (!k->boot[0]) {
		struct timeval tv;
		size_t len = sizeof tv;
		int mib[] = { CTL_KERN, KERN_BOOTTIME };
		if (sysctl(mib, 2, &tv, &len, NULL, 0) == 0 && len == sizeof tv)
			snprintf(k->boot, sizeof k->boot, "%lld.%06ld", (long long)tv.tv_sec, (long)tv.tv_usec);
	}
#endif
	if (!k->boot[0]) return false;
	if (!systems_path || stat(systems_path, &sb) != 0) return false;
	k->sys_size = (long long)sb.st_size;
	k->sys_ino = (long long)sb.st_ino;
#ifdef __APPLE__
	struct timespec mt = sb.st_mtimespec;
#else
	struct timespec mt = sb.st_mtim;
#endif
	k->sys_mtime_ns = (long long)mt.tv_sec * 1000000000LL + mt.tv_nsec;
	return true;
}

bool card2_keep_key_same(const card2_keep_key *a, const card2_keep_key *b)
{
	return a->seq == b->seq && !strcmp(a->serial, b->serial) && !strcmp(a->dev, b->dev) &&
	       !strcmp(a->mount, b->mount) && !strcmp(a->boot, b->boot) && a->sys_size == b->sys_size &&
	       a->sys_ino == b->sys_ino && a->sys_mtime_ns == b->sys_mtime_ns && a->serial[0];
}

/* The file's words: each string its length then its bytes, each number as
 * it is in memory (the same launcher, the same boot, reads it); an FNV sum
 * of everything after the header at its end */
typedef struct {
	FILE *f;
	uint64_t sum;
	bool bad;
} keep_io;

static void kw(keep_io *io, const void *p, size_t n)
{
	const unsigned char *b = p;

	for (size_t i = 0; i < n; i++) io->sum = (io->sum ^ b[i]) * 1099511628211ULL;
	if (!io->bad && fwrite(p, 1, n, io->f) != n) io->bad = true;
}

static void kr(keep_io *io, void *p, size_t n)
{
	unsigned char *b = p;

	if (io->bad || fread(p, 1, n, io->f) != n) {
		io->bad = true;
		memset(p, 0, n);
		return;
	}
	for (size_t i = 0; i < n; i++) io->sum = (io->sum ^ b[i]) * 1099511628211ULL;
}

static void kw_str(keep_io *io, const char *s)
{
	uint32_t n = (uint32_t)strlen(s);

	kw(io, &n, sizeof n);
	kw(io, s, n);
}

/* A string into a buffer of `size`: a length that does not fit is a bad file */
static void kr_str(keep_io *io, char *out, size_t size)
{
	uint32_t n = 0;

	kr(io, &n, sizeof n);
	if (io->bad || n >= size) {
		io->bad = true;
		out[0] = '\0';
		return;
	}
	kr(io, out, n);
	out[io->bad ? 0 : n] = '\0';
}

static void kw_list(keep_io *io, const game_list *l)
{
	int32_t n = l->count, flags = l->scanned, skipped = l->skipped, err = l->err;

	kw(io, &n, sizeof n);
	kw(io, &flags, sizeof flags);
	kw(io, &skipped, sizeof skipped);
	kw(io, &err, sizeof err);
	for (int i = 0; i < LIB_SKIPS_SHOWN; i++) kw_str(io, l->skipped_eg[i]);
	for (int i = 0; i < l->count; i++) {
		const game_entry *e = &l->items[i];
		int64_t added = e->added;
		uint16_t dir = e->dir, apart = e->apart;
		int32_t folder = e->folder;
		uint8_t card = e->card;

		kw_str(io, e->name);
		kw_str(io, e->title);
		kw_str(io, e->file);
		kw(io, &added, sizeof added);
		kw(io, &dir, sizeof dir);
		kw(io, &apart, sizeof apart);
		kw(io, &folder, sizeof folder);
		kw(io, &card, sizeof card);
	}
}

static void kr_list(keep_io *io, game_list *l, int *games_left)
{
	int32_t n = 0, flags = 0, skipped = 0, err = 0;

	memset(l, 0, sizeof *l);
	kr(io, &n, sizeof n);
	kr(io, &flags, sizeof flags);
	kr(io, &skipped, sizeof skipped);
	kr(io, &err, sizeof err);
	if (io->bad || n < 0 || n > *games_left) {
		io->bad = true;
		return;
	}
	*games_left -= n;
	l->scanned = flags != 0;
	l->skipped = skipped;
	l->err = err;
	for (int i = 0; i < LIB_SKIPS_SHOWN; i++) kr_str(io, l->skipped_eg[i], sizeof l->skipped_eg[i]);
	if (io->bad || !n) return;
	if (!(l->items = calloc((size_t)n, sizeof *l->items))) {
		io->bad = true;
		return;
	}
	for (int i = 0; i < n && !io->bad; i++) {
		game_entry *e = &l->items[i];
		int64_t added = 0;
		uint16_t dir = 0, apart = 0;
		int32_t folder = 0;
		uint8_t card = 0;

		kr_str(io, e->name, sizeof e->name);
		kr_str(io, e->title, sizeof e->title);
		kr_str(io, e->file, sizeof e->file);
		kr(io, &added, sizeof added);
		kr(io, &dir, sizeof dir);
		kr(io, &apart, sizeof apart);
		kr(io, &folder, sizeof folder);
		kr(io, &card, sizeof card);
		/* A kept entry is a game on the second card, not a shelf folder.
		 * Its folder length ends at a slash, and its title mark is within
		 * the title (as written by lib_titles_apart). */
		if ((dir && (dir >= strlen(e->file) || e->file[dir] != '/')) ||
		    (apart && apart >= strlen(e->title)) || folder || card != 1) {
			io->bad = true;
			break;
		}
		e->added = (long)added;
		e->dir = dir;
		e->apart = apart;
		e->folder = folder;
		e->card = card;
		l->count = i + 1;
	}
}

static void kw_key(keep_io *io, const card2_keep_key *k)
{
	kw(io, &k->seq, sizeof k->seq);
	kw_str(io, k->serial);
	kw_str(io, k->dev);
	kw_str(io, k->mount);
	kw_str(io, k->boot);
	kw(io, &k->sys_size, sizeof k->sys_size);
	kw(io, &k->sys_ino, sizeof k->sys_ino);
	kw(io, &k->sys_mtime_ns, sizeof k->sys_mtime_ns);
}

static void kr_key(keep_io *io, card2_keep_key *k)
{
	memset(k, 0, sizeof *k);
	kr(io, &k->seq, sizeof k->seq);
	kr_str(io, k->serial, sizeof k->serial);
	kr_str(io, k->dev, sizeof k->dev);
	kr_str(io, k->mount, sizeof k->mount);
	kr_str(io, k->boot, sizeof k->boot);
	kr(io, &k->sys_size, sizeof k->sys_size);
	kr(io, &k->sys_ino, sizeof k->sys_ino);
	kr(io, &k->sys_mtime_ns, sizeof k->sys_mtime_ns);
}

/* The layout the numbers are in: a launcher built otherwise reads nothing */
static void kw_shape(keep_io *io)
{
	uint32_t shape[4] = { LIB_NAME, LIB_PATH, CFG_STR, (uint32_t)sizeof(long) };

	kw(io, shape, sizeof shape);
}

static bool kr_shape(keep_io *io)
{
	uint32_t shape[4], want[4] = { LIB_NAME, LIB_PATH, CFG_STR, (uint32_t)sizeof(long) };

	kr(io, shape, sizeof shape);
	return !io->bad && !memcmp(shape, want, sizeof want);
}

bool card2_keep_save(const char *path, const card2_keep_key *k, const card2_listing *l)
{
	char tmp[LIB_PATH + 16];
	keep_io io = { 0 };
	int32_t count, games, both;
	uint32_t ms, version = KEEP_VERSION;
	bool ok;

	if (!path) return false;
	/* A listing with folders it could not read is never kept: the next start
	 * reads the card again, as it does now */
	if (!k || !k->serial[0] || !l || l->unread_n || l->count < 0 || l->count > KEEP_MAX_SHELVES) {
		unlink(path);
		return false;
	}
	if (snprintf(tmp, sizeof tmp, "%s.new", path) >= (int)sizeof tmp ||
	    !(io.f = fopen(tmp, "wb"))) {
		unlink(path);
		return false;
	}
	io.sum = 14695981039346656037ULL;
	if (fwrite(KEEP_MAGIC, 1, strlen(KEEP_MAGIC), io.f) != strlen(KEEP_MAGIC)) io.bad = true;
	kw(&io, &version, sizeof version);
	kw_shape(&io);
	kw_key(&io, k);
	count = l->count;
	games = l->games;
	both = l->both;
	ms = l->ms;
	kw_str(&io, l->root);
	kw(&io, &count, sizeof count);
	kw(&io, &games, sizeof games);
	kw(&io, &both, sizeof both);
	kw(&io, &ms, sizeof ms);
	for (int i = 0; i < l->count; i++) {
		const card2_shelf *sh = &l->shelves[i];
		uint8_t hooked = sh->hooked;

		kw_str(&io, sh->tag);
		kw_str(&io, sh->folder);
		kw_str(&io, sh->sys_folder);
		kw_str(&io, sh->exts);
		kw(&io, &hooked, sizeof hooked);
		kw_list(&io, &sh->list);
		kw_list(&io, &sh->both);
		for (int b = 0; b < sh->both.count; b++) {
			uint64_t bytes = sh->both_bytes ? sh->both_bytes[b] : 0;

			kw(&io, &bytes, sizeof bytes);
		}
	}
	{
		uint64_t sum = io.sum;

		if (!io.bad && fwrite(&sum, 1, sizeof sum, io.f) != sizeof sum) io.bad = true;
	}
	ok = !io.bad && fflush(io.f) == 0;
	if (fclose(io.f) != 0) ok = false;
	if (!ok || rename(tmp, path) != 0) {
		unlink(tmp);
		unlink(path);
		return false;
	}
	return true;
}

bool card2_keep_load(const char *path, const card2_keep_key *want, card2_listing *out)
{
	char magic[sizeof KEEP_MAGIC];
	keep_io io = { 0 };
	card2_keep_key k;
	int32_t count = 0, games = 0, both = 0;
	uint32_t ms = 0, version = 0;
	int games_left = KEEP_MAX_GAMES;
	uint64_t sum, end;

	memset(out, 0, sizeof *out);
	if (!path || !want || !want->serial[0] || !(io.f = fopen(path, "rb"))) return false;
	if (fread(magic, 1, strlen(KEEP_MAGIC), io.f) != strlen(KEEP_MAGIC) ||
	    memcmp(magic, KEEP_MAGIC, strlen(KEEP_MAGIC))) {
		fclose(io.f);
		return false;
	}
	io.sum = 14695981039346656037ULL;
	kr(&io, &version, sizeof version);
	if (io.bad || version != KEEP_VERSION || !kr_shape(&io)) goto bad;
	kr_key(&io, &k);
	if (io.bad || !card2_keep_key_same(&k, want)) goto bad;
	kr_str(&io, out->root, sizeof out->root);
	kr(&io, &count, sizeof count);
	kr(&io, &games, sizeof games);
	kr(&io, &both, sizeof both);
	kr(&io, &ms, sizeof ms);
	if (io.bad || count < 0 || count > KEEP_MAX_SHELVES) goto bad;
	if (count && !(out->shelves = calloc((size_t)count, sizeof *out->shelves))) goto bad;
	for (int i = 0; i < count && !io.bad; i++) {
		card2_shelf *sh = &out->shelves[i];
		uint8_t hooked = 0;

		out->count = i + 1;
		kr_str(&io, sh->tag, sizeof sh->tag);
		kr_str(&io, sh->folder, sizeof sh->folder);
		kr_str(&io, sh->sys_folder, sizeof sh->sys_folder);
		kr_str(&io, sh->exts, sizeof sh->exts);
		kr(&io, &hooked, sizeof hooked);
		sh->hooked = hooked != 0;
		kr_list(&io, &sh->list, &games_left);
		kr_list(&io, &sh->both, &games_left);
		if (io.bad) break;
		if (sh->both.count && !(sh->both_bytes = calloc((size_t)sh->both.count, sizeof *sh->both_bytes))) {
			io.bad = true;
			break;
		}
		for (int b = 0; b < sh->both.count && !io.bad; b++) {
			uint64_t bytes = 0;

			kr(&io, &bytes, sizeof bytes);
			sh->both_bytes[b] = bytes;
		}
	}
	if (io.bad) goto bad;
	sum = io.sum;
	if (fread(&end, 1, sizeof end, io.f) != sizeof end || end != sum || fgetc(io.f) != EOF) goto bad;
	fclose(io.f);
	out->games = games;
	out->both = both;
	out->ms = ms;
	{
		/* What it says of itself agrees with what it holds */
		int g = 0, b = 0;

		for (int i = 0; i < out->count; i++) {
			g += out->shelves[i].list.count;
			b += out->shelves[i].both.count;
		}
		if (g != games || b != both) {
			card2_listing_free(out);
			return false;
		}
	}
	return true;
bad:
	fclose(io.f);
	card2_listing_free(out);
	return false;
}

void card2_keep_drop(const char *path)
{
	if (path) unlink(path);
}

static const card2_listing *g_held;

void card2_lib_hold(const card2_listing *l) { g_held = l; }
const card2_listing *card2_lib_held(void) { return g_held; }

void card2_both_each(void (*fn)(const card2_both *b, void *ctx), void *ctx)
{
	card2_listing_both_each(g_held, fn, ctx);
}

const char *card2_game_root(const char *sys_roms, int card)
{
	if (!card) return sys_roms;
	return g_held ? g_held->root : card2_mount_path();
}

const char *card2_game_folder(const char *tag, const char *sys_folder, int card)
{
	if (card && g_held)
		for (int i = 0; i < g_held->count; i++)
			if (!strcmp(g_held->shelves[i].tag, tag)) return g_held->shelves[i].folder;
	return sys_folder;
}

static card2_state g_now;
static unsigned g_gen;
static bool g_read;

bool card2_follow(void)
{
	card2_state was = g_now;

	/* The first call reads the file, whatever the watch says */
	if (!card2_changed() && g_read) return false;
	g_read = true;
	card2_read(card2_state_path(), &g_now);
	if (was.state == g_now.state && was.seq == g_now.seq && !strcmp(was.serial, g_now.serial) &&
	    !strcmp(was.mount, g_now.mount))
		return false;
	g_gen++;
	return true;
}

const card2_state *card2_now(void) { return &g_now; }
unsigned card2_gen(void) { return g_gen; }

static bool is_mounted(const card2_state *st)
{
	return st && st->state == CARD2_MOUNTED && st->serial[0];
}

card2_do card2_decide(card2_lib *lib, const card2_state *st, int use)
{
	bool mended;

	if (!is_mounted(st)) {
		/* The slot empty: a card in it later went in while it ran */
		if (st && st->state == CARD2_ABSENT) lib->put_in = true;
		/* The asked repair: the card is in its slot, its games grey while
		 * cardslot has it, and nothing is said of it leaving */
		if (st && st->state == CARD2_REPAIRING) {
			lib->repairing = true;
			return lib->serial[0] && !lib->out ? CARD2_DO_REPAIR : CARD2_DO_NOTHING;
		}
		/* reading and checking are on their way in; NONE is no cardslot
		 * yet: neither leaves the slot empty */
		if (st && st->state != CARD2_READING && st->state != CARD2_CHECKING && st->state != CARD2_NONE) {
			lib->away = true;
			lib->repairing = false;
		}
		return lib->serial[0] && !lib->out ? CARD2_DO_GREY : CARD2_DO_NOTHING;
	}
	mended = lib->repairing;
	lib->repairing = false;
	if (lib->serial[0] && strcmp(lib->serial, st->serial)) return CARD2_DO_DROP;
	if (lib->serial[0]) return lib->out ? (mended ? CARD2_DO_MENDED : CARD2_DO_BACK) : CARD2_DO_NOTHING;
	if (use == CARD2_USE_UNASKED) return CARD2_DO_ASK;
	if (use == CARD2_USE_ON) return lib->away ? CARD2_DO_BACK : CARD2_DO_READY;
	return CARD2_DO_NOTHING;
}

bool card2_put_in_take(card2_lib *lib)
{
	bool was = lib->put_in;

	lib->put_in = false;
	return was;
}

card2_do card2_decide_use(const card2_lib *lib, const card2_state *st, int use)
{
	if (!is_mounted(st)) return CARD2_DO_NOTHING;
	if (use == CARD2_USE_ON) return lib->serial[0] ? CARD2_DO_NOTHING : CARD2_DO_JOIN;
	return lib->serial[0] ? CARD2_DO_DROP : CARD2_DO_NOTHING;
}

bool card2_grey(const card2_lib *lib, const game_entry *g)
{
	return lib && g && g->card && lib->serial[0] && lib->out;
}

/* The system card's files of a listing, sorted in any case, for a lookup
 * of each second card's game */
static int file_cmp(const void *x, const void *y)
{
	return strcasecmp(*(const char *const *)x, *(const char *const *)y);
}

bool card2_unhide(card2_listing *l, const char *tag, const char *file)
{
	card2_shelf *sh = card2_listing_find(l, tag);
	game_entry *bigger;
	int k;

	if (!sh || !file) return false;
	for (k = 0; k < sh->both.count && strcasecmp(sh->both.items[k].file, file); k++) ;
	if (k == sh->both.count) return false;
	if (!(bigger = realloc(sh->list.items, (size_t)(sh->list.count + 1) * sizeof *bigger))) return false;
	sh->list.items = bigger;
	sh->list.items[sh->list.count] = sh->both.items[k];
	sh->list.items[sh->list.count++].card = 1;
	memmove(&sh->both.items[k], &sh->both.items[k + 1], (size_t)(sh->both.count - k - 1) * sizeof *sh->both.items);
	memmove(&sh->both_bytes[k], &sh->both_bytes[k + 1], (size_t)(sh->both.count - k - 1) * sizeof *sh->both_bytes);
	sh->both.count--;
	l->games++;
	l->both--;
	return true;
}

int card2_join(const card2_shelf *sh, game_list *l)
{
	game_list more = { 0 };
	const char **ours = NULL;
	int n, keep = 0;

	if (!sh || sh->list.count <= 0) return 0;
	more.items = malloc((size_t)sh->list.count * sizeof *more.items);
	if (!more.items) return 0;
	memcpy(more.items, sh->list.items, (size_t)sh->list.count * sizeof *more.items);
	more.count = sh->list.count;
	more.scanned = true;
	if (l->count > 0 && (ours = malloc((size_t)l->count * sizeof *ours))) {
		for (int k = 0; k < l->count; k++) ours[k] = l->items[k].file;
		qsort(ours, (size_t)l->count, sizeof *ours, file_cmp);
	}
	for (int k = 0; k < more.count; k++) {
		const char *f = more.items[k].file;

		if (ours && bsearch(&f, ours, (size_t)l->count, sizeof *ours, file_cmp)) continue;
		more.items[keep] = more.items[k];
		more.items[keep++].card = 1;
	}
	free(ours);
	more.count = keep;
	lib_scan_finish(sh->folder, &more);
	n = more.count;
	if (!lib_list_join(l, &more)) return 0;
	return n;
}

void card2_root_shown(const char *root, const char *mount, char *out, size_t n)
{
	size_t m = strlen(mount);
	const char *rest = root;

	if (!strncmp(root, mount, m) && (root[m] == '/' || !root[m])) rest = root + m;
	while (*rest == '/') rest++;
	snprintf(out, n, "%s", rest);
}

const char *card2_card_name(int card)
{
	return T(card ? S_CARD2_SECOND_CARD : S_CARD2_SYSTEM_CARD);
}

card2_game_check card2_game_plain(const char *dir, const char *file)
{
	char path[LIB_PATH * 3];
	sheet_names *names;
	struct stat st;
	bool ok;
	int fd;

	if (snprintf(path, sizeof path, "%s/%s", dir, file) >= (int)sizeof path) return CARD2_GAME_REFUSED;
	if ((fd = card2io_open(path, O_RDONLY, 0)) < 0)
		return errno == ENOENT ? CARD2_GAME_GONE : CARD2_GAME_REFUSED;
	close(fd);
	if (!sheet_is(file)) return CARD2_GAME_PLAIN;
	if (!(names = malloc(sizeof *names))) return CARD2_GAME_REFUSED;
	names->n = 0;
	names->outside = false;
	sheet_read(dir, file, names, 0);
	ok = !names->outside;
	for (int k = 0; ok && k < names->n; k++)
		ok = snprintf(path, sizeof path, "%s/%s", dir, names->name[k]) < (int)sizeof path &&
		     card2io_stat(path, &st) == 0 && S_ISREG(st.st_mode);
	free(names);
	return ok ? CARD2_GAME_PLAIN : CARD2_GAME_REFUSED;
}
