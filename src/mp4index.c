/* SPDX-License-Identifier: GPL-3.0-only */
/* See mp4index.h.
 *
 * The file:
 *
 *   ZyperOS music index 1
 *   song <TAB> path <TAB> size <TAB> mtime <TAB> ms <TAB> track <TAB> disc
 *        <TAB> year <TAB> lyrics <TAB> title <TAB> artist <TAB> album artist
 *        <TAB> album <TAB> genre
 *
 * Every text field escaped as the saved library's are (src/savedlib.c):
 * backslash, tab, newline and return as \\ \t \n \r. An escape is never
 * longer than what it stands for, so a line is unescaped where it lies and
 * the index's strings are the file's own bytes: one read, one block, and no
 * copy for each of ten thousand songs. */
#include "mp4index.h"

#include "atomic.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MI_MAGIC "ZyperOS music index 1"
/* No index comes near these; a file past them is not one */
#define MI_MAX   (64L << 20)
#define MI_SONGS 500000

int mi_number(const char *tag)
{
	long v = 0;
	int digits = 0;

	if (!tag) return 0;
	while (*tag == ' ') tag++;
	for (; *tag >= '0' && *tag <= '9' && digits < 6; tag++, digits++) v = v * 10 + (*tag - '0');
	return digits ? (int)v : 0;
}

int mi_year(const char *tag)
{
	const char *p;

	if (!tag) return 0;
	for (p = tag; *p; p++) {
		int k, v = 0;

		if (*p < '0' || *p > '9' || (p > tag && p[-1] >= '0' && p[-1] <= '9')) continue;
		for (k = 0; k < 4 && p[k] >= '0' && p[k] <= '9'; k++) v = v * 10 + (p[k] - '0');
		if (k == 4 && !(p[4] >= '0' && p[4] <= '9') && v >= 1000 && v <= 2999) return v;
	}
	return 0;
}

/* ---------- writing ---------- */

static void put_text(FILE *f, const char *s)
{
	for (s = s ? s : ""; *s; s++) {
		switch (*s) {
		case '\\': fputs("\\\\", f); break;
		case '\t': fputs("\\t", f); break;
		case '\n': fputs("\\n", f); break;
		case '\r': fputs("\\r", f); break;
		default:   fputc(*s, f); break;
		}
	}
}

/* A number as the reader takes it (mi_load): one out of its range is not
 * known, never a line that makes the whole file no index */
static int known(int v, int most)
{
	return v > 0 && v <= most ? v : 0;
}

bool mi_write(const char *file, const mi_song *songs, int n)
{
	FILE *f = atomic_open(file, 0644);
	int i;

	if (!f) return false;
	fputs(MI_MAGIC "\n", f);
	for (i = 0; i < n; i++) {
		const mi_song *s = &songs[i];

		fputs("song\t", f);
		put_text(f, s->path);
		fprintf(f, "\t%lld\t%lld\t%d\t%d\t%d\t%d\t%d\t", s->size > 0 ? s->size : 0, s->mtime > 0 ? s->mtime : 0,
		        known(s->ms, MI_MS_MAX), known(s->track, MI_NO_MAX), known(s->disc, MI_NO_MAX),
		        known(s->year, MI_YEAR_MAX), known(s->lyrics, MI_LYRICS_TAG));
		put_text(f, s->title);
		fputc('\t', f);
		put_text(f, s->artist);
		fputc('\t', f);
		put_text(f, s->album_artist);
		fputc('\t', f);
		put_text(f, s->album);
		fputc('\t', f);
		put_text(f, s->genre);
		fputc('\n', f);
	}
	if (ferror(f)) {
		atomic_abort(f, file);
		return false;
	}
	return atomic_commit(f, file);
}

/* ---------- reading ---------- */

static char *read_all(const char *path, long *size)
{
	FILE *f = fopen(path, "rb");
	char *buf = NULL;

	if (!f) return NULL;
	if (fseek(f, 0, SEEK_END) == 0 && (*size = ftell(f)) > 0 && *size <= MI_MAX &&
	    fseek(f, 0, SEEK_SET) == 0 && (buf = malloc((size_t)*size + 1)) &&
	    fread(buf, 1, (size_t)*size, f) == (size_t)*size) {
		buf[*size] = '\0';
	} else {
		free(buf);
		buf = NULL;
	}
	fclose(f);
	return buf;
}

/* The next line, ended in place, or NULL at the end. A last line with no
 * newline is a file cut short, and is not a line. */
static char *next_line(char **at, char *end)
{
	char *s = *at, *nl;

	if (s >= end || !(nl = memchr(s, '\n', (size_t)(end - s)))) return NULL;
	*nl = '\0';
	*at = nl + 1;
	return s;
}

