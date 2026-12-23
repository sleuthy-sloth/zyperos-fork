/* SPDX-License-Identifier: GPL-3.0-only */
/* See lyrics.h. */
#include "lyrics.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* No song's words come near this; a text past it is cut there */
#define LYR_MAX   (256 * 1024)
#define LYR_LINES 4000

void lyr_free(lyr_text *l)
{
	free(l->lines);
	free(l->buf);
	memset(l, 0, sizeof *l);
}

bool lyr_file_for(const char *song, char *out, int n)
{
	const char *dot = strrchr(song, '.'), *slash = strrchr(song, '/');
	int stem = dot && (!slash || dot > slash) ? (int)(dot - song) : (int)strlen(song);

	return snprintf(out, (size_t)n, "%.*s.lrc", stem, song) < n;
}

/* A time tag at `p`, "[mm:ss]", "[mm:ss.x]", "[mm:ss.xx]" or "[mm:ss.xxx]"
 * (a colon for the dot too): its ms and where it ends, or NULL when what is
 * there is not one */
static const char *time_tag(const char *p, int *ms)
{
	int min = 0, sec = 0, frac = 0, digits = 0, scale = 100;

	if (*p != '[' || p[1] < '0' || p[1] > '9') return NULL;
	for (p++; *p >= '0' && *p <= '9' && digits < 4; p++, digits++) min = min * 10 + (*p - '0');
	if (*p != ':') return NULL;
	p++;
	if (p[0] < '0' || p[0] > '9' || p[1] < '0' || p[1] > '9') return NULL;
	sec = (p[0] - '0') * 10 + (p[1] - '0');
	p += 2;
	if (*p == '.' || *p == ':') {
		for (p++; *p >= '0' && *p <= '9'; p++) {
			frac += (*p - '0') * scale;
			scale /= 10;
		}
	}
	if (*p != ']' || sec > 59) return NULL;
	*ms = (min * 60 + sec) * 1000 + frac;
	return p + 1;
}

/* A tag that is no words, "[ar:...]", "[offset:...]": where it ends, or
 * NULL. Its offset into `off` when it is that one. */
static const char *note_tag(const char *p, int *off)
{
	const char *end, *q;

	if (*p != '[') return NULL;
	for (q = p + 1; (*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z') || *q == '#'; q++) { }
	if (q == p + 1 || *q != ':' || !(end = strchr(q, ']'))) return NULL;
	if (!strncmp(p + 1, "offset:", 7)) *off = atoi(p + 8);
	return end + 1;
}

static int by_time(const void *a, const void *b)
{
	const lyr_line *x = a, *y = b;

	if (x->ms != y->ms) return x->ms - y->ms;
	return x->text < y->text ? -1 : x->text > y->text;
}

bool lyr_parse(const char *text, lyr_text *out)
{
	size_t len = text ? strlen(text) : 0;
	char *p, *end;
	int cap = 0, off = 0, words = 0, i, last;
	bool timed = false;

	memset(out, 0, sizeof *out);
	if (!len) return false;
	if (len > LYR_MAX) len = LYR_MAX;
	if (!(out->buf = malloc(len + 1))) return false;
	memcpy(out->buf, text, len);
	out->buf[len] = '\0';
	p = out->buf;
	/* A byte order mark before the first line: a Windows editor's */
	if (!strncmp(p, "\xef\xbb\xbf", 3)) p += 3;
	end = out->buf + len;
	while (p < end && out->n < LYR_LINES) {
		char *nl = memchr(p, '\n', (size_t)(end - p)), *line = p, *e;
		int times[16], nt = 0, t;
		const char *q;

		p = nl ? nl + 1 : end;
		e = nl ? nl : end;
		while (e > line && (e[-1] == '\r' || e[-1] == ' ' || e[-1] == '\t')) e--;
		*e = '\0';
		while (*line == ' ' || *line == '\t') line++;
		/* Its times, then its notes; what is left is its words */
		for (;;) {
			if ((q = time_tag(line, &t))) { if (nt < 16) times[nt++] = t; line = (char *)q; continue; }
			if (!nt && (q = note_tag(line, &off))) { line = (char *)q; if (!*line) { line = NULL; } break; }
			break;
		}
		if (!line) continue;                 /* a note alone on its line */
		while (*line == ' ') line++;
		if (nt) timed = true;
		if (*line) words++;
		if (out->n + (nt ? nt : 1) > cap) {
			int more = cap ? cap * 2 : 128;
			lyr_line *bigger = realloc(out->lines, (size_t)more * sizeof *bigger);

			if (!bigger) break;
			out->lines = bigger;
			cap = more;
		}
		if (!nt) out->lines[out->n++] = (lyr_line){ -1, line };
		for (i = 0; i < nt && out->n < cap; i++) out->lines[out->n++] = (lyr_line){ times[i], line };
	}
	if (!words) { lyr_free(out); return false; }
	out->timed = timed;
	if (timed) {
		/* A timed text's lines with no time are its heading or its credits:
		 * no place in the song, left out. The rest in time order (a line
		 * with several times is sung at each), every time moved by the
		 * offset, sooner for a positive one. */
		for (i = 0, last = 0; i < out->n; i++)
			if (out->lines[i].ms >= 0) {
				out->lines[last] = out->lines[i];
				out->lines[last].ms -= off;
				if (out->lines[last].ms < 0) out->lines[last].ms = 0;
				last++;
			}
		out->n = last;
		qsort(out->lines, (size_t)out->n, sizeof *out->lines, by_time);
	} else {
		/* Empty lines at the start and the end are no pauses */
		for (i = 0; i < out->n && !out->lines[i].text[0]; i++) { }
		memmove(out->lines, out->lines + i, (size_t)(out->n - i) * sizeof *out->lines);
		out->n -= i;
		while (out->n > 0 && !out->lines[out->n - 1].text[0]) out->n--;
	}
	return out->n > 0;
}

int lyr_at(const lyr_text *l, int ms)
{
	int lo = 0, hi = l->n - 1, at = -1;

	if (!l->timed) return -1;
	while (lo <= hi) {
		int mid = (lo + hi) / 2;

		if (l->lines[mid].ms <= ms) { at = mid; lo = mid + 1; }
		else hi = mid - 1;
	}
	return at;
}
