/* SPDX-License-Identifier: GPL-3.0-only */
/* Border's pictures on File Transfer's page. See src/border_share.h. */
#include "border_share.h"

#include "hare.h"
#include "i18n.h"
#include "pathat.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define OWN_FILE "Border.png"

static struct {
	char card[512];
	int w, h, n;
	border_sys *sys;
	void (*placed)(const char *tag);
} g;

void border_share_end(void)
{
	free(g.sys);
	memset(&g, 0, sizeof g);
}

void border_share_begin(const char *card, int w, int h, const border_sys *sys, int n, void (*placed)(const char *tag))
{
	border_share_end();
	if (n <= 0 || !(g.sys = malloc((size_t)n * sizeof *sys))) return;
	memcpy(g.sys, sys, (size_t)n * sizeof *sys);
	snprintf(g.card, sizeof g.card, "%s", card);
	g.w = w;
	g.h = h;
	g.n = n;
	g.placed = placed;
}

/* The system by its folder, letter for letter: no other text of a request
 * reaches a path */
static const border_sys *sys_of(const char *folder)
{
	for (int i = 0; i < g.n; i++)
		if (!strcmp(g.sys[i].folder, folder)) return &g.sys[i];
	return NULL;
}

/* Its picture's path from the card's root; false for none */
static bool rel_of(const border_sys *s, char *out, size_t n)
{
	char p[1024];

	if (!border_own_find(g.card, s->folder, s->tag, p, sizeof p)) return false;
	return snprintf(out, n, "%s", p + strlen(g.card) + 1) < (int)n;
}

static bool is_own(const char *rel) { return !strncmp(rel, "Borders/", 8); }

int border_share_open(const char *folder)
{
	const border_sys *s = sys_of(folder);
	char rel[1024];
	int root, fd;

	if (!s || !rel_of(s, rel, sizeof rel) || (root = at_root(g.card)) < 0) return -1;
	fd = at_open(root, rel, O_RDONLY, 0);
	close(root);
	return fd;
}

char *border_share_list(size_t *len, char *why, size_t wn)
{
	hj j = { .max = 1024 * 1024 };
	char num[160], rel[1024], path[1600];
	struct stat st;

	snprintf(num, sizeof num, "{\"w\":%d,\"h\":%d,\"items\":[", g.w, g.h);
	hj_lit(&j, num);
	for (int i = 0; i < g.n; i++) {
		const border_sys *s = &g.sys[i];

		hj_lit(&j, i ? ",{\"f\":" : "{\"f\":");
		hj_str(&j, s->folder);
		hj_lit(&j, ",\"n\":");
		hj_str(&j, s->name);
		hj_lit(&j, ",\"i\":");
		hj_str(&j, s->icon);
		if (s->w > 0 && s->h > 0) {
			snprintf(num, sizeof num, ",\"g\":[%d,%d,%d,%d]", s->x, s->y, s->w, s->h);
			hj_lit(&j, num);
		}
		hj_lit(&j, s->room ? ",\"room\":true" : ",\"room\":false");
		if (rel_of(s, rel, sizeof rel)) {
			snprintf(path, sizeof path, "%s/%s", g.card, rel);
			if (stat(path, &st) != 0) st = (struct stat){ 0 };
			snprintf(num, sizeof num, ",\"pic\":\"%lld-%lld\",\"own\":%s", (long long)st.st_mtime,
			         (long long)st.st_size, is_own(rel) ? "true" : "false");
			hj_lit(&j, num);
		}
		hj_lit(&j, "}");
	}
	hj_lit(&j, "]}");
	return hj_done(&j, len, why, wn);
}

/* Whether the file is a PNG that fits, whole to its end mark; why not into
 * `why` */
static bool fits(int fd, char *why, size_t wn)
{
	static const unsigned char END[8] = { 'I', 'E', 'N', 'D', 0xAE, 0x42, 0x60, 0x82 };
	unsigned char head[24], tail[8];
	int w = 0, h = 0;

	if (pread(fd, head, sizeof head, 0) != (ssize_t)sizeof head) memset(head, 0, sizeof head);
	switch (border_png_fit(head, sizeof head, g.w, g.h, &w, &h)) {
	case BORDER_FIT_OK:
		if (pread(fd, tail, sizeof tail, lseek(fd, 0, SEEK_END) - (off_t)sizeof tail) == (ssize_t)sizeof tail &&
		    !memcmp(tail, END, sizeof END))
			return true;
		/* fall through: cut on its way */
	case BORDER_FIT_NOT_PNG:
		snprintf(why, wn, "%s", T(S_HARE_BORDER_NOT_PNG));
		return false;
	default:
		snprintf(why, wn, T(S_HARE_BORDER_NOT_FIT), w, h, g.w, g.h);
		return false;
	}
}

static bool copy(int in, int out)
{
	char buf[16384];
	off_t at = 0;
	ssize_t n;

	while ((n = pread(in, buf, sizeof buf, at)) > 0) {
		if (write(out, buf, (size_t)n) != n) return false;
		at += n;
	}
	return n == 0 && fsync(out) == 0;
}

bool border_share_place(const char *folder, const char *from, char *why, size_t wn)
{
	const border_sys *s = sys_of(folder);
	char rel[1024], part[1100];
	int in, out = -1, root = -1;
	bool ok = false;

	snprintf(why, wn, "%s", T(S_HARE_NOT_PLACED));
	if (!s || (in = open(from, O_RDONLY)) < 0) return false;
	if (!fits(in, why, wn)) { close(in); return false; }
	/* Over the one there is, so this one is the first by name */
	if (!rel_of(s, rel, sizeof rel) || !is_own(rel)) snprintf(rel, sizeof rel, "Borders/%s/" OWN_FILE, s->folder);
	snprintf(part, sizeof part, "%s.part", rel);
	if ((root = at_root(g.card)) >= 0) {
		char dir[128];
		int d;

		snprintf(dir, sizeof dir, "Borders/%s", s->folder);
		if ((d = at_dir(root, dir, true)) >= 0) close(d);
		out = at_open(root, part, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	}
	if (out >= 0) {
		ok = copy(in, out);
		ok = close(out) == 0 && ok;
		ok = ok && at_rename(root, part, rel) == 0;
		if (!ok) at_unlink(root, part, 0);
	}
	if (root >= 0) close(root);
	close(in);
	if (ok && g.placed) g.placed(s->tag);
	return ok;
}

bool border_share_remove(const char *folder, char *why, size_t wn)
{
	const border_sys *s = sys_of(folder);
	char rel[1024];
	int root;
	bool ok = false;

	snprintf(why, wn, "%s", T(S_HARE_COULD_NOT));
	if (!s || !rel_of(s, rel, sizeof rel) || !is_own(rel) || (root = at_root(g.card)) < 0) return false;
	ok = at_unlink(root, rel, 0) == 0;
	close(root);
	return ok;
}