/* The next field of the line at *s, unescaped where it lies and ended. *s
 * goes to the field after, or NULL when this was the line's last. NULL for
 * no field left or a bad escape. */
static char *field(char **s)
{
	char *p = *s, *out = p, *start = p;

	if (!p) return NULL;
	for (; *p && *p != '\t'; p++) {
		char c = *p;

		if (c == '\\') {
			p++;
			c = *p == '\\' ? '\\' : *p == 't' ? '\t' : *p == 'n' ? '\n' : *p == 'r' ? '\r' : 0;
			if (!c) return NULL;
		}
		*out++ = c;
	}
	*s = *p == '\t' ? p + 1 : NULL;
	*out = '\0';
	return start;
}

static bool number(char **s, long long most, long long *out)
{
	char *got = field(s), *end;
	long long v;

	if (!got || !got[0]) return false;
	v = strtoll(got, &end, 10);
	if (*end || v < 0 || v > most) return false;
	*out = v;
	return true;
}

static bool small(char **s, int most, int *out)
{
	long long v;

	if (!number(s, most, &v)) return false;
	*out = (int)v;
	return true;
}

static unsigned hash_of(const char *s)
{
	unsigned h = 2166136261u;

	for (; *s; s++) h = (h ^ (unsigned char)*s) * 16777619u;
	return h;
}

/* The table mi_find walks: open addressing, at most half full */
static bool table(mi_index *ix)
{
	int i, slots = 16;

	while (slots < ix->n * 2) slots *= 2;
	ix->slot = malloc((size_t)slots * sizeof *ix->slot);
	if (!ix->slot) return false;
	ix->slots = slots;
	for (i = 0; i < slots; i++) ix->slot[i] = -1;
	for (i = 0; i < ix->n; i++) {
		unsigned at = hash_of(ix->songs[i].path) & (unsigned)(slots - 1);

		while (ix->slot[at] >= 0) at = (at + 1) & (unsigned)(slots - 1);
		ix->slot[at] = i;
	}
	return true;
}

bool mi_load(const char *file, mi_index *out)
{
	char *at, *end, *line, *s, *w;
	long size = 0;
	int cap = 0;

	memset(out, 0, sizeof *out);
	if (!file || !(out->buf = read_all(file, &size))) return false;
	at = out->buf;
	end = out->buf + size;

	line = next_line(&at, end);
	if (!line || strcmp(line, MI_MAGIC)) goto bad;
	while ((s = line = next_line(&at, end))) {
		mi_song *g;

		if (!(w = field(&s)) || strcmp(w, "song")) goto bad;
		if (out->n == cap) {
			int more = cap ? cap * 2 : 256;
			mi_song *bigger;

			if (more > MI_SONGS || !(bigger = realloc(out->songs, (size_t)more * sizeof *bigger))) goto bad;
			out->songs = bigger;
			cap = more;
		}
		g = &out->songs[out->n];
		memset(g, 0, sizeof *g);
		if (!(g->path = field(&s)) || !g->path[0] ||
		    !number(&s, (long long)1 << 62, &g->size) || !number(&s, (long long)1 << 62, &g->mtime) ||
		    !small(&s, MI_MS_MAX, &g->ms) || !small(&s, MI_NO_MAX, &g->track) || !small(&s, MI_NO_MAX, &g->disc) ||
		    !small(&s, MI_YEAR_MAX, &g->year) || !small(&s, MI_LYRICS_TAG, &g->lyrics) ||
		    !(g->title = field(&s)) || !(g->artist = field(&s)) || !(g->album_artist = field(&s)) ||
		    !(g->album = field(&s)) || !(g->genre = field(&s)) || s)
			goto bad;
		out->n++;
	}
	/* What is left after the last whole line is a file cut short */
	if (at != end) goto bad;
	if (!table(out)) goto bad;
	return true;
bad:
	mi_free(out);
	return false;
}

void mi_free(mi_index *ix)
{
	free(ix->songs);
	free(ix->slot);
	free(ix->buf);
	memset(ix, 0, sizeof *ix);
}

const mi_song *mi_find(const mi_index *ix, const char *path)
{
	unsigned at;

	if (!ix || !ix->slots || !path) return NULL;
	at = hash_of(path) & (unsigned)(ix->slots - 1);
	while (ix->slot[at] >= 0) {
		if (!strcmp(ix->songs[ix->slot[at]].path, path)) return &ix->songs[ix->slot[at]];
		at = (at + 1) & (unsigned)(ix->slots - 1);
	}
	return NULL;
}
