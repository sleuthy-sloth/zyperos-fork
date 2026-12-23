/* SPDX-License-Identifier: GPL-3.0-only */
/* See playlist.h. */
#include "playlist.h"

#include "atomic.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <strings.h>
#include <sys/stat.h>

#define PL_PATH 2048
/* No playlist comes near this; a file past it is not one */
#define PL_MAX  (8L << 20)

/* `path` with its "." and ".." taken out; false when it climbs out */
static bool tidy(char *path)
{
	char *part[128], *p = path, *w;
	int n = 0, i;

	while (*p) {
		char *s = p;

		while (*p && *p != '/') p++;
		if (*p) *p++ = '\0';
		if (!*s || !strcmp(s, ".")) continue;
		if (!strcmp(s, "..")) { if (n == 0) return false; n--; continue; }
		if (n == 128) return false;
		part[n++] = s;
	}
	for (i = 0, w = path; i < n; i++) {
		size_t len = strlen(part[i]);

		if (i) *w++ = '/';
		memmove(w, part[i], len);
		w += len;
	}
	*w = '\0';
	return n > 0;
}

bool pl_line(const char *dir, const char *line, char *out, size_t n)
{
	char buf[PL_PATH];
	size_t len;
	char *p;

	while (*line == ' ' || *line == '\t') line++;
	/* A byte order mark before the first line: a Windows editor's */
	if (!strncmp(line, "\xef\xbb\xbf", 3)) line += 3;
	if (!*line || *line == '#') return false;
	len = strlen(line);
	while (len && (line[len - 1] == '\r' || line[len - 1] == '\n' || line[len - 1] == ' ')) len--;
	if (!len || len >= sizeof buf / 2) return false;
	/* A path from the top ("/Music/..."), or with a drive, is not from the
	 * card as it is mounted here: only one from the file's folder is read */
	if (line[0] == '/' || line[0] == '\\' || (len > 1 && line[1] == ':')) return false;
	snprintf(buf, sizeof buf, "%s/%.*s", dir, (int)len, line);
	for (p = buf; *p; p++)
		if (*p == '\\') *p = '/';
	if (!tidy(buf)) return false;
	return snprintf(out, n, "%s", buf) < (int)n;
}

bool pl_path_from(const char *dir, const char *song, char *out, size_t n)
{
	const char *d = dir, *s = song;
	size_t k = 0;

	/* What the two share, folder by folder */
	for (;;) {
		const char *de = strchr(d, '/'), *se = strchr(s, '/');
		size_t dl = de ? (size_t)(de - d) : strlen(d);

		if (!se || (size_t)(se - s) != dl || strncmp(d, s, dl)) break;
		s = se + 1;
		if (!de) { d += dl; break; }
		d = de + 1;
	}
	/* Up out of what is left of the file's folder, then down to the song */
	while (*d) {
		const char *de = strchr(d, '/');

		if (k + 3 >= n) return false;
		memcpy(out + k, "../", 3);
		k += 3;
		if (!de) break;
		d = de + 1;
	}
	return snprintf(out + k, n - k, "%s", s) < (int)(n - k);
}

void pl_free(pl_list *l)
{
	int i;

	for (i = 0; i < l->n; i++) free(l->songs[i]);
	free(l->songs);
	memset(l, 0, sizeof *l);
}

int pl_find(const pl_list *l, const char *song)
{
	int i;

	for (i = 0; i < l->n; i++)
		if (!strcmp(l->songs[i], song)) return i;
	return -1;
}

static bool push(pl_list *l, const char *song)
{
	if (l->n == l->cap) {
		int more = l->cap ? l->cap * 2 : 64;
		char **bigger = realloc(l->songs, (size_t)more * sizeof *bigger);

		if (!bigger) return false;
		l->songs = bigger;
		l->cap = more;
	}
	if (!(l->songs[l->n] = strdup(song))) return false;
	l->n++;
	return true;
}

bool pl_add(pl_list *l, const char *song)
{
	if (!song || !song[0] || pl_find(l, song) >= 0) return false;
	return push(l, song);
}

bool pl_remove(pl_list *l, int i)
{
	if (i < 0 || i >= l->n) return false;
	free(l->songs[i]);
	memmove(&l->songs[i], &l->songs[i + 1], (size_t)(l->n - 1 - i) * sizeof *l->songs);
	l->n--;
	return true;
}

bool pl_move(pl_list *l, int from, int to)
{
	char *song;

	if (from < 0 || to < 0 || from >= l->n || to >= l->n || from == to) return false;
	song = l->songs[from];
	if (from < to) memmove(&l->songs[from], &l->songs[from + 1], (size_t)(to - from) * sizeof *l->songs);
	else           memmove(&l->songs[to + 1], &l->songs[to], (size_t)(from - to) * sizeof *l->songs);
	l->songs[to] = song;
	return true;
}

