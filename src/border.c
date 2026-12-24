/* SPDX-License-Identifier: GPL-3.0-only */
/* Border, a display row. See src/border.h. */
#include "border.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "dmodefit.h"

static const char *const IDS[BORDER_KINDS] = {
	[BORDER_OFF]  = "off",
	[BORDER_BLUR] = "blur",
	[BORDER_OWN]  = "own",
	[BORDER_HANDHELD] = "handheld",
	[BORDER_WHOLE] = "whole",
};

const char *border_id(border_kind k)
{
	return k >= 0 && k < BORDER_KINDS ? IDS[k] : IDS[BORDER_OFF];
}

border_kind border_parse(const char *word)
{
	int k;

	if (!word) return BORDER_OFF;
	for (k = 0; k < BORDER_KINDS; k++)
		if (!strcmp(word, IDS[k])) return (border_kind)k;
	return BORDER_OFF;
}

str_id border_label_id(border_kind k)
{
	return k == BORDER_BLUR ? S_GAMEMENU_BORDER_BLUR : k == BORDER_OWN ? S_GAMEMENU_BORDER_OWN
	     : k == BORDER_HANDHELD ? S_GAMEMENU_BORDER_HANDHELD : k == BORDER_WHOLE ? S_GAMEMENU_BORDER_WHOLE
	     : S_MENU_OFF_TITLE;
}

str_id border_note_id(border_kind k)
{
	return k == BORDER_BLUR ? S_GAMEMENU_BORDER_BLUR_NOTE : k == BORDER_OWN ? S_GAMEMENU_BORDER_OWN_NOTE
	     : k == BORDER_HANDHELD ? S_GAMEMENU_BORDER_HANDHELD_NOTE
	     : k == BORDER_WHOLE ? S_GAMEMENU_BORDER_WHOLE_NOTE : S_GAMEMENU_BORDER_OFF_NOTE;
}

void border_key(const char *tag, char *out, size_t n)
{
	snprintf(out, n, "%s%s", BORDER_SETTING_PREFIX, tag ? tag : "");
}

border_offer border_offer_make(bool room, bool blur_here, bool own, bool frame, bool whole)
{
	border_offer o;

	o.blur = room && blur_here;
	o.own = room && own;
	o.handheld = frame;
	o.whole = frame && whole;
	return o;
}

bool border_row_shows(border_offer o, bool room)
{
	return room || o.handheld;
}

bool border_is_frame(border_kind k)
{
	return k == BORDER_HANDHELD || k == BORDER_WHOLE;
}

border_kind border_in_mode(border_kind k, const char *mode)
{
	return border_is_frame(k) && (!mode || strcmp(mode, "integer") != 0) ? BORDER_OFF : k;
}

int border_offered(border_offer o, border_kind *out)
{
	int n = 0;

	out[n++] = BORDER_OFF;
	if (o.blur) out[n++] = BORDER_BLUR;
	if (o.handheld) out[n++] = BORDER_HANDHELD;
	if (o.handheld && o.whole) out[n++] = BORDER_WHOLE;
	if (o.own) out[n++] = BORDER_OWN;
	return n;
}

border_kind border_shown(border_kind kept, border_offer o)
{
	if (kept == BORDER_BLUR && !o.blur) return BORDER_OFF;
	if (kept == BORDER_OWN && !o.own) return BORDER_OFF;
	if ((kept == BORDER_HANDHELD || kept == BORDER_WHOLE) && !o.handheld) return BORDER_OFF;
	if (kept == BORDER_WHOLE && !o.whole) return BORDER_OFF;
	return kept >= 0 && kept < BORDER_KINDS ? kept : BORDER_OFF;
}

border_kind border_step(border_kind k, int d, border_offer o)
{
	border_kind list[BORDER_KINDS];
	int n = border_offered(o, list), i, at = 0;

	k = border_shown(k, o);
	for (i = 0; i < n; i++)
		if (list[i] == k) at = i;
	return list[((at + (d < 0 ? -1 : 1)) % n + n) % n];
}

bool border_room(const char *mode, int src_w, int src_h, double aspect, int surf_w, int surf_h)
{
	dmode_rect r;

	if (!mode || surf_w <= 0 || surf_h <= 0) return false;
	/* Sharp Pixels, Zoomed takes the larger of the two scales that reach
	 * the edges, so it covers the surface whatever the picture is */
	if (src_w <= 0 || src_h <= 0)
		return strcmp(mode, "stretch") != 0 && strcmp(mode, "fill") != 0 && strcmp(mode, "overscale") != 0;
	r = dmode_fit(mode, src_w, src_h, aspect, surf_w, surf_h);
	/* A rect reaching past the surface covers it that way (fill, overscale) */
	return r.x > 0 || r.y > 0 || r.x + r.w < surf_w || r.y + r.h < surf_h;
}

const char *border_nextui_tag(const char *tag)
{
	static const char *const MAP[][2] = { { "NES", "FC" }, { "PS1", "PS" } };
	size_t i;

	for (i = 0; tag && i < sizeof MAP / sizeof MAP[0]; i++)
		if (!strcmp(tag, MAP[i][0])) return MAP[i][1];
	return NULL;
}

/* The first PNG by name in `dir`, or false */
static bool first_png(const char *dir, char *out, size_t n)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	char best[256] = "";

	if (!d) return false;
	while ((e = readdir(d))) {
		size_t l = strlen(e->d_name);

		if (e->d_name[0] == '.' || l < 5 || strcasecmp(e->d_name + l - 4, ".png")) continue;
		if (!best[0] || strcmp(e->d_name, best) < 0) snprintf(best, sizeof best, "%s", e->d_name);
	}
	closedir(d);
	if (!best[0]) return false;
	snprintf(out, n, "%s/%s", dir, best);
	return true;
}

bool border_own_find(const char *card, const char *folder, const char *tag, char *out, size_t n)
{
	char dir[1024];
	const char *nt = border_nextui_tag(tag);

	snprintf(dir, sizeof dir, "%s/Borders/%s", card, folder);
	if (first_png(dir, out, n)) return true;
	snprintf(dir, sizeof dir, "%s/Overlays/%s", card, tag);
	if (first_png(dir, out, n)) return true;
	if (nt) {
		snprintf(dir, sizeof dir, "%s/Overlays/%s", card, nt);
		if (first_png(dir, out, n)) return true;
	}
	out[0] = '\0';
	return false;
}

static long be32(const unsigned char *p)
{
	return (long)p[0] << 24 | (long)p[1] << 16 | (long)p[2] << 8 | p[3];
}

border_fit border_png_fit(const unsigned char *head, size_t n, int w, int h, int *pw, int *ph)
{
	static const unsigned char SIG[8] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n' };
	long iw, ih;

	*pw = *ph = 0;
	if (n < 24 || memcmp(head, SIG, 8) || memcmp(head + 12, "IHDR", 4)) return BORDER_FIT_NOT_PNG;
	iw = be32(head + 16);
	ih = be32(head + 20);
	if (iw <= 0 || ih <= 0 || iw > 0x7fffffffL || ih > 0x7fffffffL) return BORDER_FIT_NOT_PNG;
	*pw = (int)iw;
	*ph = (int)ih;
	if (iw > BORDER_PNG_MAX || ih > BORDER_PNG_MAX) return BORDER_FIT_LARGE;
	if (labs(iw * h - ih * w) * 100 > ih * w) return BORDER_FIT_SHAPE;
	return iw < w || ih < h ? BORDER_FIT_SMALL : BORDER_FIT_OK;
}
