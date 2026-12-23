/* SPDX-License-Identifier: GPL-3.0-only */
/* See mp4songs.h. */
#include "mp4songs.h"

#include <stdlib.h>
#include <string.h>
#include <strings.h>

void ms_initial(const char *name, char out[5])
{
	unsigned char c = name ? (unsigned char)name[0] : 0;
	int n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 1, i;

	if (c >= 'a' && c <= 'z') c = (unsigned char)(c - 'a' + 'A');
	if (c < 0x80) {
		out[0] = (c >= 'A' && c <= 'Z') ? (char)c : '#';
		out[1] = '\0';
		return;
	}
	for (i = 0; i < n && name[i]; i++) out[i] = name[i];
	out[i] = '\0';
}

/* ---- sorting: qsort has no context, so what it sorts by stands here ------- */

static const ms_lib *g_m;
static const ml_lib *g_l;

static int by_title(const void *a, const void *b)
{
	const ms_song *x = &g_m->songs[*(const int *)a], *y = &g_m->songs[*(const int *)b];
	int c = strcasecmp(x->title, y->title);

	if (!c) c = strcasecmp(x->artist, y->artist);
	return c ? c : x->track - y->track;
}

static int by_number(const void *a, const void *b)
{
	const ms_song *x = &g_m->songs[*(const int *)a], *y = &g_m->songs[*(const int *)b];

	if (x->disc != y->disc) return x->disc - y->disc;
	if (x->no != y->no) return x->no - y->no;
	return x->track - y->track;
}

static int by_year(const void *a, const void *b)
{
	int x = *(const int *)a, y = *(const int *)b, c;

	if (g_m->albums[x].year != g_m->albums[y].year) {
		/* One with no year after those that have one */
		if (!g_m->albums[x].year) return 1;
		if (!g_m->albums[y].year) return -1;
		return g_m->albums[x].year - g_m->albums[y].year;
	}
	c = strcasecmp(g_l->albums[x].name, g_l->albums[y].name);
	return c ? c : x - y;
}

typedef struct { const char *name; int at; } name_at;

static int by_name(const void *a, const void *b)
{
	const name_at *x = a, *y = b;
	int c = strcasecmp(x->name, y->name);

	return c ? c : strcmp(x->name, y->name);
}

/* ---- who an album is by ------------------------------------------------------ */

/* What the songs of `al` agree on in the tag `pick` gives: the one value all
 * that have it share, or NULL (none has it, or they differ). `all`: every
 * song must have it. */
static const char *agreed(const ml_lib *l, const mi_index *ix, const ml_album *al,
                          const char *(*pick)(const mi_song *), bool all)
{
	const char *got = NULL;
	int i;

	for (i = 0; i < al->n; i++) {
		const mi_song *g = mi_find(ix, l->tracks[al->first + i].path);
		const char *v = g ? pick(g) : "";

		if (!v[0]) { if (all) return NULL; continue; }
		if (got && strcmp(got, v)) return NULL;
		got = v;
	}
	return got;
}

static const char *pick_album_artist(const mi_song *g) { return g->album_artist; }
static const char *pick_artist(const mi_song *g) { return g->artist; }

/* ---- the build ----------------------------------------------------------------- */

void ms_free(ms_lib *m)
{
	free(m->songs);
	free(m->az);
	free(m->order);
	free(m->albums);
	free(m->artists);
	free(m->albums_of);
	free(m->names);
	memset(m, 0, sizeof *m);
}

