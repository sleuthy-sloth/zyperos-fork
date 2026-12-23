/* SPDX-License-Identifier: GPL-3.0-only */
/* See keyhints.h. */
#include "keyhints.h"

#include <stdio.h>
#include <string.h>

int keyhints_rows(const key_hint *h, int n, int maxw, int gap, keyhint_width_fn width,
                  int start[KEYHINTS_MAX + 1])
{
	int i, rows = 0, used = 0;

	if (n > KEYHINTS_MAX) n = KEYHINTS_MAX;
	if (n <= 0) { start[0] = 0; return 0; }
	start[rows++] = 0;
	for (i = 0; i < n; i++) {
		int w = width(h[i].key, h[i].label);

		if (i > start[rows - 1] && used + gap + w > maxw && rows < KEYHINTS_MAX) {
			start[rows++] = i;
			used = w;
		} else {
			used += (i > start[rows - 1] ? gap : 0) + w;
		}
	}
	start[rows] = n;
	return rows;
}

int keyhints_one_row(key_hint *h, int n, int maxw, int gap, keyhint_width_fn width,
                     const char *first_out)
{
	if (n > KEYHINTS_MAX) n = KEYHINTS_MAX;
	while (n > 1) {
		int i, w = (n - 1) * gap, out = n - 1;

		for (i = 0; i < n; i++) w += width(h[i].key, h[i].label);
		if (w <= maxw) break;
		for (i = 0; first_out && i < n; i++)
			if (h[i].key && !strcmp(h[i].key, first_out)) { out = i; break; }
		first_out = NULL;
		memmove(&h[out], &h[out + 1], (size_t)(n - 1 - out) * sizeof h[0]);
		n--;
	}
	return n;
}

size_t keyhints_pack(const key_hint *h, int n, char *out, size_t on)
{
	size_t used;
	int i;

	if (!on) return 0;
	used = (size_t)snprintf(out, on, "%s", KEYHINTS_MARK);
	for (i = 0; i < n && used < on; i++)
		used += (size_t)snprintf(out + used, on - used, "%s\x1f%s\x1e",
		                         h[i].key ? h[i].key : "", h[i].label ? h[i].label : "");
	if (used >= on) { out[0] = '\0'; return 0; }
	return used;
}

const char *keyhints_legend(const key_hint *h, int n)
{
	static char buf[16][512];
	static unsigned turn;
	char *out = buf[turn++ % 16];

	keyhints_pack(h, n, out, sizeof buf[0]);
	return out;
}

bool keyhints_is(const char *text)
{
	return text && !strncmp(text, KEYHINTS_MARK, strlen(KEYHINTS_MARK));
}

int keyhints_unpack(const char *text, char *buf, size_t bn, key_hint *out, int max)
{
	size_t ml = strlen(KEYHINTS_MARK);
	char *p, *end;
	int n = 0;

	if (!text || strncmp(text, KEYHINTS_MARK, ml) || !bn) return 0;
	snprintf(buf, bn, "%s", text + ml);
	p = buf;
	while (*p && n < max) {
		char *sep = strchr(p, '\x1f');

		if (!sep) break;
		end = strchr(sep + 1, '\x1e');
		if (!end) break;
		*sep = '\0';
		*end = '\0';
		out[n].key = p;
		out[n].label = sep + 1;
		n++;
		p = end + 1;
	}
	return n;
}
