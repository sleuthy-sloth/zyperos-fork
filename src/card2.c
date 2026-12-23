/* SPDX-License-Identifier: GPL-3.0-only */
/* See card2.h. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "card2.h"
#include "db.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/inotify.h>
#endif

/* cardslot.h's, which the launcher does not include (plastron's tree):
 * tools/card2-check.c holds the two the same */
#define CARD2_RUN     "/run/cardslot"
#define CARD2_STATE   CARD2_RUN "/state"
#define CARD2_CTL     CARD2_RUN "/ctl"
#define CARD2_MOUNT   "/mnt/SDCARD2"

static card2_word word_of(const char *w)
{
	/* in CARD2_* order, from CARD2_ABSENT */
	static const char *const words[] = { "absent", "reading", "checking", "mounted",
	                                     "ejected", "held", "unreadable", "failed", "repairing" };

	for (int i = 0; i < (int)(sizeof words / sizeof words[0]); i++)
		if (!strcmp(w, words[i])) return (card2_word)(CARD2_ABSENT + i);
	return CARD2_NONE;
}

/* A value into a field, cut at the field's size on a character's start, so
 * a label's UTF-8 is never left half a character */
static void put(char *dst, size_t n, const char *v, size_t len)
{
	if (len >= n) {
		len = n - 1;
		while (len && ((unsigned char)v[len] & 0xc0) == 0x80) len--;
	}
	memcpy(dst, v, len);
	dst[len] = 0;
}

bool card2_parse(const char *text, card2_state *o)
{
	bool got = false;

	memset(o, 0, sizeof *o);
	o->state = CARD2_NONE;
	o->repaired = o->left = -1;
	while (text && *text) {
		const char *eol = strchr(text, '\n'), *sp, *v;
		size_t len = eol ? (size_t)(eol - text) : strlen(text), klen, vlen;
		char key[16], num[32];

		sp = memchr(text, ' ', len);
		klen = sp ? (size_t)(sp - text) : len;
		v = sp ? sp + 1 : text + len;
		vlen = (size_t)(text + len - v);
		if (klen && klen < sizeof key) {
			memcpy(key, text, klen);
			key[klen] = 0;
			put(num, sizeof num, v, vlen);
			if (!strcmp(key, "state")) {
				o->state = word_of(num);
				got = true;
			} else if (!strcmp(key, "seq")) o->seq = strtoul(num, NULL, 10);
			else if (!strcmp(key, "slot")) put(o->slot, sizeof o->slot, v, vlen);
			else if (!strcmp(key, "dev")) put(o->dev, sizeof o->dev, v, vlen);
			else if (!strcmp(key, "fs")) put(o->fs, sizeof o->fs, v, vlen);
			else if (!strcmp(key, "kind")) put(o->kind, sizeof o->kind, v, vlen);
			else if (!strcmp(key, "label")) put(o->label, sizeof o->label, v, vlen);
			else if (!strcmp(key, "serial")) put(o->serial, sizeof o->serial, v, vlen);
			else if (!strcmp(key, "mount")) put(o->mount, sizeof o->mount, v, vlen);
			else if (!strcmp(key, "size")) o->size = strtoull(num, NULL, 10);
			else if (!strcmp(key, "checked")) o->checked = atoi(num) != 0;
			else if (!strcmp(key, "status")) o->status = atoi(num);
			else if (!strcmp(key, "check_ms")) o->check_ms = strtol(num, NULL, 10);
			else if (!strcmp(key, "mount_ms")) o->mount_ms = strtol(num, NULL, 10);
			else if (!strcmp(key, "repaired")) o->repaired = atoi(num);
			else if (!strcmp(key, "left")) o->left = atoi(num);
			else if (!strcmp(key, "refused")) put(o->refused, sizeof o->refused, v, vlen);
		}
		text = eol ? eol + 1 : text + len;
	}
	if (!got) o->state = CARD2_NONE;
	return got;
}

bool card2_read(const char *path, card2_state *o)
{
	char buf[1024];
	ssize_t n;
	int fd = open(path, O_RDONLY | O_CLOEXEC);

	if (fd < 0) {
		card2_parse(NULL, o);
		return false;
	}
	n = read(fd, buf, sizeof buf - 1);
	close(fd);
	buf[n > 0 ? n : 0] = 0;
	return card2_parse(buf, o);
}

static const char *env_or(const char *name, const char *own)
{
	const char *v = getenv(name);

	return v && *v ? v : own;
}

