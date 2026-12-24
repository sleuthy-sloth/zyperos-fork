/* SPDX-License-Identifier: GPL-3.0-only */
#include "media_screen.h"

#include "aout_route.h"
#include "app.h"
#include "card2_shelf.h"
#include "card2io.h"
#include "artscrape.h"
#include "artshrink.h"
#include "artsrc.h"
#include "battery_eta.h"
#include "esmedia.h"
#include "album_screen.h"
#include "gameshots.h"
#include "gamedel_screen.h"
#include "device/desk.h"
#include "mediafetch.h"
#include "mediapage.h"
#include "mediatex.h"
#include "menumotion.h"
#include "mp4c.h"
#include "net.h"
#include "panel.h"
#include "snaps.h"
#include "snapshelf.h"
#include "snapview.h"
#include "storage_screen.h"
#include "sys_menu.h"
#include "topbar.h"
#include "ui.h"
#include "ds/layout.h"   /* DS_FOOT_Y */
#include "uisound.h"
#include "zyperdraw.h"
#include "levels.h"

#include <SDL_image.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* ---- a game's Cover and Video (DESIGN.md 11.34) ----------------------------
 *
 * The details page's row, Cover and Video, opens a page of its own: the
 * cover on the shelf (Now) beside what the sources offer (Found), each named
 * with its source; A looks closer at one, big beside Now, and A again makes
 * it the cover, the old one kept as Before, which A puts back. Under a rule
 * the game's video snap, its picture playing muted while a row of it has the
 * cursor: Watch it with its sound, Download or Replace it, Delete it.
 * *(2026-11-09: until then it was only 'Trocar capa', which did not say
 * what the cover changed to, let no one pick, and said nothing of the
 * video preview. My picks in the Cover and Video lab,
 * the same day.)*
 *
 * What the sources offer comes from src/mediafetch.h, a step a frame; the
 * pictures are decoded off the frame by src/mediatex.h; src/mediapage.h
 * draws the page this builds. */

enum { MK_NOW = 50, MK_BEFORE = 51, MK_BIG = 100 };   /* mediatex keys; 0.. a tile */
enum { MR_WATCH, MR_GET, MR_DELETE };                  /* a video row's job */

typedef struct {
	app        *a;
	char        shelf_folder[CFG_STR];   /* its system's, which names its screenshots' */
	char        folder[CFG_STR], file[LIB_PATH], stem[LIB_NAME], title[LIB_NAME], exts[CFG_STR];
	/* The games root of the game's own card (src/card2_shelf.h): a second
	 * card's game has its cover and video in .media beside it there */
	char        roms[LIB_PATH];
	unsigned    sys_rgb;
	bool        net;
	mpg_page    pg;
	/* The cover on the shelf, Before's, and each offer's small copy */
	SDL_Texture *now_tex, *before_tex, *tex[MF_MAX], *big_tex;
	int          now_w, now_h, before_w, before_h, tw[MF_MAX], th[MF_MAX], big_w, big_h;
	int          big_key;           /* the picture big_tex is, MK_BIG + tile */
	bool         asked[MF_MAX], now_gen, have_now, have_before;
	/* No cover of its own, and EmulationStation's in its place on the shelf
	 * (src/esmedia.h): shown as Now, credited to EmulationStation. Not
	 * have_now: nothing here moves or deletes it, and a cover picked
	 * here is ZyperOS's own, which comes first. */
	bool         now_es;
	art_source   now_as, before_as;
	/* The cursor: a tile of the strip, or a video row */
	int          focus, row;
	bool         big;
	int          row_job[MPG_ROWS];
	/* The video snap on the card */
	char         snap[LIB_PATH * 3];
	bool         has_snap;
	long         snap_bytes;
	int          snap_secs;
	int          video_seen;        /* the download's end, once said */
	/* The words the page shows, which it points into */
	char         cap1[160], cap2[256], credit[96], vals[MPG_ROWS][64], lines[3][96], vnote[256], cnote[256];
	/* Something on the card changed: the shelf's textures go at the end */
	bool         changed;
	bool         shot;              /* a fixture: nothing is asked, nothing written */
	mf_state     fix;
	as_source    fix_asking;
	unsigned     opened;
	/* Change Cover's page: the game's own screenshots in the offers' place,
	 * always in the big look. `used`: the one that is the cover, -1 none.
	 * `was_none`: the game had no cover before it, and Before is that. */
	bool         own, was_none;
	gameshot    *shots;
	int          nshots, used;
} media_view;

static const str_id MEDIA_KIND[AK_KINDS] = {
	S_MEDIA_KIND_BOX, S_MEDIA_KIND_BOX3D, S_MEDIA_KIND_TITLE, S_MEDIA_KIND_SHOT, S_MEDIA_KIND_FAN
};

static const char *media_region(const char *code)
{
	static const struct { const char *code; str_id id; } R[] = {
		{ "us", S_MEDIA_REGION_US }, { "eu", S_MEDIA_REGION_EU }, { "jp", S_MEDIA_REGION_JP },
		{ "wor", S_MEDIA_REGION_WOR }, { "br", S_MEDIA_REGION_BR }, { "kr", S_MEDIA_REGION_KR },
		{ "au", S_MEDIA_REGION_AU },
	};
	size_t i;

	for (i = 0; i < sizeof R / sizeof R[0]; i++)
		if (!strcmp(code, R[i].code)) return T(R[i].id);
	return NULL;
}

/* "Box Front · USA", or the kind alone where the region is none we name */
static void media_kind_line(const art_source *as, char *out, size_t n)
{
	const char *reg = media_region(as->region);

	if (as->kind < 0 || as->kind >= AK_KINDS) { out[0] = '\0'; return; }
	/* drawn inside the line, so said whole to the host's check */
	ui_fit_drawn(T(MEDIA_KIND[as->kind]));
	ui_fit_drawn(reg);
	if (reg) snprintf(out, n, "%s · %s", T(MEDIA_KIND[as->kind]), reg);
	else snprintf(out, n, "%s", T(MEDIA_KIND[as->kind]));
}

/* "ScreenScraper", "SteamGridDB · Midgarsormr": the source, and who drew it */
static void media_source_line(const art_source *as, char *out, size_t n)
{
	if (as->src == AS_SG && as->by[0]) snprintf(out, n, "%s · %s", artsrc_name(as->src), as->by);
	else snprintf(out, n, "%s", artsrc_name(as->src));
}

