/* SPDX-License-Identifier: GPL-3.0-only */
/* See lyrfetch.h. */
#include "lyrfetch.h"

#include "net.h"       /* net_urlencode */
#include "rajson.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool lf_url(const char *base, const char *title, const char *artist, const char *album, int seconds,
            char *out, size_t n)
{
	char t[512], a[512], al[512];
	int w;

	if (!base || !title || !title[0] || !artist || !artist[0]) return false;
	net_urlencode(title, t, sizeof t);
	net_urlencode(artist, a, sizeof a);
	w = snprintf(out, n, "%s?track_name=%s&artist_name=%s", base, t, a);
	if (w < 0 || (size_t)w >= n) return false;
	if (album && album[0]) {
		int k;

		net_urlencode(album, al, sizeof al);
		k = snprintf(out + w, n - (size_t)w, "&album_name=%s", al);
		if (k < 0 || (size_t)k >= n - (size_t)w) return false;
		w += k;
	}
	/* LRCLIB takes a length of 1 to 3600 seconds */
	if (seconds >= 1 && seconds <= 3600) {
		int k = snprintf(out + w, n - (size_t)w, "&duration=%d", seconds);

		if (k < 0 || (size_t)k >= n - (size_t)w) return false;
	}
	return true;
}

/* A member's string, the caller's to free: NULL when it is not there, not a
 * string (null), or has nothing but space in it */
static char *words_of(jsv root, const char *name, size_t len)
{
	jsv v;
	char *text, *p;

	if (!js_member(root, name, &v)) return NULL;
	/* Unescaped, a string is never longer than it was */
	if (!(text = malloc(len + 1))) return NULL;
	if (!js_str(v, text, len + 1)) { free(text); return NULL; }
	for (p = text; *p == ' ' || *p == '\n' || *p == '\r' || *p == '\t'; p++) { }
	if (!*p) { free(text); return NULL; }
	return text;
}

lf_kind lf_words(const char *json, size_t len, char **out)
{
	jsv root, v;

	*out = NULL;
	if (!json || !len) return LF_NONE;
	root = js_root(json, len);
	if (js_member(root, "instrumental", &v) && js_is_true(v)) return LF_INSTRUMENTAL;
	if ((*out = words_of(root, "syncedLyrics", len))) return LF_SYNCED;
	if ((*out = words_of(root, "plainLyrics", len))) return LF_PLAIN;
	return LF_NONE;
}
