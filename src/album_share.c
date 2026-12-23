/* SPDX-License-Identifier: GPL-3.0-only */
/* Album's pictures for File Transfer's page. See src/album_share.h. */
#include "album_share.h"

#include "hare.h"
#include "pathat.h"
#include "shotname.h"

#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* The list of a card of 40,000 pictures, about */
#define LIST_MAX (8u * 1024 * 1024)

static struct {
	char card[512];
	alb_sys *sys;
	char (*folder)[256];
	int nsys, openbor;
	pthread_t t;
	bool started, joined;
	atomic_bool stop, done;
	alb_item *it;
	int n;
} g;

static void *read_card(void *unused)
{
	(void)unused;
	g.n = alb_scan(g.card, g.sys, g.nsys, g.openbor, &g.stop, &g.it);
	atomic_store(&g.done, true);
	return NULL;
}

static void forget(void)
{
	if (g.started && !g.joined) {
		atomic_store(&g.stop, true);
		pthread_join(g.t, NULL);
	}
	free(g.it);
	g.it = NULL;
	g.n = 0;
	g.started = g.joined = false;
	atomic_store(&g.stop, false);
	atomic_store(&g.done, false);
}

void album_share_end(void)
{
	forget();
	free(g.sys);
	free(g.folder);
	g.sys = NULL;
	g.folder = NULL;
	g.card[0] = 0;
}

void album_share_begin(const char *card, const alb_sys *sys, int nsys, int openbor)
{
	album_share_end();
	g.sys = calloc((size_t)(nsys > 0 ? nsys : 1), sizeof *g.sys);
	g.folder = calloc((size_t)(nsys > 0 ? nsys : 1), sizeof *g.folder);
	g.nsys = g.sys && g.folder ? nsys : 0;
	g.openbor = openbor;
	for (int i = 0; i < g.nsys; i++) {
		snprintf(g.folder[i], sizeof g.folder[i], "%s", sys[i].folder ? sys[i].folder : "");
		g.sys[i].folder = g.folder[i];
	}
	snprintf(g.card, sizeof g.card, "%s", card);
}

char *album_share_list(size_t *len, char *why, size_t wn)
{
	hj j = { .max = LIST_MAX };

	if (!g.card[0]) return NULL;
	if (!g.started) {
		g.started = true;
		g.joined = false;
		if (pthread_create(&g.t, NULL, read_card, NULL) != 0) {
			g.joined = true;
			read_card(NULL);
		}
	}
	if (!atomic_load(&g.done)) {
		hj_lit(&j, "{\"wait\":true}");
		return hj_done(&j, len, why, wn);
	}
	if (!g.joined) pthread_join(g.t, NULL);
	g.joined = true;
	hj_lit(&j, "{\"items\":[");
	for (int i = 0; i < g.n; i++) {
		const alb_item *it = &g.it[i];
		const char *base = alb_base(it), *dot = strrchr(base, '.');
		int y, mo, d, h, mi, s;
		char w[32], n[256];

		shot_parts(it->when, &y, &mo, &d, &h, &mi, &s);
		snprintf(w, sizeof w, "%04d-%02d-%02d %02d:%02d", y, mo, d, h, mi);
		snprintf(n, sizeof n, "%.*s", it->glen ? (int)it->glen : (int)(dot ? dot - base : (long)strlen(base)), base);
		hj_lit(&j, i ? ",{\"p\":" : "{\"p\":");
		hj_str(&j, it->path);
		hj_lit(&j, ",\"w\":");
		hj_str(&j, w);
		hj_lit(&j, ",\"n\":");
		hj_str(&j, n);
		hj_lit(&j, "}");
	}
	hj_lit(&j, "]}");
	/* The next open of the page reads the card again */
	forget();
	return hj_done(&j, len, why, wn);
}

bool album_share_ok(const char *rel)
{
	static const char *const in[] = { SHOT_DIR "/", ALB_PICTURES_DIR "/", SHOT_OPENBOR_DIR "/" };
	const char *base = strrchr(rel, '/');
	bool under = false;

	for (size_t i = 0; i < sizeof in / sizeof *in; i++)
		if (!strncmp(rel, in[i], strlen(in[i]))) under = true;
	if (!under || !base || !(alb_listed(base + 1) || shot_parse(base + 1, NULL, 0, NULL))) return false;
	/* No part that is empty or starts with a dot: none of Album's does */
	for (const char *s = rel; ; s++) {
		if (*s == '/' || *s == '.' || !*s) return false;
		if (!(s = strchr(s, '/'))) return true;
	}
}

int album_share_open(const char *rel)
{
	int root, fd;

	if (!g.card[0] || !album_share_ok(rel) || (root = at_root(g.card)) < 0) return -1;
	fd = at_open(root, rel, O_RDONLY, 0);
	close(root);
	return fd;
}