bool pl_exists(const char *card, const char *name)
{
	char path[PL_PATH];

	snprintf(path, sizeof path, "%s/" PL_DIR "/%s" PL_EXT, card, name);
	if (access(path, F_OK) == 0) return true;
	snprintf(path, sizeof path, "%s/" PL_DIR "/%s.m3u", card, name);
	return access(path, F_OK) == 0;
}

bool pl_delete(const char *card, const char *name)
{
	char path[PL_PATH];
	bool any;

	snprintf(path, sizeof path, "%s/" PL_DIR "/%s" PL_EXT, card, name);
	any = unlink(path) == 0;
	snprintf(path, sizeof path, "%s/" PL_DIR "/%s.m3u", card, name);
	if (unlink(path) == 0) any = true;
	return any;
}

bool pl_rename(const char *card, const char *from, const char *to)
{
	pl_list l;
	bool ok;

	if (!pl_name_ok(to) || pl_exists(card, to) || !pl_read(card, from, &l)) return false;
	ok = pl_write(card, to, &l);
	pl_free(&l);
	if (ok) pl_delete(card, from);
	return ok;
}

bool pl_name_ok(const char *name)
{
	const char *p;

	if (!name || !name[0] || name[0] == '.' || name[0] == ' ' || strlen(name) + sizeof PL_EXT > PL_NAME) return false;
	if (!strcasecmp(name, PL_FAVORITES)) return false;
	for (p = name; *p; p++)
		if (strchr("/\\:*?\"<>|", *p) || (unsigned char)*p < 0x20) return false;
	return p[-1] != ' ' && p[-1] != '.';
}

static FILE *open_list(const char *card, const char *name)
{
	char path[PL_PATH];
	FILE *f;

	snprintf(path, sizeof path, "%s/" PL_DIR "/%s" PL_EXT, card, name);
	if ((f = fopen(path, "rb"))) return f;
	snprintf(path, sizeof path, "%s/" PL_DIR "/%s.m3u", card, name);
	return fopen(path, "rb");
}

bool pl_read(const char *card, const char *name, pl_list *out)
{
	FILE *f = open_list(card, name);
	char line[PL_PATH], song[PL_PATH];
	long read = 0;

	memset(out, 0, sizeof *out);
	if (!f) return false;
	while (fgets(line, sizeof line, f) && (read += (long)strlen(line)) < PL_MAX) {
		/* The same song twice in a file is in the list once */
		if (pl_line(PL_DIR, line, song, sizeof song) && pl_find(out, song) < 0 && !push(out, song)) break;
	}
	fclose(f);
	return true;
}

bool pl_write(const char *card, const char *name, const pl_list *l)
{
	char path[PL_PATH], rel[PL_PATH];
	FILE *f;
	int i;

	snprintf(path, sizeof path, "%s/" PL_DIR, card);
	mkdir(path, 0755);
	snprintf(path, sizeof path, "%s/" PL_DIR "/%s" PL_EXT, card, name);
	if (!(f = atomic_open(path, 0644))) return false;
	fputs("#EXTM3U\n", f);
	for (i = 0; i < l->n; i++)
		if (pl_path_from(PL_DIR, l->songs[i], rel, sizeof rel)) fprintf(f, "%s\n", rel);
	if (ferror(f)) { atomic_abort(f, path); return false; }
	return atomic_commit(f, path);
}

static int by_name(const void *a, const void *b)
{
	return strcasecmp(a, b);
}

int pl_names(const char *card, char names[][PL_NAME], int max)
{
	char path[PL_PATH];
	struct dirent *e;
	DIR *d;
	int n = 0, i;

	snprintf(path, sizeof path, "%s/" PL_DIR, card);
	if (!(d = opendir(path))) return 0;
	while ((e = readdir(d)) && n < max) {
		const char *dot = strrchr(e->d_name, '.');
		size_t len;
		bool again = false;

		if (e->d_name[0] == '.' || !dot || (strcasecmp(dot, PL_EXT) && strcasecmp(dot, ".m3u"))) continue;
		len = (size_t)(dot - e->d_name);
		if (!len || len >= PL_NAME) continue;
		memcpy(names[n], e->d_name, len);
		names[n][len] = '\0';
		if (!strcasecmp(names[n], PL_FAVORITES)) continue;
		/* One name with both ends is one playlist */
		for (i = 0; i < n; i++)
			if (!strcmp(names[i], names[n])) again = true;
		if (!again) n++;
	}
	closedir(d);
	qsort(names, (size_t)n, PL_NAME, by_name);
	return n;
}