const char *card2_state_path(void) { return env_or("ZYPEROS_CARDSLOT_STATE", CARD2_STATE); }
const char *card2_ctl_path(void)   { return env_or("ZYPEROS_CARDSLOT_CTL", CARD2_CTL); }
const char *card2_mount_path(void) { return env_or("ZYPEROS_CARD2", CARD2_MOUNT); }

bool card2_request(const char *word)
{
	char line[16];
	int len = snprintf(line, sizeof line, "%s\n", word), fd;
	bool ok;

	if (len <= 0 || len >= (int)sizeof line) return false;
	/* O_NONBLOCK: with no reader (no cardslot) the open fails with ENXIO
	 * at once instead of waiting for one */
	fd = open(card2_ctl_path(), O_WRONLY | O_NONBLOCK | O_CLOEXEC);
	if (fd < 0) return false;
	ok = write(fd, line, (size_t)len) == len;
	close(fd);
	return ok;
}

bool card2_alive(void)
{
	int fd = open(card2_ctl_path(), O_WRONLY | O_NONBLOCK | O_CLOEXEC);

	if (fd < 0) return false;
	close(fd);
	return true;
}

bool card2_working(const card2_state *st)
{
	if (!st || (st->state != CARD2_READING && st->state != CARD2_CHECKING &&
	            st->state != CARD2_REPAIRING))
		return false;
	return card2_alive();
}

static int g_watch = -1;
static bool g_watched;
static struct timespec g_mtime;

#ifdef __linux__
static void folder_of(const char *path, char *out, size_t n)
{
	const char *slash = strrchr(path, '/');
	size_t len = slash ? (size_t)(slash - path) : 0;

	if (!len) {
		snprintf(out, n, "%s", slash ? "/" : ".");
		return;
	}
	if (len >= n) len = n - 1;
	memcpy(out, path, len);
	out[len] = 0;
}
#endif

int card2_watch(void)
{
	if (g_watched) return g_watch;
	g_watched = true;
#ifdef __linux__
	{
		char dir[256];

		folder_of(card2_state_path(), dir, sizeof dir);
		g_watch = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
		/* cardslot makes the folder before it writes the state; a watch
		 * on a folder that is not there yet would see nothing, so the
		 * folder's parent is watched for it too */
		if (g_watch >= 0 &&
		    inotify_add_watch(g_watch, dir, IN_MOVED_TO | IN_CLOSE_WRITE | IN_DELETE) < 0) {
			char parent[256];

			folder_of(dir, parent, sizeof parent);
			if (inotify_add_watch(g_watch, parent, IN_CREATE | IN_MOVED_TO) < 0) {
				close(g_watch);
				g_watch = -1;
			}
		}
	}
#endif
	return g_watch;
}

bool card2_changed(void)
{
	bool moved = false;

	if (!g_watched) card2_watch();
#ifdef __linux__
	if (g_watch >= 0) {
		char buf[4096] __attribute__((aligned(__alignof__(struct inotify_event))));
		ssize_t n;
		char dir[256];
		const char *base = strrchr(card2_state_path(), '/');

		base = base ? base + 1 : card2_state_path();
		folder_of(card2_state_path(), dir, sizeof dir);
		while ((n = read(g_watch, buf, sizeof buf)) > 0) {
			for (char *p = buf; p < buf + n;) {
				const struct inotify_event *e = (const struct inotify_event *)p;

				/* the folder itself came (cardslot's first start): watch it */
				if ((e->mask & (IN_CREATE | IN_MOVED_TO)) && (e->mask & IN_ISDIR) && e->len &&
				    !strcmp(e->name, strrchr(dir, '/') ? strrchr(dir, '/') + 1 : dir)) {
					inotify_add_watch(g_watch, dir, IN_MOVED_TO | IN_CLOSE_WRITE | IN_DELETE);
					moved = true;
				}
				if (e->len && !strcmp(e->name, base)) moved = true;
				p += sizeof *e + e->len;
			}
		}
		return moved;
	}
#endif
	{
		struct stat st;
		struct timespec t = { 0, 0 };

		if (!stat(card2_state_path(), &st)) {
#ifdef __APPLE__
			t = st.st_mtimespec;
#else
			t = st.st_mtim;
#endif
		}
		moved = t.tv_sec != g_mtime.tv_sec || t.tv_nsec != g_mtime.tv_nsec;
		g_mtime = t;
	}
	return moved;
}