static const mf_state *media_state(media_view *v)
{
	return v->shot ? &v->fix : mf_get();
}

static as_source media_asking(media_view *v)
{
	return v->shot ? v->fix_asking : mf_asking();
}

static void media_tex_free(SDL_Texture **t)
{
	if (*t) SDL_DestroyTexture(*t);
	*t = NULL;
}

/* Change Cover's page: which screenshot is the cover; and for a game that
 * had none before it, Before is what its shelf showed then, EmulationStation's
 * cover or the card with its name */
static void media_read_own(media_view *v)
{
	const long when = mf_file_own_when(v->roms, v->folder, v->stem);
	char p[LIB_PATH * 3];

	v->used = -1;
	for (int i = 0; when >= 0 && i < v->nshots; i++)
		if (v->shots[i].when == when) { v->used = i; break; }
	v->was_none = !v->have_before && when >= 0;
	if (!v->was_none) return;
	v->have_before = true;
	if (es_media(v->roms, v->folder, v->file, v->stem, ES_COVER, true, p, sizeof p)) mt_ask(MK_BEFORE, p, MF_FULL_PX);
	else v->before_tex = ui_make_card(v->a->r, v->title, v->sys_rgb, &v->before_w, &v->before_h);
}

/* The cover and Before's, asked to be read again, and the video's facts:
 * when the page opens and after anything changes them */
