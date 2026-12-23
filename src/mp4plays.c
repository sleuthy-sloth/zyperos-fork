/* SPDX-License-Identifier: GPL-3.0-only */
/* See mp4plays.h. The file:
 *
 *   ZyperOS music plays 1
 *   play <TAB> count <TAB> last <TAB> path
 *
 * The path last and to the line's end, so it needs no escape but a line's
 * end, which no path on the card has (exFAT allows none). */
#include "mp4plays.h"

#include "atomic.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MP_MAGIC "ZyperOS music plays 1"
#define MP_LINE  4096

void mp_free(mp_plays *p)
{
	int i;

	for (i = 0; i < p->n; i++) free(p->plays[i].song);
	free(p->plays);
	memset(p, 0, sizeof *p);
}

static mp_play *add(mp_plays *p, const char *song)
{
	if (p->n == p->cap) {
		int more = p->cap ? p->cap * 2 : 128;
		mp_play *bigger = realloc(p->plays, (size_t)more * sizeof *bigger);

		if (!bigger) return NULL;
		p->plays = bigger;
		p->cap = more;
	}
	if (!(p->plays[p->n].song = strdup(song))) return NULL;
	p->plays[p->n].count = 0;
	p->plays[p->n].last = 0;
	return &p->plays[p->n++];
}

bool mp_bump(mp_plays *p, const char *song, long long now)
{
	mp_play *e = NULL;
	int i;

	if (!song || !song[0] || strpbrk(song, "\n\r")) return false;
	for (i = 0; i < p->n && !e; i++)
		if (!strcmp(p->plays[i].song, song)) e = &p->plays[i];
	if (!e && !(e = add(p, song))) return false;
	e->count++;
	e->last = now;
	return true;
}

bool mp_load(const char *file, mp_plays *out)
{
	FILE *f = fopen(file, "rb");
	char line[MP_LINE];

	memset(out, 0, sizeof *out);
	if (!f) return false;
	if (!fgets(line, sizeof line, f) || strcmp(line, MP_MAGIC "\n")) { fclose(f); return false; }
	while (fgets(line, sizeof line, f)) {
		long long last;
		int count, at = 0;
		size_t len = strlen(line);
		mp_play *e;

		/* A line with no end is a file cut short: what came before it stands */
		if (!len || line[len - 1] != '\n') break;
		line[len - 1] = '\0';
		int k;

		if (sscanf(line, "play\t%d\t%lld\t%n", &count, &last, &at) != 2 || at <= 0 || !line[at] || count <= 0) continue;
		/* A song on two lines (a file put together by hand) is in the
		 * record once: its counts together, its latest time */
		for (k = 0, e = NULL; k < out->n && !e; k++)
			if (!strcmp(out->plays[k].song, line + at)) e = &out->plays[k];
		if (e) {
			e->count += count;
			if (last > e->last) e->last = last;
			continue;
		}
		if (!(e = add(out, line + at))) break;
		e->count = count;
		e->last = last;
	}
	fclose(f);
	return true;
}

bool mp_save(const char *file, const mp_plays *p)
{
	FILE *f = atomic_open(file, 0644);
	int i;

	if (!f) return false;
	fputs(MP_MAGIC "\n", f);
	for (i = 0; i < p->n; i++) fprintf(f, "play\t%d\t%lld\t%s\n", p->plays[i].count, p->plays[i].last, p->plays[i].song);
	if (ferror(f)) { atomic_abort(f, file); return false; }
	return atomic_commit(f, file);
}

/* qsort has no context: the record being ordered stands here */
static const mp_plays *g_p;

static int by_last(const void *a, const void *b)
{
	const mp_play *x = &g_p->plays[*(const int *)a], *y = &g_p->plays[*(const int *)b];

	if (x->last != y->last) return x->last > y->last ? -1 : 1;
	return *(const int *)a - *(const int *)b;
}

static int by_count(const void *a, const void *b)
{
	const mp_play *x = &g_p->plays[*(const int *)a], *y = &g_p->plays[*(const int *)b];

	if (x->count != y->count) return y->count - x->count;
	return by_last(a, b);
}

static int top(const mp_plays *p, int *out, int max, int (*cmp)(const void *, const void *))
{
	int *all = malloc(sizeof *all * (size_t)(p->n ? p->n : 1)), i, n;

	if (!all) return 0;
	for (i = 0; i < p->n; i++) all[i] = i;
	g_p = p;
	qsort(all, (size_t)p->n, sizeof *all, cmp);
	n = p->n < max ? p->n : max;
	memcpy(out, all, (size_t)n * sizeof *out);
	free(all);
	return n;
}

int mp_recent(const mp_plays *p, int *out, int max) { return top(p, out, max, by_last); }
int mp_most(const mp_plays *p, int *out, int max) { return top(p, out, max, by_count); }