bool card2_games_root(const char *mount, char *out, size_t n)
{
	DIR *d = opendir(mount);
	char best[256] = "";
	int rank = 0;   /* 3 "Roms", 2 "roms", 1 another case */
	struct dirent *e;
	int w;

	while (d && (e = readdir(d))) {
		struct stat st;
		char path[512];
		int r;

		if (strcasecmp(e->d_name, "roms")) continue;
		r = !strcmp(e->d_name, "Roms") ? 3 : !strcmp(e->d_name, "roms") ? 2 : 1;
		if (r < rank || (r == rank && strcmp(e->d_name, best) >= 0)) continue;
		snprintf(path, sizeof path, "%s/%s", mount, e->d_name);
		/* lstat: a link named roms is not the card's games folder (it
		 * can point off the card: src/pathat.h) */
		if (lstat(path, &st) || !S_ISDIR(st.st_mode)) continue;
		rank = r;
		snprintf(best, sizeof best, "%s", e->d_name);
	}
	if (d) closedir(d);
	w = *best ? snprintf(out, n, "%s/%s", mount, best) : snprintf(out, n, "%s", mount);
	return w >= 0 && (size_t)w < n;
}

void card2_use_key(const char *serial, char *out, size_t n)
{
	snprintf(out, n, "card2.%s", serial ? serial : "");
}

int card2_use(struct db *d, const char *serial)
{
	char key[64];

	if (!d || !serial || !*serial) return CARD2_USE_UNASKED;
	card2_use_key(serial, key, sizeof key);
	if (!db_has(d, key)) return CARD2_USE_UNASKED;
	return db_get_int(d, key, 0) ? CARD2_USE_ON : CARD2_USE_OFF;
}

static unsigned g_use_changes;

bool card2_use_set(struct db *d, const char *serial, bool on)
{
	char key[64];
	int was = card2_use(d, serial);

	if (!d || !serial || !*serial) return false;
	card2_use_key(serial, key, sizeof key);
	if (!db_set_int(d, key, on ? 1 : 0)) return false;
	if (was != (on ? CARD2_USE_ON : CARD2_USE_OFF)) g_use_changes++;
	return true;
}

unsigned card2_use_changes(void) { return g_use_changes; }

static void pm_key(const char *serial, char *out, size_t n)
{
	snprintf(out, n, "card2pm.%s", serial);
}

bool card2_pm(struct db *d, const char *serial)
{
	char key[64];

	if (!d || !serial || !*serial) return false;
	pm_key(serial, key, sizeof key);
	return db_get_int(d, key, 0) != 0;
}

bool card2_pm_set(struct db *d, const char *serial, bool on)
{
	char key[64];

	if (!d || !serial || !*serial) return false;
	pm_key(serial, key, sizeof key);
	return db_set_int(d, key, on ? 1 : 0);
}

bool card2_pm_dir(struct db *d, const card2_state *st, const char *mount, char *out, size_t n)
{
	char root[512], best[256] = "";
	struct dirent *e;
	struct stat sb;
	DIR *dir;
	int w;

	if (n) out[0] = '\0';
	if (!st || st->state != CARD2_MOUNTED || card2_use(d, st->serial) != CARD2_USE_ON ||
	    !card2_pm(d, st->serial) || !card2_games_root(mount, root, sizeof root))
		return false;
	if (!(dir = opendir(root))) return false;
	while ((e = readdir(dir))) {
		if (strcasecmp(e->d_name, "ports")) continue;
		if (!*best || !strcmp(e->d_name, "ports") ||
		    (strcmp(best, "ports") && strcmp(e->d_name, best) < 0))
			snprintf(best, sizeof best, "%s", e->d_name);
	}
	closedir(dir);
	w = snprintf(out, n, "%s/%s", root, *best ? best : "ports");
	if (w < 0 || (size_t)w >= n || (*best && (lstat(out, &sb) || !S_ISDIR(sb.st_mode)))) {
		if (n) out[0] = '\0';
		return false;
	}
	return true;
}

static void (*g_let_go[CARD2_LET_GO_MAX])(void);
static int g_n_let_go;

bool card2_on_let_go(void (*stop)(void))
{
	for (int i = 0; i < g_n_let_go; i++)
		if (g_let_go[i] == stop) return true;
	if (!stop || g_n_let_go >= CARD2_LET_GO_MAX) return false;
	g_let_go[g_n_let_go++] = stop;
	return true;
}

void card2_let_go(void)
{
	for (int i = 0; i < g_n_let_go; i++) g_let_go[i]();
}