static void media_read_card(media_view *v)
{
	char p[LIB_PATH * 3];
	struct stat st;

	media_tex_free(&v->now_tex);
	media_tex_free(&v->before_tex);
	v->now_gen = false;
	v->have_now = mf_media_path(v->roms, v->folder, v->stem, ".png", p, sizeof p) && art_is_cover(p);
	v->now_es = !v->have_now && !v->shot &&
	            es_media(v->roms, v->folder, v->file, v->stem, ES_COVER, true, p, sizeof p);
	if (v->have_now || v->now_es) {
		mt_ask(MK_NOW, p, MF_FULL_PX);
	} else {
		v->now_tex = ui_make_card(v->a->r, v->title, v->sys_rgb, &v->now_w, &v->now_h);
		v->now_gen = true;
	}
	v->have_before = mf_before_path(v->roms, v->folder, v->stem, p, sizeof p) && art_is_cover(p);
	if (v->have_before) mt_ask(MK_BEFORE, p, MF_FULL_PX);
	if (v->own && !v->shot) media_read_own(v);
	if (!v->shot) {
		mf_file_settle(v->roms, v->folder, v->stem);
		artsrc_get(v->folder, v->stem, &v->now_as);
		artsrc_get_before(v->folder, v->stem, &v->before_as);
	}
	v->has_snap = snaps_path(v->roms, v->folder, v->stem, v->snap, sizeof v->snap) &&
	              card2io_stat(v->snap, &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 0;
	v->snap_bytes = v->has_snap ? (long)st.st_size : 0;
	v->snap_secs = v->has_snap ? mf_mp4_seconds(v->snap) : -1;
	if (!v->has_snap) v->snap[0] = '\0';
}

/* Pictures the worker has finished, made textures */
static void media_take(media_view *v)
{
	SDL_Surface *s;
	int key;

	while (mt_take(&key, &s)) {
		SDL_Texture *t = s ? SDL_CreateTextureFromSurface(v->a->r, s) : NULL;
		int w = s ? s->w : 0, h = s ? s->h : 0;

		if (s) SDL_FreeSurface(s);
		if (key == MK_NOW) {
			media_tex_free(&v->now_tex);
			v->now_tex = t; v->now_w = w; v->now_h = h;
		} else if (key == MK_BEFORE) {
			media_tex_free(&v->before_tex);
			v->before_tex = t; v->before_w = w; v->before_h = h;
		} else if (key >= MK_BIG) {
			if (key != v->big_key) { if (t) SDL_DestroyTexture(t); continue; }
			media_tex_free(&v->big_tex);
			v->big_tex = t; v->big_w = w; v->big_h = h;
		} else if (key >= 0 && key < MF_MAX) {
			media_tex_free(&v->tex[key]);
			v->tex[key] = t; v->tw[key] = w; v->th[key] = h;
		} else if (t) {
			SDL_DestroyTexture(t);
		}
		redraw_now();
	}
}

/* The strip's tiles: Before first, when there is one, then the offers */
static int media_tiles(media_view *v)
{
	return (v->have_before ? 1 : 0) + (v->own ? v->nshots : media_state(v)->n);
}

static int media_cand(media_view *v, int tile)
{
	return tile - (v->have_before ? 1 : 0);
}

/* The source lines under "Nothing found." */
static const char *media_q_word(mf_qstate q)
{
	switch (q) {
	case MFQ_UNKNOWN:   return T(S_MEDIA_SRC_UNKNOWN);
	case MFQ_OFF:       return T(S_MEDIA_SRC_NOT_LINKED);
	case MFQ_NOT_HERE:  return T(S_MEDIA_SRC_NOT_HERE);
	case MFQ_NO_ANSWER: return T(S_MEDIA_SRC_NO_ANSWER);
	default:            return T(S_MEDIA_SRC_NO_MATCH);
	}
}

static bool media_done_asking(const mf_state *st)
{
	int i;

	for (i = 0; i < AS_SOURCES; i++)
		if (st->q[i] == MFQ_WAIT || st->q[i] == MFQ_ASKING) return false;
	return true;
}

/* Change Cover's page (`own`): the big look, and nothing else */
static void media_build_own(media_view *v)
{
	mpg_page *p = &v->pg;
	const int nt = media_tiles(v);
	int c;

	if (v->focus >= nt) v->focus = nt > 0 ? nt - 1 : 0;
	if (nt <= 0) return;
	c = media_cand(v, v->focus);
	p->big = true;
	p->big_load = -1;
	p->back = T(S_MEDIA_BACK);
	if (c < 0) {
		p->big_tex = v->before_tex; p->big_w = v->before_w; p->big_h = v->before_h;
		p->use = T(S_MEDIA_PUT_BACK);
		p->cap1 = T(S_MEDIA_BEFORE);
		snprintf(v->cap2, sizeof v->cap2, "%d / %d", v->focus + 1, nt);
	} else {
		char when[96];

		/* The one before it stands in for the moment a picture takes */
		p->big_tex = v->big_tex; p->big_w = v->big_w; p->big_h = v->big_h;
		p->use = T(c == v->used ? S_MEDIA_PUT_BACK : S_MEDIA_USE);
		p->cap1 = T(c == v->used ? S_MEDIA_NOW : S_MEDIA_KIND_SHOT);
		album_when_words(v->shots[c].when, when, sizeof when);
		snprintf(v->cap2, sizeof v->cap2, "%s \xc2\xb7 %d / %d", when, v->focus + 1, nt);
	}
	p->cap2 = v->cap2;
}

static void media_build(media_view *v, unsigned now)
{
	const mf_state *st = media_state(v);
	mpg_page *p = &v->pg;
	int nt = media_tiles(v), i, nr = 0;
	as_source asking = media_asking(v);
	bool done = media_done_asking(st);
	/* No network: begun so, or every source unreachable (mf_unreachable) */
	bool offline = mf_unreachable(st);

	memset(p, 0, sizeof *p);
	p->title = v->title;
	p->title_half = header_half();
	p->title_phase = now - v->opened;
	p->zyper = store_zyper;

	/* Now: the cover, credited with its source when that was kept */
	p->now_head = T(S_MEDIA_NOW);
	p->now_tex = v->now_tex;
	p->now_w = v->now_w;
	p->now_h = v->now_h;
	if (v->now_es) p->now_credit = "EmulationStation";
	else if (!v->have_now) p->now_credit = T(S_MEDIA_NO_COVER);
	else if (v->now_as.src == AS_OWN) p->now_credit = T(S_MEDIA_KIND_SHOT);
	else if (v->now_as.src != AS_NONE) p->now_credit = artsrc_name(v->now_as.src);
	if (v->own) { media_build_own(v); return; }

	/* Found */
	p->found_head = T(S_MEDIA_FOUND);
	if (v->focus >= nt) v->focus = nt > 0 ? nt - 1 : 0;
	if (asking != AS_NONE && !offline) {
		snprintf(p->found_right, sizeof p->found_right, T(S_MEDIA_ASKING), artsrc_name(asking));
		p->found_right_short = artsrc_name(asking);
		p->found_dots = true;
		p->dots_step = v->shot ? 1 : (int)(now / CORNER_DOT_MS);
	} else if (nt > 0) {
		snprintf(p->found_right, sizeof p->found_right, "%d / %d", v->focus + 1, nt);
	}

	if (offline && !v->have_before) {
		p->msg = MSG_NEEDS_WIFI;
		p->msg_wrap = T(S_MEDIA_OR_PC);
	} else if (done && nt == 0) {
		/* Only SteamGridDB has this system, and it has no key: where the
		 * covers would come from, rather than two sources with nothing */
		bool only_sg = st->q[AS_LR] == MFQ_NOT_HERE && st->q[AS_SS] == MFQ_NOT_HERE &&
		               st->q[AS_SG] == MFQ_OFF;

		p->msg = T(S_MEDIA_NOTHING);
		if (only_sg) {
			snprintf(v->cnote, sizeof v->cnote, T(S_MEDIA_SG_LINK), T(S_DOWNLOADS_HEADING));
			p->msg_wrap = v->cnote;
		}
		for (i = 0; i < AS_SOURCES && i < 3 && !only_sg; i++) {
			snprintf(v->lines[i], sizeof v->lines[i], "%s · %s", artsrc_name((as_source)i),
			         media_q_word(st->q[i]));
			ui_fit_drawn(media_q_word(st->q[i]));    /* inside the line */
			p->msg_lines[p->nmsg_lines++] = v->lines[i];
		}
	} else {
		p->strip_focus = v->row < 0;
		p->focus = v->focus;
		for (i = 0; i < nt && i < MPG_TILES; i++) {
			mpg_tile *t = &p->tile[i];
			int c = media_cand(v, i);

			t->load = -1;
			if (c < 0) {
				t->tex = v->before_tex; t->w = v->before_w; t->h = v->before_h;
				t->chip = T(S_MEDIA_BEFORE);
				continue;
			}
			t->tex = v->tex[c]; t->w = v->tw[c]; t->h = v->th[c];
			t->failed = st->c[c].thumb_st == MFT_FAILED;
			if (v->have_now && artsrc_same(&st->c[c].as, &v->now_as)) t->chip = T(S_MEDIA_NOW);
		}
		p->ntiles = nt;
		/* While nothing has come yet, the places it will come to */
		if (nt == 0) {
			p->ntiles = 3;
			for (i = 0; i < 3; i++) p->tile[i].load = -1;
		}
		if (nt > 0) {
			int c = media_cand(v, v->focus);
			const art_source *as = c < 0 ? &v->before_as : &st->c[c].as;

			if (c < 0 && as->src == AS_NONE) {
				snprintf(v->cap1, sizeof v->cap1, "%s", T(S_MEDIA_BEFORE));
				v->cap2[0] = '\0';
			} else {
				media_kind_line(as, v->cap1, sizeof v->cap1);
				media_source_line(as, v->cap2, sizeof v->cap2);
			}
			p->cap1 = v->cap1;
			p->cap2 = v->cap2[0] ? v->cap2 : NULL;
			p->cap2_short = as->src != AS_NONE ? artsrc_name(as->src) : NULL;
			p->hint = T(c < 0 ? S_MEDIA_PUT_BACK : S_MEDIA_LOOK);
		}
	}

	/* The video: its picture, its rows */
	p->video_head = T(S_MEDIA_VIDEO);
	p->vid_load = -1;
	if (v->has_snap) {
		v->row_job[nr] = MR_WATCH;
		v->vals[nr][0] = '\0';
		if (v->snap_secs >= 0) snprintf(v->vals[nr], sizeof v->vals[nr], "%d s", v->snap_secs);
		p->rows[nr] = (mpg_row){ T(S_MEDIA_WATCH), v->vals[nr], true };
		nr++;
	}
	/* Download (Replace, with a video) only when there is one to fetch or
	 * one coming; otherwise the empty tile and a line where the rows would
	 * be say why (2026-11-09: the Download button always there, even with
	 * no Wi-Fi or no video found) */
	p->vid_note = NULL;
	if (st->video_coming || (!offline && st->video_offer)) {
		const char *val = NULL;
		bool live = false;

		v->row_job[nr] = MR_GET;
		if (st->video_coming) {
			char got[24], all[24];

			sys_menu_bytes((unsigned long long)st->video_got, got, sizeof got);
			if (st->video_size > 0) {
				sys_menu_bytes((unsigned long long)st->video_size, all, sizeof all);
				snprintf(v->vals[nr], sizeof v->vals[nr], "%s / %s", got, all);
				p->vid_load = (float)st->video_got / (float)st->video_size;
			} else {
				snprintf(v->vals[nr], sizeof v->vals[nr], "%s", got);
				p->vid_load = 0;
			}
			val = v->vals[nr];
		} else {
			live = true;
			if (st->video_size > 0) {
				sys_menu_bytes((unsigned long long)st->video_size, v->vals[nr], sizeof v->vals[nr]);
				val = v->vals[nr];
			}
		}
		p->rows[nr] = (mpg_row){ T(v->has_snap ? S_MEDIA_REPLACE : S_MEDIA_DOWNLOAD), val, live };
		nr++;
	}
	if (v->has_snap) {
		v->row_job[nr] = MR_DELETE;
		sys_menu_bytes((unsigned long long)v->snap_bytes, v->vals[nr], sizeof v->vals[nr]);
		p->rows[nr] = (mpg_row){ T(S_MEDIA_DELETE), v->vals[nr], true };
		nr++;
	}
	p->nrows = nr;
	if (v->row >= nr) v->row = nr - 1;
	p->row = v->row;
	if (v->has_snap) {
		p->vid_tex = snapv_texture(&p->vid_w, &p->vid_h, &p->vid_src);
		if (v->shot && !p->vid_tex) {
			p->vid_tex = v->tex[MF_MAX - 1];
			p->vid_w = v->tw[MF_MAX - 1];
			p->vid_h = v->th[MF_MAX - 1];
			p->vid_src = (SDL_Rect){ 0, 0, 0, 0 };
		}
		p->vid_disc = v->row < 0;
	} else if (st->video_coming) {
		p->vid_status = NULL;      /* the bar, and the row's bytes, say it */
	} else if (!offline && (st->q[AS_SS] == MFQ_WAIT || st->q[AS_SS] == MFQ_ASKING)) {
		p->vid_status = T(S_MEDIA_LOOKING);
	} else if (!offline && st->q[AS_SS] != MFQ_OFF && st->q[AS_SS] != MFQ_NOT_HERE && !st->video_offer) {
		p->vid_status = T(S_MEDIA_NONE_FOUND);
		p->vid_note = T(S_MEDIA_VNOTE_NONE);
	} else {
		p->vid_status = T(S_MEDIA_NO_VIDEO);
	}
	/* Why there is nothing to download, beside a tile with no video */
	if (!v->has_snap && !st->video_coming && !st->video_offer) {
		if (offline) {
			p->vid_note = T(S_MEDIA_VNOTE_OFFLINE);
		} else if (st->q[AS_SS] == MFQ_OFF) {
			snprintf(v->vnote, sizeof v->vnote, T(S_MEDIA_VNOTE_LINK), T(S_SYSMENU_TAB_CONNECTIONS));
			p->vid_note = v->vnote;
		} else if (st->q[AS_SS] == MFQ_NOT_HERE) {
			p->vid_note = T(S_MEDIA_VNOTE_NOT_HERE);
		}
	}

	/* Look Closer: the focused picture whole, or its small copy while that
	 * comes */
	if (v->big && nt > 0) {
		int c = media_cand(v, v->focus);

		p->big = true;
		p->back = T(S_MEDIA_BACK);
		p->use = T(c < 0 ? S_MEDIA_PUT_BACK : S_MEDIA_USE);
		p->big_load = -1;
		if (c < 0) {
			p->big_tex = v->before_tex; p->big_w = v->before_w; p->big_h = v->before_h;
		} else if (v->big_tex && v->big_key == MK_BIG + c) {
			p->big_tex = v->big_tex; p->big_w = v->big_w; p->big_h = v->big_h;
		} else {
			p->big_tex = v->tex[c]; p->big_w = v->tw[c]; p->big_h = v->th[c];
			if (st->c[c].full_st != MFT_FAILED) p->big_load = 0;
		}
		snprintf(v->cap2 + strlen(v->cap2), sizeof v->cap2 - strlen(v->cap2), "%s%d / %d",
		         v->cap2[0] ? " · " : "", v->focus + 1, nt);
		p->cap2 = v->cap2;
	}
}

/* The small copies of the tiles on screen, asked of the source and of the
 * worker; and the whole of the one looked at closely */
static void media_ask(media_view *v)
{
	const mf_state *st = media_state(v);
	int i, lo = -1, hi = -1;

	if (v->own) {
		const int c = media_tiles(v) > 0 ? media_cand(v, v->focus) : -1;
		char p[LIB_PATH * 3];

		if (c >= 0 && v->big_key != MK_BIG + c) {
			v->big_key = MK_BIG + c;
			if (gameshot_path(P_CARD, v->shelf_folder, v->stem, &v->shots[c], p, sizeof p)) mt_ask(MK_BIG + c, p, 640);
		}
		return;
	}

	for (i = 0; i < media_tiles(v); i++) {
		int c = media_cand(v, i);

		if (c < 0 || !mpg_tile_shown(&v->pg, i)) continue;
		if (lo < 0) lo = c;
		hi = c;
		if (!v->asked[c] && st->c[c].thumb_st == MFT_HAVE) {
			mt_ask(c, st->c[c].thumb, MF_THUMB_PX);
			v->asked[c] = true;
		}
	}
	if (!v->shot) mf_want(lo, hi);
	if (v->big) {
		int c = media_cand(v, v->focus);

		if (c >= 0 && (!v->shot ? mf_want_full(c) : st->c[c].full_st == MFT_HAVE) &&
		    v->big_key != MK_BIG + c) {
			v->big_key = MK_BIG + c;
			media_tex_free(&v->big_tex);
			mt_ask(MK_BIG + c, st->c[c].full, 640);
		}
	}
}

static void media_open(media_view *v, app *a, int owner, const game_entry *g)
{
	const system_cfg *s = &a->sys.systems[owner];

	memset(v, 0, sizeof *v);
	v->a = a;
	snprintf(v->shelf_folder, sizeof v->shelf_folder, "%s", s->folder);
	snprintf(v->folder, sizeof v->folder, "%s", game_folder(s, g));
	snprintf(v->roms, sizeof v->roms, "%s", game_roms_root(s, g));
	snprintf(v->exts, sizeof v->exts, "%s", s->exts);
	snprintf(v->file, sizeof v->file, "%s", g->file);
	snprintf(v->stem, sizeof v->stem, "%s", g->name);
	snprintf(v->title, sizeof v->title, "%s", g->title);
	v->sys_rgb = s->accent;
	v->row = -1;
	v->big_key = v->used = -1;
	v->opened = plat_now_ms();
	v->now_as.src = v->before_as.src = AS_NONE;
	mt_start();
	mt_forget();
}

static void media_close(media_view *v)
{
	int i;

	mt_forget();
	media_tex_free(&v->now_tex);
	media_tex_free(&v->before_tex);
	media_tex_free(&v->big_tex);
	for (i = 0; i < MF_MAX; i++) media_tex_free(&v->tex[i]);
	free(v->shots);
	v->shots = NULL;
	v->nshots = 0;
}

static void media_draw(app *a, media_view *v)
{
	unsigned now = anim_now();

	media_build(v, now);
	draw_background(a);
	draw_topbar(a->r, theme_index(), UI_TEXT_SOFT, frames_wanted());
	mpg_draw(a->r, &v->pg, now);
}

static void media_base(app *a, void *ctx)
{
	media_draw(a, ctx);
}

/* Watch: the video snap on the whole screen, with its sound, until B */
static void media_watch(media_view *v)
{
	app *a = v->a;

	snap_ask("", false);
	g_snap_force_vol = mp4c_heard() ? 0 : 100;
	snap_ask(v->snap, false);
	g_snap_force_vol = -1;
	while (!want_quit && a->running) {
		SDL_Texture *t;
		SDL_Rect src = { 0, 0, 0, 0 };
		int w = 0, h = 0;

		plat_input_poll(&a->in);
		if (a->in.quit_requested) { a->running = false; break; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) { snap_off(); power_off(a); break; }
		if (a->in.pressed[IN_BACK] || a->in.pressed[IN_ACCEPT]) { uisound_play(DS_SOUND_BACK); break; }
		if (a->in.pressed[IN_MENU]) { menu_leaving(a); break; }
		levels_keys(&a->in, BOOST_HIDE);
		snapv_update(a->r);
		tick_theme(a);
		draw_background(a);
		draw_topbar(a->r, theme_index(), UI_TEXT_SOFT, true);
		{
			TTF_Font *fh = page_font(PAGE_ACTION);
			char fit[LIB_NAME];

			ui_fit_text(fh, v->title, fit, sizeof fit, 2 * header_half());
			ui_text(a->r, fh, fit, ZYPEROS_SCREEN_W / 2, ui_cap_y(fh, TOPBAR_MID), 0, UI_TEXT);
		}
		if ((t = snapv_texture(&w, &h, &src)) && w > 0 && h > 0) {
			float k = fminf(896.0f / w, 576.0f / h);
			SDL_FRect d = { 512 - w * k / 2, 104 + (576 - h * k) / 2, w * k, h * k };

			SDL_RenderCopyF(a->r, t, src.w > 0 ? &src : NULL, &d);
		}
		page_hint(a->r, "B", T(S_MEDIA_BACK), 64, canvas_foot_y(), false, false);   /* as Cover and Video's */
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(8);
	}
	/* Muted again on the page */
	snap_ask("", false);
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
}

/* The page's picture of the video: muted, its first picture while the
 * strip has the cursor, playing while a video row has it */
static void media_snap(media_view *v)
{
	if (v->shot) return;
	if (!v->has_snap) { snap_ask("", false); return; }
	g_snap_force_vol = 0;
	snap_ask(v->snap, v->row < 0);
	g_snap_force_vol = -1;
	snapv_update(v->a->r);
}

/* A on Change Cover's page: the screenshot the cover, or Before put back.
 * What became of the cover is on the page: Now is the new one, and the one
 * there was stands first with Put Back. */
static void media_pick_own(media_view *v, int c)
{
	char from[LIB_PATH * 3], dest[LIB_PATH * 3];
	const int had = v->have_before ? 1 : 0;

	/* The same button on the one that is the cover takes it off again */
	const bool on_used = c >= 0 && c == v->used;

	if (on_used) c = -1;
	if (c < 0 ? !(v->was_none ? mf_file_own_off : mf_file_put_back)(v->roms, v->folder, v->stem)
	          : !gameshot_path(P_CARD, v->shelf_folder, v->stem, &v->shots[c], from, sizeof from) ||
	            !mf_file_use_own(v->roms, v->folder, v->stem, from, v->shots[c].when, dest, sizeof dest)) {
		uisound_play(DS_SOUND_DENY);
		result_message(v->a, T(S_MEDIA_USE), T(S_ALBUM_NO_COVER));
		return;
	}
	uisound_play(DS_SOUND_ACCEPT);
	v->changed = true;
	if (c >= 0) art_shrink(dest);
	media_read_card(v);
	/* The picture stays under the cursor, as Now; Before, first in the row,
	 * is the way back. After Put Back, Before's place again. */
	if (c >= 0 || on_used) v->focus += (v->have_before ? 1 : 0) - had;
}

/* A on a tile: look closer; on Before, put it back; in the big look, use */
static void media_pick(media_view *v)
{
	const mf_state *st = media_state(v);
	int nt = media_tiles(v), c;
	char dest[LIB_PATH * 3];

	if (nt <= 0) { uisound_play(DS_SOUND_DENY); return; }
	c = media_cand(v, v->focus);
	if (v->own) { media_pick_own(v, c); return; }
	if (c < 0) {
		/* Put Back: the cover there was, and the one there is to Before */
		if (!mf_put_back()) { uisound_play(DS_SOUND_DENY); return; }
		uisound_play(DS_SOUND_ACCEPT);
		v->changed = true;
		v->big = false;
		media_read_card(v);
		return;
	}
	if (!v->big) {
		uisound_play(DS_SOUND_ACCEPT);
		v->big = true;
		return;
	}
	if (st->c[c].full_st == MFT_FAILED) {
		uisound_play(DS_SOUND_DENY);
		result_message(v->a, T(S_MEDIA_ROW), T(S_MEDIA_FAILED));
		return;
	}
	if (st->c[c].full_st != MFT_HAVE || !mf_use(c, dest, sizeof dest)) {
		uisound_play(DS_SOUND_DENY);
		return;
	}
	uisound_play(DS_SOUND_ACCEPT);
	art_shrink(dest);
	v->changed = true;
	v->big = false;
	media_read_card(v);
	/* The cover that was is first now, as Before */
	v->focus = 0;
}

static void media_row_act(media_view *v)
{
	const mf_state *st = media_state(v);
	app *a = v->a;

	switch (v->row_job[v->row]) {
	case MR_WATCH:
		uisound_play(DS_SOUND_ACCEPT);
		media_watch(v);
		break;
	case MR_GET:
		if (mf_unreachable(st)) {
			uisound_play(DS_SOUND_DENY);
			result_message(a, T(S_MEDIA_ROW), MSG_NEEDS_WIFI);
			break;
		}
		if (!mf_get_video()) { uisound_play(DS_SOUND_DENY); break; }
		uisound_play(DS_SOUND_ACCEPT);
		v->video_seen = 0;
		break;
	case MR_DELETE:
		uisound_play(DS_SOUND_ACCEPT);
		if (!confirm_ask(a, CQ_MEDIA_VIDEO_DELETE, T(S_MEDIA_DELETE_ASK))) break;
		snap_off();
		card2io_unlink(v->snap);
		v->changed = true;
		media_read_card(v);
		v->row = 0;
		break;
	}
}

static void media_run(app *a, int owner, const game_entry *g, bool own)
{
	media_view *v = calloc(1, sizeof *v);
	int base;

	if (!v) return;
	media_open(v, a, owner, g);
	v->own = v->big = own;
	if (own) v->nshots = gameshots(P_CARD, v->shelf_folder, v->stem, &v->shots);
	/* A way out (net_internet: Wi-Fi, or a phone's tethering), not merely an
	 * interface up: on a Pixel 2 with no adapter the USB cable's network is
	 * up and leads nowhere, and a page that asked anyway said "Nothing
	 * found." (2026-11-09, from my Pixel 2). mf_unreachable catches
	 * what this misses. */
	v->net = !own && net_online() && net_internet(NULL);
	/* The one async slot, which an account answer may still hold */
	if (v->net) sync_abandon();
	mf_begin(v->folder, v->file, v->stem, v->exts, v->roms, v->net);
	media_read_card(v);
	/* Nothing to pick with no network and no Before: the video's rows */
	if (!own && !v->net && !v->have_before) v->row = 0;
	/* The newest screenshot first, Before one step to its left */
	if (own && v->have_before) v->focus = 1;
	base = panel_base();
	g_base_page = media_base;
	g_base_ctx = v;
	while (!want_quit && a->running) {
		const mf_state *st;
		int nt;

		plat_input_poll(&a->in);
		mp4_poll();
		aout_apply(false);
		if (a->in.quit_requested) { a->running = false; break; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) { mf_end(); snap_off(); power_off(a); break; }
		levels_keys(&a->in, BOOST_HIDE);

		/* What the sources and the worker brought since the last frame */
		if (mf_step()) redraw_now();
		media_take(v);
		st = mf_get();
		if (st->video_done && st->video_done != v->video_seen) {
			v->video_seen = st->video_done;
			if (st->video_done > 0) {
				snap_ask("", false);
				v->changed = true;
				media_read_card(v);
			} else {
				result_message(a, T(S_MEDIA_ROW), T(S_MEDIA_FAILED));
			}
		}
		nt = media_tiles(v);

		if (a->in.pressed[IN_MENU]) { menu_leaving(a); break; }
		if (a->in.pressed[IN_BACK]) {
			uisound_play(DS_SOUND_BACK);
			if (!v->big || own) break;
			v->big = false;
		} else if (v->big) {
			in_button b = in_repeat(&a->in, IN_LEFT) ? IN_LEFT : in_repeat(&a->in, IN_RIGHT) ? IN_RIGHT : IN_NONE;

			if (b != IN_NONE && nt > 0) {
				int to = v->focus + (b == IN_LEFT ? -1 : 1);

				if (to < 0) to = 0;
				if (to >= nt) to = nt - 1;
				step_sound(a, b, v->focus, to);
				v->focus = to;
			}
			if (a->in.pressed[IN_ACCEPT]) media_pick(v);
		} else {
			in_button b = in_repeat(&a->in, IN_UP) ? IN_UP : in_repeat(&a->in, IN_DOWN) ? IN_DOWN
			            : in_repeat(&a->in, IN_LEFT) ? IN_LEFT : in_repeat(&a->in, IN_RIGHT) ? IN_RIGHT : IN_NONE;

			if (b == IN_UP || b == IN_DOWN) {
				/* The strip is one stop above the rows */
				/* the strip is stop 0 of the list, the rows after it */
				v->row = list_step_heard(a, b, v->pg.nrows + 1, v->row + 1) - 1;
			} else if ((b == IN_LEFT || b == IN_RIGHT) && v->row < 0 && nt > 0) {
				int to = v->focus + (b == IN_LEFT ? -1 : 1);

				if (to < 0) to = 0;
				if (to >= nt) to = nt - 1;
				step_sound(a, b, v->focus, to);
				v->focus = to;
			}
			if (a->in.pressed[IN_ACCEPT]) {
				if (v->row < 0) media_pick(v);
				else if (v->pg.rows[v->row].live) media_row_act(v);
				else {
					uisound_play(DS_SOUND_DENY);
					if (mf_unreachable(st)) result_message(a, T(S_MEDIA_ROW), MSG_NEEDS_WIFI);
				}
			}
		}
		if (g_menu_closing) break;

		tick_tint(a);
		tick_theme(a);
		media_snap(v);
		media_draw(a, v);
		media_ask(v);
#ifdef ZYPEROS_DESK
		/* tools/desk's `state`: Change Cover's page, on which picture, and
		 * what A does there (tools/album-walk-check.py) */
		if (own) desk_note_focus("Change Cover", v->focus, v->pg.use ? v->pg.use : "");
#endif
		panel_leave_draw(a, 0);
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(16);
	}
	mf_end();
	snap_ask("", false);
	mm_close(base, anim_now(), 0, g_menu_closing);
	g_base_page = NULL;
	g_base_ctx = NULL;
	media_close(v);
	/* The shelf's cards were made from the art there was, and its focused
	 * game's snap worked out before this page got or deleted one */
	if (v->changed) {
		free_all_textures(a);
		snapshelf_media_changed();
	}
	refresh_game_titles(a);
	free(v);
}

void media_screen(app *a, int owner, const game_entry *g) { media_run(a, owner, g, false); }

void media_shots_screen(app *a, int owner, const game_entry *g) { media_run(a, owner, g, true); }

/* --media NAME [TILE]: the page as the lab drew it, from a fixture rather
 * than the sources: page (the offers, the cursor on the first), look (Look
 * Closer at it), video (the cursor on Watch), videoget (a download under
 * way, for a game with none), fetching (libretro has answered, ScreenScraper
 * is asked), offline, nothing (every source answered with none, a game with
 * no cover) and after (a cover was used, the one before is Before).
 * --media-art DIR names the pictures: now.png, before.png, c0.png...,
 * snap.png; without them each is the launcher's generated card. */
const char *shot_media;
const char *shot_media_art;
int shot_media_tile = -1;

static void media_fixture_tex(media_view *v, SDL_Texture **t, int *w, int *h, const char *file,
                              const char *title)
{
	char p[LIB_PATH * 2];
	SDL_Surface *s = NULL;

	if (shot_media_art) {
		snprintf(p, sizeof p, "%s/%s", shot_media_art, file);
		s = mt_load(p, 640);
	}
	if (s) {
		*t = SDL_CreateTextureFromSurface(v->a->r, s);
		*w = s->w;
		*h = s->h;
		SDL_FreeSurface(s);
	} else {
		*t = ui_make_card(v->a->r, title, v->sys_rgb, w, h);
	}
}

void media_shot(app *a)
{
	static media_view v;
	static bool made;
	const char *name = shot_media;

	/* live: the real sources over the network for the game under the
	 * cursor, stepped until they have answered (60 s at most), then the page
	 * as the screen draws it - for trying the fetch on a host, never in a
	 * check, which is offline */
	if (!made && !strcmp(name, "live")) {
		sysview *sv = &a->view[a->sys_cursor];
		unsigned t0 = plat_now_ms();

		made = true;
		if (sv->list.count == 0) return;
		media_open(&v, a, shelf_owner(a, a->sys_cursor, sv->cursor), &sv->list.items[sv->cursor]);
		mf_begin(v.folder, v.file, v.stem, v.exts, v.roms, net_online());
		media_read_card(&v);
		mt_stop();               /* decoded here, so the frame has them all */
		while (plat_now_ms() - t0 < 60000) {
			const mf_state *st = mf_get();
			bool busy = !media_done_asking(st);
			int i;

			mf_step();
			media_build(&v, plat_now_ms());
			media_ask(&v);
			media_take(&v);
			for (i = 0; i < st->n; i++)
				if (st->c[i].thumb_st == MFT_COMING) busy = true;
			if (!busy && plat_now_ms() - t0 > 500) break;
			SDL_Delay(5);
		}
		media_take(&v);
		fprintf(stderr, "media live: %d offers, libretro %d, ScreenScraper %d, SteamGridDB %d, video %d\n",
		        mf_get()->n, mf_get()->q[AS_LR], mf_get()->q[AS_SS], mf_get()->q[AS_SG], mf_get()->video_offer);
	}
	/* own, own-used, own-before: Change Cover's page on the card's own
	 * screenshots of the game under the cursor, as it opens; with the first
	 * one the cover; and on Before then */
	if (!made && !strncmp(name, "own", 3)) {
		sysview *sv = &a->view[a->sys_cursor];

		made = true;
		if (sv->list.count == 0) return;
		media_open(&v, a, shelf_owner(a, a->sys_cursor, sv->cursor), &sv->list.items[sv->cursor]);
		v.own = v.big = true;
		v.nshots = gameshots(P_CARD, v.shelf_folder, v.stem, &v.shots);
		mt_stop();               /* decoded here, so the frame has them all */
		media_read_card(&v);
		v.focus = v.have_before ? 1 : 0;
		if (name[3] && v.nshots > 0 && !v.have_before) {
			/* As the pick leaves the page, with nothing written: Now's
			 * picture is Before, the screenshot is Now */
			char p[LIB_PATH * 3];
			SDL_Surface *s = NULL;

			media_take(&v);
			v.before_tex = v.now_tex; v.before_w = v.now_w; v.before_h = v.now_h;
			v.now_tex = NULL;
			if (gameshot_path(P_CARD, v.shelf_folder, v.stem, &v.shots[0], p, sizeof p)) s = mt_load(p, MF_FULL_PX);
			if (s) { v.now_tex = SDL_CreateTextureFromSurface(a->r, s); v.now_w = s->w; v.now_h = s->h; SDL_FreeSurface(s); }
			v.now_as = (art_source){ .src = AS_OWN, .kind = AK_SHOT };
			v.have_now = v.have_before = true;
			v.now_gen = false;
			v.used = 0;
			v.focus = strcmp(name, "own-before") ? 1 : 0;
		}
		media_ask(&v);
		media_take(&v);
	}
	if (!made) {
		/* Every kind and every region a caption can name, so the language
		 * shots draw each (tools/i18n-shots.py's media-tile-N) */
		static const struct { as_source src; as_kind kind; const char *reg, *by; } FIX[] = {
			{ AS_SS, AK_BOX, "us", "" }, { AS_SS, AK_BOX, "jp", "" }, { AS_SS, AK_BOX, "eu", "" },
			{ AS_SS, AK_BOX, "kr", "" }, { AS_SS, AK_BOX3D, "au", "" }, { AS_SS, AK_TITLE, "wor", "" },
			{ AS_SS, AK_SHOT, "br", "" },
			{ AS_LR, AK_BOX, "", "Fixture (Japan)" }, { AS_LR, AK_TITLE, "", "" }, { AS_LR, AK_SHOT, "", "" },
			{ AS_SG, AK_FAN, "", "Midgarsormr" },
		};
		sysview *sv = &a->view[a->sys_cursor];
		int owner, i, n = (int)(sizeof FIX / sizeof FIX[0]);
		/* nothing-off: nothing found, ScreenScraper not linked;
		 * offline-novideo: offline, and the game has no video */
		bool nothing_off = !strcmp(name, "nothing-off");
		/* A port: only SteamGridDB has its system, with no key or no match */
		bool port_off = !strcmp(name, "nothing-port-off"), port = port_off || !strcmp(name, "nothing-port");
		bool nothing = nothing_off || port || !strcmp(name, "nothing"), fetching = !strcmp(name, "fetching");
		bool offline_novideo = !strcmp(name, "offline-novideo");
		bool after = !strcmp(name, "after"), offline = offline_novideo || !strcmp(name, "offline");
		bool videoget = !strcmp(name, "videoget");
		/* No ScreenScraper account: no video to download, and why */
		bool novideo = !strcmp(name, "novideo");

		made = true;
		if (sv->list.count == 0) return;
		owner = shelf_owner(a, a->sys_cursor, sv->cursor);
		media_open(&v, a, owner, &sv->list.items[sv->cursor]);
		v.shot = true;
		v.fix_asking = AS_NONE;
		for (i = 0; i < AS_SOURCES; i++) v.fix.q[i] = MFQ_DONE;
		v.have_now = !nothing;
		v.now_as = (art_source){ .src = AS_LR, .kind = AK_BOX, .by = "Fixture (Japan)" };
		if (nothing) {
			v.now_tex = ui_make_card(a->r, v.title, v.sys_rgb, &v.now_w, &v.now_h);
			v.fix.q[AS_SS] = nothing_off ? MFQ_OFF : MFQ_UNKNOWN;
			v.fix.q[AS_LR] = MFQ_NONE;
			v.fix.q[AS_SG] = MFQ_NO_ANSWER;
			if (port) {
				v.fix.q[AS_LR] = v.fix.q[AS_SS] = MFQ_NOT_HERE;
				v.fix.q[AS_SG] = port_off ? MFQ_OFF : MFQ_NONE;
			}
			n = 0;
		} else {
			media_fixture_tex(&v, &v.now_tex, &v.now_w, &v.now_h, after ? "c0.png" : "now.png", v.title);
		}
		if (after) {
			v.have_before = true;
			v.before_as = (art_source){ .src = AS_LR, .kind = AK_BOX, .by = "Fixture (Japan)" };
			v.now_as = (art_source){ .src = AS_SS, .kind = AK_BOX, .region = "us" };
			media_fixture_tex(&v, &v.before_tex, &v.before_w, &v.before_h, "now.png", v.title);
		}
		if (fetching) {
			/* libretro's three have come; ScreenScraper is being asked */
			static const int LR[] = { 7, 8, 9 };

			v.fix_asking = AS_SS;
			v.fix.q[AS_SS] = MFQ_ASKING;
			v.fix.q[AS_SG] = MFQ_WAIT;
			for (i = 0; i < 3; i++) {
				char f[16];

				v.fix.c[i].as = (art_source){ .src = FIX[LR[i]].src, .kind = FIX[LR[i]].kind };
				snprintf(v.fix.c[i].as.by, sizeof v.fix.c[i].as.by, "%s", FIX[LR[i]].by);
				v.fix.c[i].thumb_st = MFT_HAVE;
				snprintf(f, sizeof f, "c%d.png", LR[i]);
				media_fixture_tex(&v, &v.tex[i], &v.tw[i], &v.th[i], f, T(MEDIA_KIND[FIX[LR[i]].kind]));
			}
			v.fix.c[3].thumb_st = MFT_COMING;
			v.fix.c[4].thumb_st = MFT_COMING;
			v.fix.n = 5;
		} else if (offline) {
			v.fix.offline = true;
		} else {
			for (i = 0; i < n; i++) {
				char f[16];

				v.fix.c[i].as = (art_source){ .src = FIX[i].src, .kind = FIX[i].kind };
				snprintf(v.fix.c[i].as.region, sizeof v.fix.c[i].as.region, "%s", FIX[i].reg);
				snprintf(v.fix.c[i].as.by, sizeof v.fix.c[i].as.by, "%s", FIX[i].by);
				v.fix.c[i].thumb_st = v.fix.c[i].full_st = MFT_HAVE;
				snprintf(f, sizeof f, "c%d.png", i);
				media_fixture_tex(&v, &v.tex[i], &v.tw[i], &v.th[i], f, T(MEDIA_KIND[FIX[i].kind]));
			}
			v.fix.n = n;
		}
		/* The video: a game with one, but where it is being fetched or is none */
		v.has_snap = !videoget && !fetching && !nothing && !novideo && !offline_novideo;
		if (novideo) v.fix.q[AS_SS] = MFQ_OFF;
		if (v.has_snap) {
			v.snap_secs = 12;
			v.snap_bytes = 3100000;
			media_fixture_tex(&v, &v.tex[MF_MAX - 1], &v.tw[MF_MAX - 1], &v.th[MF_MAX - 1], "snap.png",
			                  T(S_MEDIA_VIDEO));
		}
		v.fix.video_offer = !nothing && !fetching && !novideo && !offline_novideo;
		v.fix.video_size = 2400000;
		if (videoget) {
			v.fix.video_coming = true;
			v.fix.video_got = 1100000;
		}
		if (!strcmp(name, "video") || offline || videoget) v.row = 0;
		if (!strcmp(name, "look")) v.big = true;
		if (shot_media_tile >= 0) v.focus = shot_media_tile;
		if (v.big) {
			v.big_key = MK_BIG + v.focus;
			media_fixture_tex(&v, &v.big_tex, &v.big_w, &v.big_h, "c0.png", T(MEDIA_KIND[AK_BOX]));
		}
	}
	if (!v.a) return;
	media_draw(a, &v);
	if (!strcmp(name, "delete")) {
		/* Delete, the video row's question, over the page */
		ui_scrim(a->r, 0);
		confirm_preview(a, CQ_MEDIA_VIDEO_DELETE, T(S_MEDIA_DELETE_ASK));
	} else if (!strcmp(name, "failed")) {
		/* A picture or a video that did not come, as result_message says it */
		const char *text = T(S_MEDIA_FAILED);
		int w = menu_std_width(a);
		char lines[3][LB_LINE];
		menu_row rows[3];
		int n = 1, i;

		rows[0] = (menu_row){ text, NULL, false };
		if (ui_text_width(ui_font(UI_F_MENU), text) > w) {
			n = ui_balance_lines(ui_font(UI_F_MENU), text, w, 3, lines);
			ui_fit_drawn(text);    /* drawn in lines */
			for (i = 0; i < n; i++) rows[i] = (menu_row){ lines[i], NULL, false };
		}
		ui_scrim(a->r, 0);
		menu_draw(a, T(S_MEDIA_ROW), rows, n, -1, n > 1 ? w : 0, MENU_ZYPEROS);
	}
}