bool ms_build(const ml_lib *l, const mi_index *ix, ms_lib *out)
{
	const char **by = NULL;      /* each album's artist; each Singles song's after them */
	name_at *names = NULL;
	int nsongs = 0, nby, i, k, n, uniq;
	size_t bytes = 0;
	char *w;

	memset(out, 0, sizeof *out);
	for (i = 0; i < l->nalbums; i++)
		if (l->albums[i].kind == ML_MUSIC) nsongs += l->albums[i].n;
	out->songs = calloc((size_t)nsongs + 1, sizeof *out->songs);
	out->az = calloc((size_t)nsongs + 1, sizeof *out->az);
	out->order = calloc((size_t)nsongs + 1, sizeof *out->order);
	out->albums = calloc((size_t)l->nalbums + 1, sizeof *out->albums);
	out->albums_of = calloc((size_t)l->nalbums + 1, sizeof *out->albums_of);
	by = calloc((size_t)l->nalbums + (size_t)nsongs + 1, sizeof *by);
	names = calloc((size_t)l->nalbums + (size_t)nsongs + 1, sizeof *names);
	if (!out->songs || !out->az || !out->order || !out->albums || !out->albums_of || !by || !names)
		goto bad;
	out->nalbums = l->nalbums;

	/* The songs, and who each album is by. An artist's folder is the one
	 * its albums are in (ml_artist), found by the album's place. */
	nby = l->nalbums;
	for (i = 0, k = 0; i < l->nalbums; i++) {
		const ml_album *al = &l->albums[i];
		ms_album *ma = &out->albums[i];
		const char *folder = "", *a;
		bool whole = true, numbered = true;
		int j;

		ma->artist = -1;
		by[i] = NULL;
		if (al->kind != ML_MUSIC) continue;
		for (j = 0; j < l->nartists; j++)
			if (i >= l->artists[j].first && i < l->artists[j].first + l->artists[j].n) folder = l->artists[j].name;
		a = al->singles ? "" : agreed(l, ix, al, pick_album_artist, false);
		if (!al->singles && !a) a = agreed(l, ix, al, pick_artist, true);
		if (!al->singles && !a) a = folder;
		by[i] = a;
		ma->first = k;
		ma->n = al->n;
		for (j = 0; j < al->n; j++, k++) {
			const ml_track *t = &l->tracks[al->first + j];
			const mi_song *g = mi_find(ix, t->path);
			ms_song *s = &out->songs[k];

			s->track = al->first + j;
			s->album = i;
			s->title = g && g->title[0] ? g->title : t->name;
			s->artist = g && g->artist[0] ? g->artist : a;
			s->ms = g ? g->ms : 0;
			s->no = g ? g->track : 0;
			s->disc = g ? g->disc : 0;
			if (!s->ms) whole = false;
			if (!s->no) numbered = false;
			if (g && g->year && !ma->year) ma->year = g->year;
			ma->ms += s->ms;
			out->total_ms += s->ms;
			out->order[k] = k;
			out->az[k] = k;
			/* A single is by its own artist, who may have no album */
			if (al->singles && s->artist[0]) by[nby++] = s->artist;
		}
		if (!whole) ma->ms = 0;
		/* In the order they play: by the tags' numbers when every song has
		 * one, else the folder's, which is the file names' */
		if (numbered && al->n > 1) {
			g_m = out;
			qsort(&out->order[ma->first], (size_t)ma->n, sizeof *out->order, by_number);
		}
	}
	out->nsongs = nsongs;
	g_m = out;
	qsort(out->az, (size_t)nsongs, sizeof *out->az, by_title);

	/* The artists: every name an album or a single is by, once, by name */
	for (i = 0, n = 0; i < nby; i++)
		if (by[i] && by[i][0]) names[n++] = (name_at){ by[i], i };
	qsort(names, (size_t)n, sizeof *names, by_name);
	for (i = 0, uniq = 0; i < n; i++)
		if (!i || strcmp(names[i].name, names[i - 1].name)) { uniq++; bytes += strlen(names[i].name) + 1; }
	out->artists = calloc((size_t)uniq + 1, sizeof *out->artists);
	out->names = malloc(bytes + 1);
	if (!out->artists || !out->names) goto bad;
	w = out->names;
	for (i = 0; i < n; i++) {
		ms_artist *ar;

		if (!i || strcmp(names[i].name, names[i - 1].name)) {
			size_t len = strlen(names[i].name) + 1;

			ar = &out->artists[out->nartists++];
			memcpy(w, names[i].name, len);
			ar->name = w;
			w += len;
		}
		ar = &out->artists[out->nartists - 1];
		if (names[i].at < l->nalbums) out->albums[names[i].at].artist = out->nartists - 1;
		else ar->nsongs++;       /* a single by it */
	}
	/* Each artist's albums, oldest first */
	for (i = 0, k = 0; i < out->nartists; i++) {
		ms_artist *ar = &out->artists[i];
		int j;

		ar->first = k;
		for (j = 0; j < l->nalbums; j++)
			if (out->albums[j].artist == i) {
				out->albums_of[k++] = j;
				ar->n++;
				ar->nsongs += out->albums[j].n;
			}
		g_m = out;
		g_l = l;
		qsort(&out->albums_of[ar->first], (size_t)ar->n, sizeof *out->albums_of, by_year);
	}
	free(by);
	free(names);
	return true;
bad:
	free(by);
	free(names);
	ms_free(out);
	return false;
}

int ms_songs_by(const ml_lib *l, const ms_lib *m, int artist, int *out, int max)
{
	const ms_artist *ar;
	int n = 0, i, j;

	if (artist < 0 || artist >= m->nartists) return 0;
	ar = &m->artists[artist];
	for (i = 0; i < ar->n; i++) {
		const ms_album *ma = &m->albums[m->albums_of[ar->first + i]];

		for (j = 0; j < ma->n && n < max; j++) out[n++] = m->order[ma->first + j];
	}
	/* Singles' that are by it, in the songs' own order by title */
	for (i = 0; i < m->nsongs && n < max; i++) {
		const ms_song *s = &m->songs[m->az[i]];

		if (l->albums[s->album].singles && !strcmp(s->artist, ar->name)) out[n++] = m->az[i];
	}
	return n;
}
