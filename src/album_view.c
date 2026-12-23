/* SPDX-License-Identifier: GPL-3.0-only */
/* Album's viewer. See src/album_view.h. */
#include "album_view.h"

#include "album_immich.h"
#include "album_screen.h"
#include "album_show.h"
#include "aout_route.h"
#include "device/desk.h"
#include "ds/focus.h"
#include "ds/layout.h"
#include "ds/pop.h"
#include "home.h"
#include "i18n.h"
#include "keyhints_draw.h"
#include "levels.h"
#include "mp4c.h"
#include "mp4video.h"
#include "panel.h"
#include "shotname.h"
#include "texload.h"
#include "theme.h"
#include "ui.h"
#include "uisound.h"
#include "vidstill.h"
#include "zyperdraw.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

/* A picture zoomed is read again at this side at most, so a photo shows
 * more as it grows: 2048 x 1536 is 12 MB, for the one on the screen */
#define ZOOM_SIDE 2048
/* How fast a held direction moves a zoomed picture, units a second */
#define PAN_SPEED 1100
/* How far a step's picture slides in, and a sheet rises */
#define SLIDE 110
#define RISE 90

enum { ROW_PLAY, ROW_COVER, ROW_FAV, ROW_SHOW, ROW_DELETE, ROW_RESTORE, ROW_FOREVER, ROW_SAVE };

typedef struct {
	album_state *st;
	int i;                        /* the place on the screen */
	bool bars_off;
	bool sheet;
	int sel;
	unsigned sheet_at;
	SDL_Rect from;                /* the tile it grew out of, and goes back into */
	unsigned open_at, close_at;
	int slide;
	unsigned slide_at;
	/* The zoom: how many times the size it fits at (1 the whole of it),
	 * and how far its middle is from the screen's, in units. `z_*` are
	 * where the move to it began. */
	int step;
	float pan_x, pan_y;
	float z_step, z_x, z_y;
	unsigned z_at, pan_at;
	bool bars_were;               /* off before the zoom, which hides them */
	/* The picture's game, found once a picture (album_game_of) */
	int game_for, shelf, game;
	bool has_game;
	int rows[7], nrows;
	bool dead[7];
	char name[192], facts[224];
	int words_for;
	/* A recording playing (src/mp4c.h, mp4c_aside): it has been asked for,
	 * it has been heard to play, it played to its end; and the last press,
	 * which the card and the band stay a moment after */
	bool video, begun, ended, cannot;
	unsigned press_at;
	float posed;                  /* a shot's: playing, this far through; 0 for none */
} viewer;

static float part(unsigned at, unsigned now, unsigned ms)
{
	if (!at || now - at >= ms) return 1;
	return ds_out((float)(now - at) / (float)ms);
}

/* ---- the picture -------------------------------------------------------- */

static void want(viewer *v)
{
	album_state *st = v->st;
	album_tex *x = &st->view;
	char path[1536];
	int side = (int)lroundf((float)(ZYPEROS_SCREEN_W > ZYPEROS_SCREEN_H ? ZYPEROS_SCREEN_W : ZYPEROS_SCREEN_H) * ds_focus_k());

	if (v->step > 1) side = side * v->step > ZOOM_SIDE ? ZOOM_SIDE : side * v->step;

	if (st->view_for != v->i) {
		if (x->t) SDL_DestroyTexture(x->t);
		memset(x, 0, sizeof *x);
		st->view_for = v->i;
	}
	album_ask_again(st);
	if (x->asked || x->failed || (x->t && (x->side >= side || !album_tex_cut(x)))) return;
	/* The server's: its larger copy, once it is here; the tile's until then */
	if (st->list_imm && !album_imm_large(st, v->i, path, sizeof path)) return;
	if (!st->list_imm) album_path(album_at(st, v->i), path, sizeof path);
	st->view_side = side;
	if (!texload_running()) {
		if (x->t) SDL_DestroyTexture(x->t);
		x->t = album_load_now(st->a->r, path, side, &x->w, &x->h);
		x->side = side;
		x->failed = !x->t;
	} else if (texload_want_fit(ALBUM_VIEW_SYS, v->i, path, side)) {
		x->asked = true;
	}
}

/* The texture to draw now, and where the picture sits at rest, in units:
 * a screenshot at a whole number of the panel's pixels, the rest fitted */
static const album_tex *picture(viewer *v, SDL_FRect *at)
{
	album_state *st = v->st;
	const album_tex *x = st->view.t ? &st->view : v->i < st->ntex && st->tex[v->i].t ? &st->tex[v->i] : NULL;
	float k = ds_focus_k();
	int pw = (int)lroundf((float)ZYPEROS_SCREEN_W * k), ph = (int)lroundf((float)ZYPEROS_SCREEN_H * k), ow, oh;
	bool whole;

	if (!x) return NULL;
	whole = album_at(st, v->i)->kind == ALB_SHOT && (x == &st->view || !album_tex_cut(x));
	/* A recording at the shape its game was shown at, as it plays */
	if (album_at(st, v->i)->kind == ALB_VIDEO && album_at(st, v->i)->vw) alb_fit(album_at(st, v->i)->vw, album_at(st, v->i)->vh, pw, ph, false, &ow, &oh);
	else alb_fit(x->w, x->h, pw, ph, whole, &ow, &oh);
	at->w = (float)ow / k;
	at->h = (float)oh / k;
	at->x = ((float)ZYPEROS_SCREEN_W - at->w) / 2;
	at->y = ((float)ZYPEROS_SCREEN_H - at->h) / 2;
	return x;
}

/* ---- a recording -------------------------------------------------------- */

static bool is_video(const viewer *v)
{
	return album_at(v->st, v->i)->kind == ALB_VIDEO;
}

/* Playing now, or asked to */
static bool video_moves(const viewer *v)
{
	return v->posed > 0 || (v->video && !v->ended && !v->cannot && (mp4c_playing() || mp4c_waiting()));
}

static void video_play(viewer *v)
{
	const alb_item *it = album_at(v->st, v->i);
	char path[320];

	if (it->days > 0) snprintf(path, sizeof path, "%s/%s", ALB_DELETED_DIR, it->path);
	else snprintf(path, sizeof path, "%s", it->path);
	/* The place MP4 is at is written before its queue makes way */
	if (!v->video) book_keep(true);
	v->video = true;
	v->begun = v->ended = v->cannot = false;
	mp4c_aside(path);
	mp4c_video_show(true);
	fprintf(stderr, "album: plays [%s]\n", path);
}

/* The recording stops, and what MP4 played before it is back as it was */
static void video_stop(viewer *v)
{
	if (!v->video) return;
	v->video = false;
	mp4c_video_show(false);
	mp4c_aside_end();
	fprintf(stderr, "album: video off\n");
}

/* A, on a recording: plays it, holds it, goes on; from the start once it
 * played through */
static void video_press(viewer *v)
{
	if (!v->video || v->ended || v->cannot) video_play(v);
	else mp4c_toggle();
}

/* Once a pass: its end, and a file the player could not open */
static void video_tick(viewer *v)
{
	const mu_now *n = mp4c_now();

	if (!v->video || v->ended || v->cannot) return;
	if (n->state == MU_PLAYING) v->begun = true;
	if (mp4c_waiting() || n->state != MU_STOPPED) return;
	if (v->begun) v->ended = true;
	else v->cannot = true;
	v->press_at = anim_now();
	fprintf(stderr, "album: video %s\n", v->ended ? "ended" : "cannot be played");
}

/* How far it is, 0 to 1 */
static float video_part(const viewer *v)
{
	const mu_now *n = mp4c_now();
	const double len = n->len > 0 ? n->len : (double)album_at(v->st, v->i)->ms / 1000;
	double at = mp4c_at_live();

	if (v->posed > 0) return v->posed;
	if (v->ended) return 1;
	if (!v->video || len <= 0) return 0;
	return (float)(at < 0 ? 0 : at > len ? 1 : at / len);
}

static float mix(float a, float b, float t)
{
	return a + (b - a) * t;
}

/* ---- the zoom ----------------------------------------------------------- */

/* The middle's way from the screen's, kept where the picture covers the
 * screen on each side it is larger on */
static void pan_keep(viewer *v)
{
	SDL_FRect at;
	float mx, my;

	if (!picture(v, &at)) return;
	mx = (float)alb_pan_most((int)lroundf(at.w * (float)v->step), ZYPEROS_SCREEN_W);
	my = (float)alb_pan_most((int)lroundf(at.h * (float)v->step), ZYPEROS_SCREEN_H);
	v->pan_x = v->pan_x > mx ? mx : v->pan_x < -mx ? -mx : v->pan_x;
	v->pan_y = v->pan_y > my ? my : v->pan_y < -my ? -my : v->pan_y;
}

static void zoom_step(viewer *v, int to)
{
	unsigned now = anim_now();
	float t = part(v->z_at, now, DS_MS_MOVE);

	v->z_step = mix(v->z_step, (float)v->step, t);
	v->z_x = mix(v->z_x, v->pan_x, t);
	v->z_y = mix(v->z_y, v->pan_y, t);
	v->z_at = now ? now : 1;
	/* The bars are out of the way of a picture looked at closely, and back
	 * with the whole of it, if they were there */
	if (v->step == 1) {
		v->bars_were = v->bars_off;
		v->bars_off = true;
	} else if (to == 1) {
		v->bars_off = v->bars_were;
	}
	v->pan_x = v->pan_x * (float)to / (float)v->step;
	v->pan_y = v->pan_y * (float)to / (float)v->step;
	v->step = to;
	pan_keep(v);
	fprintf(stderr, "album: picture at %dx\n", to);
}

/* The whole picture again, at once: another one came */
static void zoom_rest(viewer *v)
{
	if (v->step > 1) v->bars_off = v->bars_were;
	v->step = 1;
	v->z_step = 1;
	v->pan_x = v->pan_y = v->z_x = v->z_y = 0;
	v->z_at = 0;
}

/* A held direction moves a zoomed picture under the screen, on both axes at
 * once; one that cannot move is heard on its press */
static void pan(viewer *v)
{
	const in_state *in = &v->st->a->in;
	unsigned now = anim_now();
	float d = (float)(now - v->pan_at > 50 ? 50 : now - v->pan_at) * PAN_SPEED / 1000, x = v->pan_x, y = v->pan_y;
	int dx = (in->down[IN_LEFT] != 0) - (in->down[IN_RIGHT] != 0), dy = (in->down[IN_UP] != 0) - (in->down[IN_DOWN] != 0);

	v->pan_at = now;
	if (!dx && !dy) return;
	v->pan_x += (float)dx * d;
	v->pan_y += (float)dy * d;
	pan_keep(v);
	if (d > 0 && v->pan_x == x && v->pan_y == y &&
	    (in->pressed[IN_LEFT] || in->pressed[IN_RIGHT] || in->pressed[IN_UP] || in->pressed[IN_DOWN]))
		uisound_play(DS_SOUND_EDGE);
}

/* ---- the sheet's rows --------------------------------------------------- */

static void rows_for(viewer *v)
{
	album_state *st = v->st;
	const alb_item *it = album_at(st, v->i);

	if (v->game_for != v->i) {
		v->has_game = alb_of_game(it) && !st->list_del && album_game_of(st, it, &v->shelf, &v->game);
		v->game_for = v->i;
	}
	v->nrows = 0;
	memset(v->dead, 0, sizeof v->dead);
	if (st->list_imm) {
		v->rows[v->nrows++] = ROW_SAVE;
		v->rows[v->nrows++] = ROW_SHOW;
		return;
	}
	if (st->list_del) {
		v->rows[v->nrows++] = ROW_RESTORE;
		v->rows[v->nrows++] = ROW_FOREVER;
		return;
	}
	if (alb_of_game(it) && it->owner >= 0) {
		/* A game of a system turned off the home has no shelf to start
		 * from: its screenshots are here, and its cover can be set */
		v->dead[v->nrows] = !v->has_game || v->shelf >= st->a->sys.count;
		v->rows[v->nrows++] = ROW_PLAY;
		if (it->kind == ALB_SHOT) {
			v->dead[v->nrows] = !v->has_game;
			v->rows[v->nrows++] = ROW_COVER;
		}
	}
	v->rows[v->nrows++] = ROW_FAV;
	v->rows[v->nrows++] = ROW_SHOW;
	v->rows[v->nrows++] = ROW_DELETE;
}

static const char *row_word(const viewer *v, int row)
{
	switch (row) {
	case ROW_PLAY: return T(S_ALBUM_PLAY);
	case ROW_COVER: return T(S_MEDIA_USE);
	case ROW_FAV: return T(album_at(v->st, v->i)->fav ? S_ALBUM_FAV_REMOVE : S_ALBUM_FAV_ADD);
	case ROW_SHOW: return T(S_ALBUM_SHOW);
	case ROW_DELETE: return T(S_GAMEMENU_DELETE_YES);
	case ROW_RESTORE: return T(S_ALBUM_RESTORE);
	case ROW_SAVE: return T(S_IMMICH_SAVE);
	default: return T(S_ALBUM_FOREVER);
	}
}

/* ---- the frame ---------------------------------------------------------- */

static void words(viewer *v)
{
	if (v->words_for == v->i) return;
	album_words(v->st, album_at(v->st, v->i), v->name, sizeof v->name, v->facts, sizeof v->facts);
	v->words_for = v->i;
}

static void draw_bars(viewer *v)
{
	album_state *st = v->st;
	SDL_Renderer *r = st->a->r;
	TTF_Font *title = ui_face_at(32, true), *meta = page_font(PAGE_META);
	const alb_item *it = album_at(st, v->i);
	int W = ZYPEROS_SCREEN_W, H = ZYPEROS_SCREEN_H, band = H - DS_ALBUM_BAND_H, nf = 0, nw, fw, cw, x;
	const int in = DS_ALBUM_BAR_IN;
	SDL_Color plate = ui_col(theme()->surface, 237);
	char name[192], place[48], zoom[24];
	key_hint hints[5];
	ui_glyph cloud = album_backup_mark(it);

	/* The card: the name, and under it the system and when */
	ui_fit_text(title, v->name, name, sizeof name, W - 340);
	nw = ui_text_width(title, name) + (it->fav && !st->list_del ? 38 : 0);
	fw = ui_text_width(meta, v->facts) + (cloud != UI_GLYPH_COUNT ? 40 : 0);
	cw = (nw > fw ? nw : fw) + 2 * DS_ALBUM_NAME_PAD;
	ui_round_rect(r, &(SDL_Rect){ in, in, cw, DS_ALBUM_NAME_H }, 18, plate);
	x = in + DS_ALBUM_NAME_PAD;
	if (it->fav && !st->list_del) {
		draw_heart(r, (float)x + 12, (float)(in + DS_ALBUM_NAME_AT), 12, ui_col(theme()->favorite, 255));
		x += 38;
	}
	ui_text(r, title, name, x, ui_cap_y(title, in + DS_ALBUM_NAME_AT), -1, UI_TEXT);
	ui_text(r, meta, v->facts, in + DS_ALBUM_NAME_PAD, ui_cap_y(meta, in + DS_ALBUM_FACTS_AT), -1, UI_TEXT_DIM);
	if (cloud != UI_GLYPH_COUNT) ui_glyph_draw(r, cloud, in + DS_ALBUM_NAME_PAD + fw - 14, in + DS_ALBUM_FACTS_AT, 28, UI_TEXT_DIM);
	/* Its place among those in sight */
	if (st->list_imm) album_imm_place(st, v->i, place, sizeof place);
	else snprintf(place, sizeof place, "%d / %d", v->i + 1, st->nlist);
	fw = ui_text_width(meta, place);
	ui_round_rect(r, &(SDL_Rect){ W - in - fw - 40, in, fw + 40, DS_ALBUM_COUNT_H }, 18, plate);
	ui_text(r, meta, place, W - in - 20, ui_cap_y(meta, in + DS_ALBUM_COUNT_H / 2), 1, UI_TEXT_DIM);

	/* The band: the strip of pictures either side, the one on screen larger */
	ui_round_rect(r, &(SDL_Rect){ 0, band, W, DS_ALBUM_BAND_H }, 0, plate);
	/* Where a recording is, along the band's top, a track from side to side
	 * filled to there; and its times at the strip's two ends, which end
	 * short of them */
	if (it->kind == ALB_VIDEO) {
		const int bx = DS_ALBUM_SIDE, bw = W - 2 * DS_ALBUM_SIDE, by = band - DS_BAR / 2, my = band + 12 + DS_ALBUM_STRIP_ON / 2;
		const float at = video_part(v);
		const int fill = (int)lroundf((float)bw * at);
		char t[24];
		int l = bx, e = bx + bw;

		ui_round_rect(r, &(SDL_Rect){ bx, by, bw, DS_BAR }, DS_BAR / 2, ui_col(theme()->track, 255));
		if (fill >= DS_BAR) ui_round_rect(r, &(SDL_Rect){ bx, by, fill, DS_BAR }, DS_BAR / 2, ui_col(theme()->accent_ink, 255));
		if (it->ms) {
			vidstill_time(it->ms, t, sizeof t);
			ui_text(r, meta, t, e, ui_cap_y(meta, my), 1, UI_TEXT_DIM);
			/* As wide as the length is, so the strip holds still */
			l += ui_text_width(meta, t) + 20;
			e -= ui_text_width(meta, t) + 20;
			vidstill_time((long)((float)it->ms * at), t, sizeof t);
			ui_text(r, meta, t, bx, ui_cap_y(meta, my), -1, UI_TEXT_DIM);
		}
		SDL_RenderSetClipRect(r, &(SDL_Rect){ l, band, e - l, DS_ALBUM_BAND_H });
	}
	for (int d = -8; d <= 8; d++) {
		int j = v->i + d, s = d ? DS_ALBUM_STRIP : DS_ALBUM_STRIP_ON, cy = band + 12 + DS_ALBUM_STRIP_ON / 2;
		int cx = W / 2 + (d ? (d > 0 ? 1 : -1) * (DS_ALBUM_STRIP_ON / 2 + 6 + DS_ALBUM_STRIP / 2 + (abs(d) - 1) * (DS_ALBUM_STRIP + 6)) : 0);
		SDL_Rect q = { cx - s / 2, cy - s / 2, s, s };

		if (j < 0 || j >= st->nlist || q.x + s < 0 || q.x > W) continue;
		if (!d) ui_round_rect(r, &(SDL_Rect){ q.x - 4, q.y - 4, s + 8, s + 8 }, 6, ui_col(theme()->accent_ink, 255));
		album_tile_draw(st, j, &q);
	}
	SDL_RenderSetClipRect(r, NULL);
	hints[nf++] = (key_hint){ "B", T(S_GAMES_BACK) };
	/* Delete is in More too, and in Recently Deleted its words are long:
	 * there it is said, and here the zoom */
	if (st->list_del) {
		hints[nf++] = (key_hint){ abk_name(st->keys.key[ABK_DELETE]), T(S_ALBUM_FOREVER) };
		hints[nf++] = (key_hint){ abk_name(st->keys.key[ABK_FAV]), T(S_ALBUM_RESTORE) };
	} else {
		snprintf(zoom, sizeof zoom, "%s/%s", abk_name(st->keys.key[ABK_OUT]), abk_name(st->keys.key[ABK_IN]));
		if (it->kind != ALB_VIDEO) hints[nf++] = (key_hint){ zoom, T(S_ALBUM_ZOOM) };
		if (!st->list_imm) hints[nf++] = (key_hint){ abk_name(st->keys.key[ABK_FAV]), T(it->fav ? S_ALBUM_UNFAVORITE : S_ALBUM_FAVORITE) };
	}
	hints[nf++] = (key_hint){ "MENU", T(S_ALBUM_MORE) };
	hints[nf++] = (key_hint){ "A", T(it->kind != ALB_VIDEO ? S_ALBUM_HIDE_BARS : video_moves(v) ? S_MP4_HINT_PAUSE : S_MP4_HINT_PLAY) };
	keyhints_draw(r, hints, nf, DS_ALBUM_SIDE, W - DS_ALBUM_SIDE, H - (768 - DS_FOOT_Y), KEYHINTS_SPREAD, true, 255);
}

static void draw_sheet(viewer *v, unsigned now)
{
	album_state *st = v->st;
	SDL_Renderer *r = st->a->r;
	TTF_Font *title = ui_face_at(37, true), *meta = page_font(PAGE_META), *rowf = ui_face_at(37, false);
	const alb_item *it = album_at(st, v->i);
	int W = ZYPEROS_SCREEN_W, H = ZYPEROS_SCREEN_H, x = DS_ALBUM_SIDE, w = W - 2 * DS_ALBUM_SIDE;
	int h = 26 + 46 + 38 + 38 + 26 + v->nrows * DS_ALBUM_SHEET_ROW + 18, y = H - h + (int)lroundf((float)RISE * (1 - part(v->sheet_at, now, DS_MS_MOVE)));
	char name[192], line[320];

	ui_scrim(r, 0);
	ui_panel(r, &(SDL_Rect){ x, y, w, h + DS_RADIUS_PANEL + RISE }, DS_RADIUS_PANEL);
	ui_fit_text(title, v->name, name, sizeof name, w - 80);
	ui_text(r, title, name, x + 40, ui_cap_y(title, y + 26 + 23), -1, UI_TEXT);
	if (it->kind == ALB_SHOT && st->view.t && st->view_for == v->i)
		snprintf(line, sizeof line, "%s \xc2\xb7 %d \xc3\x97 %d", v->facts, st->view.w, st->view.h);
	else
		snprintf(line, sizeof line, "%s", v->facts);
	ui_text(r, meta, line, x + 40, ui_cap_y(meta, y + 26 + 46 + 19), -1, UI_TEXT_DIM);
	if (st->list_del) snprintf(line, sizeof line, TN(S_ALBUM_IN_DELETED, it->days), it->days);
	else snprintf(line, sizeof line, "%s", st->list_imm ? T(S_IMMICH_IN_IMMICH) : album_backup_where(it));
	ui_text(r, meta, line, x + 40, ui_cap_y(meta, y + 26 + 46 + 38 + 19), -1, UI_TEXT_DIM);
	ui_round_rect(r, &(SDL_Rect){ x + 40, y + 26 + 46 + 38 + 38 + 12, w - 80, 2 }, 0, ui_col(theme()->edge, 255));
	for (int k = 0; k < v->nrows; k++) {
		int ry = y + 26 + 46 + 38 + 38 + 26 + k * DS_ALBUM_SHEET_ROW;
		bool on = k == v->sel;

		if (on) ui_round_rect(r, &(SDL_Rect){ x + 26, ry, w - 52, DS_ALBUM_SHEET_ROW }, DS_RADIUS_ROW, ui_col(theme()->accent, 255));
		ui_text(r, rowf, row_word(v, v->rows[k]), x + 40, ui_cap_y(rowf, ry + DS_ALBUM_SHEET_ROW / 2), -1,
		        on ? ui_col(theme()->on_accent, v->dead[k] ? 140 : 255) : v->dead[k] ? UI_TEXT_DIM : UI_TEXT_SOFT);
	}
}

static void view_draw(viewer *v)
{
	album_state *st = v->st;
	SDL_Renderer *r = st->a->r;
	unsigned now = anim_now();
	int W = ZYPEROS_SCREEN_W, H = ZYPEROS_SCREEN_H;
	float t = v->close_at ? 1 - part(v->close_at, now, DS_MS_MOVE) : part(v->open_at, now, DS_MS_MOVE);
	float st_ = part(v->slide_at, now, DS_MS_MOVE);
	const album_tex *x;
	SDL_FRect at;
	SDL_Texture *vt = NULL;
	SDL_Rect vs;
	/* A recording's card and band go a moment after the last press while it
	 * plays, and stay while it is held or done */
	const bool away = video_moves(v) && now - v->press_at >= DS_MS_HOLD_CONTROLS;

	want(v);
	words(v);
	if (v->video) {
		mp4v_update(r);
		if (v->begun || v->ended) vt = mp4v_texture(&vs);
	} else if (v->posed > 0) {
		if (!mp4v_texture(NULL)) mp4v_test_picture(r, 256, 224);
		vt = mp4v_texture(&vs);
	}
	/* The page under it while it grows out of its tile, or goes back */
	if (t < 1) album_draw_page(st);
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	SDL_SetRenderDrawColor(r, theme()->ink.r, theme()->ink.g, theme()->ink.b, (Uint8)lroundf(255 * t));
	SDL_RenderFillRect(r, &(SDL_Rect){ 0, 0, W, H });
	if (t >= 1) ui_fit_frame();   /* the ink covers what was drawn (the host's fit check) */

	x = picture(v, &at);
	/* Its frames over where its still was; one with no still has the
	 * screen to itself */
	if (vt && t >= 1) {
		SDL_FRect dst = x ? at : (SDL_FRect){ 0, 0, (float)W, (float)H };

		if (!x) {
			const SDL_Rect q = mp4v_fit((SDL_Rect){ 0, 0, W, H });

			dst = (SDL_FRect){ (float)q.x, (float)q.y, (float)q.w, (float)q.h };
		}
		SDL_SetTextureScaleMode(vt, SDL_ScaleModeLinear);
		SDL_RenderCopyF(r, vt, &vs, &dst);
	} else if (x) {
		SDL_Rect src = { 0, 0, x->w, x->h };
		SDL_FRect dst = at;
		bool larger;

		if (t < 1) {
			/* From its tile, the middle square of it, to the whole of it */
			int sq = x->w < x->h ? x->w : x->h;

			src.x = (int)lroundf(mix((float)(x->w - sq) / 2, 0, t));
			src.y = (int)lroundf(mix((float)(x->h - sq) / 2, 0, t));
			src.w = (int)lroundf(mix((float)sq, (float)x->w, t));
			src.h = (int)lroundf(mix((float)sq, (float)x->h, t));
			dst.x = mix((float)v->from.x, at.x, t);
			dst.y = mix((float)v->from.y, at.y, t);
			dst.w = mix((float)v->from.w, at.w, t);
			dst.h = mix((float)v->from.h, at.h, t);
		}
		if (v->step > 1 || v->z_at) {
			float z = part(v->z_at, now, DS_MS_MOVE), s = mix(v->z_step, (float)v->step, z);

			dst.x = (float)W / 2 + mix(v->z_x, v->pan_x, z) - dst.w * s / 2;
			dst.y = (float)H / 2 + mix(v->z_y, v->pan_y, z) - dst.h * s / 2;
			dst.w *= s;
			dst.h *= s;
			if (z >= 1 && v->step == 1) v->z_at = 0;
		}
		dst.x += (float)(v->slide * SLIDE) * (1 - st_);
		larger = dst.w * ds_focus_k() >= (float)src.w;
		SDL_SetTextureScaleMode(x->t, larger && album_at(st, v->i)->kind == ALB_SHOT ? SDL_ScaleModeNearest : SDL_ScaleModeLinear);
		SDL_SetTextureAlphaMod(x->t, (Uint8)lroundf(64 + 191 * st_));
		SDL_RenderCopyF(r, x->t, &src, &dst);
		SDL_SetTextureAlphaMod(x->t, 255);
	} else if (st->view.failed && st->view_for == v->i && !is_video(v)) {
		TTF_Font *f = ui_font(UI_F_META);

		ui_text(r, f, T(S_ALBUM_CANNOT_SHOW), W / 2, ui_cap_y(f, H / 2), 0, (SDL_Color){ 228, 226, 216, 255 });
	}
	/* A video of the server's: its mark in the middle, since A plays none */
	if (t >= 1 && st->list_imm && album_imm_ms(st, v->i) && !v->sheet) ui_glyph_draw(r, UI_GLYPH_PLAY, W / 2, H / 2, 120, (SDL_Color){ 255, 255, 255, 220 });
	/* Nothing of it here yet: its color, in a photo's shape */
	if (!x && st->list_imm) ui_round_rect(r, &(SDL_Rect){ (W - H * 4 / 3) / 2, 0, H * 4 / 3, H }, 0, album_imm_color(st, v->i));
	if (!x && st->list_imm && album_imm_pill(st)) {
		TTF_Font *f = ui_font(UI_F_META);

		ui_text(r, f, T(S_MENU_NEEDS_WIFI), W / 2, ui_cap_y(f, H / 2), 0, (SDL_Color){ 228, 226, 216, 255 });
	}
	if (t >= 1 && is_video(v) && !v->sheet) {
		if (v->cannot) {
			TTF_Font *f = ui_font(UI_F_META);
			const int w = ui_text_width(f, T(S_ALBUM_VIDEO_CANNOT)) + 56;

			ui_round_rect(r, &(SDL_Rect){ (W - w) / 2, H / 2 - 34, w, 68 }, 18, ui_col(theme()->surface, 237));
			ui_text(r, f, T(S_ALBUM_VIDEO_CANNOT), W / 2, ui_cap_y(f, H / 2), 0, UI_TEXT);
		} else if (!video_moves(v)) {
			/* Not moving: the mark in the middle that A plays it */
			ui_round_rect(r, &(SDL_Rect){ W / 2 - 52, H / 2 - 52, 104, 104 }, 52, (SDL_Color){ 0, 0, 0, 150 });
			album_play_mark(r, (float)W / 2 - 16, (float)H / 2, 44, (SDL_Color){ 255, 255, 255, 255 });
		}
	}
	if (t >= 1 && !away && (!v->bars_off || v->sheet)) draw_bars(v);
	if (v->sheet) {
		rows_for(v);
		draw_sheet(v, now);
	}
	ds_pop_draw(r, plat_now_ms());
}

static void view_base(app *a, void *ctx)
{
	(void)a;
	view_draw(ctx);
}

/* ---- the keys ----------------------------------------------------------- */

static long key_of(const album_state *st, int j)
{
	alb_head h;

	/* A day each, whatever its age and the grid's zoom */
	alb_head_of(album_at(st, j)->when, album_now(), ALB_G_DAYS, &h);
	return h.key;
}

static void step_to(viewer *v, int to, in_button b)
{
	step_sound(v->st->a, b, v->i, to);
	v->slide = to > v->i ? 1 : -1;
	v->slide_at = anim_now();
	video_stop(v);
	v->i = to;
	zoom_rest(v);
	album_focus(v->st, to);
}

/* After something left the list: the place kept, or the last one. False
 * when nothing is left to show. */
static bool settle(viewer *v)
{
	album_state *st = v->st;

	if (!st->nlist || !pictures_in_sight(st)) return false;
	if (v->i >= st->nlist) v->i = st->nlist - 1;
	zoom_rest(v);
	album_focus(st, v->i);
	v->words_for = v->game_for = -1;
	v->slide = 1;
	v->slide_at = anim_now();
	return true;
}

/* A row of the sheet, or its key on the picture. 1: done and still here;
 * 0: nothing is left to show; ALBUM_VIEW_PLAY: the game starts. */
static int act(viewer *v, int row)
{
	album_state *st = v->st;
	app *a = st->a;
	int n = st->nlist;

	switch (row) {
	case ROW_SAVE:
		if (album_imm_save(st, v->i)) v->sheet = false;
		return 1;
	case ROW_PLAY:
		if (!v->has_game || v->shelf >= a->sys.count) { uisound_play(DS_SOUND_DENY); return 1; }
		uisound_play(DS_SOUND_ACCEPT);
		video_stop(v);
		st->play_shelf = v->shelf;
		st->play_game = v->game;
		return ALBUM_VIEW_PLAY;
	case ROW_COVER:
		if (!v->has_game || !album_do_cover(st, v->i, v->shelf, v->game)) { uisound_play(DS_SOUND_DENY); return 1; }
		uisound_play(DS_SOUND_ACCEPT);
		v->sheet = false;
		return 1;
	case ROW_FAV:
		if (!album_do_fav(st, v->i)) return 1;
		v->sheet = false;
		/* The picture stays, but for in Favorites, which it left */
		if (st->nlist == n) return 1;
		return settle(v) ? 1 : 0;
	case ROW_SHOW: {
		int to;

		/* In Recently Deleted there is nothing to show */
		if (st->list_del) { uisound_play(DS_SOUND_DENY); return 1; }
		uisound_play(DS_SOUND_ACCEPT);
		v->sheet = false;
		/* The slideshow is of pictures: a recording stops for it */
		video_stop(v);
		to = album_show(st, v->i);
		zoom_rest(v);
		v->i = to;
		album_focus(st, to);
		v->words_for = v->game_for = -1;
		return 1;
	}
	case ROW_DELETE:
		video_stop(v);
		if (!album_do_delete(st, v->i)) return 1;
		v->sheet = false;
		return settle(v) ? 1 : 0;
	case ROW_RESTORE:
		video_stop(v);
		if (!album_do_restore(st, v->i)) return 1;
		v->sheet = false;
		return settle(v) ? 1 : 0;
	default:
		video_stop(v);
		if (!album_do_forever(st, v->i) || !a->running) return 1;
		v->sheet = false;
		return settle(v) ? 1 : 0;
	}
}

/* This pass's keys: 1 to go on, 0 when the list emptied, ALBUM_VIEW_PLAY,
 * or 2 for B */
static int view_keys(viewer *v)
{
	album_state *st = v->st;
	app *a = st->a;
	in_state *in = &a->in;
	const abk_keys *k = &st->keys;
	int n = st->nlist;

	if (v->sheet) {
		rows_for(v);
		if (in_repeat(in, IN_UP) || in_repeat(in, IN_DOWN)) {
			int to = (v->sel + (in_repeat(in, IN_UP) ? -1 : 1) + v->nrows) % v->nrows;

			step_sound(a, in->pressed[IN_UP] || in->held[IN_UP] ? IN_UP : IN_DOWN, v->sel, to);
			v->sel = to;
		} else if (in->pressed[IN_ACCEPT]) {
			return act(v, v->rows[v->sel]);
		} else if (in->pressed[IN_BACK] || in->pressed[IN_MENU]) {
			uisound_play(DS_SOUND_BACK);
			v->sheet = false;
		}
		return 1;
	}
	if (is_video(v)) {
		/* A press while the bars are away brings them back and does what it
		 * does, as on a picture whose bars A hid */
		for (int b = 0; b < IN_COUNT; b++)
			if (in->pressed[b]) v->press_at = anim_now();
		if (in->pressed[IN_ACCEPT]) {
			/* No sound of ours over the recording's own */
			if (!video_moves(v)) uisound_play(DS_SOUND_ACCEPT);
			v->bars_off = false;
			video_press(v);
			return 1;
		}
		if (in->pressed[k->key[ABK_IN]] || in->pressed[k->key[ABK_OUT]]) {
			uisound_play(DS_SOUND_EDGE);
			return 1;
		}
	}
	if (in->pressed[IN_ACCEPT] && st->list_imm && album_imm_ms(st, v->i)) {
		uisound_play(DS_SOUND_DENY);
		ds_pop_say(-1, T(S_IMMICH_VIDEO), plat_now_ms());
		return 1;
	}
	if (in->pressed[IN_ACCEPT]) {
		uisound_play(DS_SOUND_ACCEPT);
		v->bars_off = !v->bars_off;
		return 1;
	}
	if (in->pressed[k->key[ABK_IN]]) {
		if (v->step >= ALB_STEPS || !st->view.t) {
			uisound_play(DS_SOUND_EDGE);
		} else {
			step_sound(a, IN_R1, 0, 1);
			zoom_step(v, v->step + 1);
		}
		return 1;
	}
	/* Farther than the whole of it is the page, as B */
	if (in->pressed[k->key[ABK_OUT]]) {
		if (v->step == 1) {
			uisound_play(DS_SOUND_BACK);
			return 2;
		}
		step_sound(a, IN_L1, 0, 1);
		zoom_step(v, v->step - 1);
		return 1;
	}
	if (v->step > 1) {
		if (in->pressed[IN_BACK]) {
			uisound_play(DS_SOUND_BACK);
			zoom_step(v, 1);
			return 1;
		}
		pan(v);
		if (in->pressed[IN_LEFT] || in->pressed[IN_RIGHT] || in->pressed[IN_UP] || in->pressed[IN_DOWN] ||
		    in->down[IN_LEFT] || in->down[IN_RIGHT] || in->down[IN_UP] || in->down[IN_DOWN]) return 1;
	} else {
		/* Any other key brings the card and the band back, and does what it does */
		for (int b = 0; b < IN_COUNT; b++)
			if (in->pressed[b] && b != IN_ACCEPT) v->bars_off = false;
	}
	if (in->pressed[IN_BACK]) {
		uisound_play(DS_SOUND_BACK);
		return 2;
	}
	if (in->pressed[IN_MENU]) {
		uisound_play(DS_SOUND_ACCEPT);
		/* The sheet is over a recording that waits */
		if (video_moves(v)) mp4c_toggle();
		v->sheet = true;
		v->sel = 0;
		v->sheet_at = anim_now();
		return 1;
	}
	if (in_repeat(in, IN_LEFT) || in_repeat(in, IN_RIGHT)) {
		in_button b = in_repeat(in, IN_LEFT) ? IN_LEFT : IN_RIGHT;
		int to = v->i + (b == IN_LEFT ? -1 : 1);

		if (to < 0 || to >= n) { if (in->pressed[b]) uisound_play(DS_SOUND_EDGE); }
		else step_to(v, to, b);
		return 1;
	}
	if (in->pressed[k->key[ABK_PREV]] || in->pressed[k->key[ABK_NEXT]]) {
		/* The first picture of the day before, or of the day after */
		long key = key_of(st, v->i);
		int j = v->i;

		bool after = in->pressed[k->key[ABK_NEXT]];

		if (after) {
			while (j < n && key_of(st, j) == key) j++;
		} else {
			while (j > 0 && key_of(st, j - 1) == key) j--;
			if (j > 0) {
				long kp = key_of(st, --j);

				while (j > 0 && key_of(st, j - 1) == kp) j--;
			} else {
				j = v->i ? 0 : -1;
			}
		}
		if (j < 0 || j >= n || j == v->i) uisound_play(DS_SOUND_EDGE);
		else step_to(v, j, after ? IN_R1 : IN_L1);
		return 1;
	}
	/* Nothing there changes from here */
	if (st->list_imm && (in->pressed[k->key[ABK_FAV]] || in->pressed[k->key[ABK_DELETE]])) {
		uisound_play(DS_SOUND_DENY);
		return 1;
	}
	if (in->pressed[k->key[ABK_FAV]]) return act(v, st->list_del ? ROW_RESTORE : ROW_FAV);
	if (in->pressed[k->key[ABK_DELETE]]) return act(v, st->list_del ? ROW_FOREVER : ROW_DELETE);
	if (in->pressed[IN_START] && abk_of(k, IN_START) < 0) return act(v, ROW_SHOW);
	return 1;
}

static void view_open(viewer *v, album_state *st, int at, SDL_Rect from)
{
	memset(v, 0, sizeof *v);
	v->st = st;
	v->i = at;
	v->from = from;
	v->words_for = v->game_for = -1;
	v->step = 1;
	v->z_step = 1;
	v->press_at = anim_now();
}

int album_view(album_state *st, int at, SDL_Rect from)
{
	app *a = st->a;
	viewer v;
	unsigned no;
	int out = at;
	void (*was_page)(app *, void *) = g_base_page;
	void *was_ctx = g_base_ctx;

	view_open(&v, st, at, from);
	v.open_at = anim_now();
	g_base_page = view_base;
	g_base_ctx = &v;
	while (!want_quit && a->running) {
		int k;

		plat_input_poll(&a->in);
		mp4_poll();
		video_tick(&v);
		aout_apply(false);
		if (a->in.quit_requested) { a->running = false; break; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) { power_off(a); break; }
		levels_keys(&a->in, BOOST_HIDE);
		if (v.close_at) {
			if (anim_now() - v.close_at >= DS_MS_MOVE) break;
		} else if ((k = view_keys(&v)) != 1) {
			if (k == 0) { out = ALBUM_VIEW_EMPTY; break; }
			if (k == ALBUM_VIEW_PLAY) { out = ALBUM_VIEW_PLAY; break; }
			/* B: back into its tile, where the page now has it */
			out = v.i;
			v.from = album_cell_on_screen(st, v.i);
			video_stop(&v);
			v.close_at = anim_now();
			v.z_at = 0;
			v.bars_off = true;
		}
		if (g_menu_closing) break;

		no = st->list_no;
		album_tick(st);
		if (st->list_no != no) {
			/* The list is another: the page kept its focus on this photo, or
			 * near it, and nothing here is of the old one any more */
			if (!st->nlist) { out = ALBUM_VIEW_EMPTY; break; }
			v.i = st->cur;
			v.sheet = false;
			v.words_for = v.game_for = -1;
			zoom_rest(&v);
			if (v.close_at) out = v.i;
		}
		tick_tint(a);
		tick_theme(a);
		view_draw(&v);
#ifdef ZYPEROS_DESK
		/* tools/desk's `state`: the viewer or its sheet, the place, and the
		 * picture's path or the sheet's row (tools/album-walk-check.py) */
		if (st->nlist && v.i < st->nlist && !v.close_at)
			desk_note_focus(v.sheet ? "Album Sheet" : "Album Viewer", v.sheet ? v.sel : v.i,
			                v.sheet ? row_word(&v, v.rows[v.sel]) : album_at(st, v.i)->path);
#endif
		panel_leave_draw(a, 0);
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(16);
	}
	video_stop(&v);
	g_base_page = was_page;
	g_base_ctx = was_ctx;
	if (st->view.t) SDL_DestroyTexture(st->view.t);
	memset(&st->view, 0, sizeof st->view);
	st->view_for = -1;
	return out;
}

void album_view_shot(album_state *st, const char *name)
{
	static viewer v;
	static bool made;

	if (!made) {
		int at = 0;

		made = true;
		/* A file of the player's own, or the one that is no picture */
		if (!strcmp(name, "viewer-photo") || !strcmp(name, "viewer-broken"))
			for (int i = 0; i < st->nlist; i++) {
				const alb_item *it = album_at(st, i);

				if (it->kind != ALB_PIC) continue;
				if (!strcmp(name, "viewer-broken") == !!strstr(it->path, "Broken")) { at = i; break; }
			}
		/* The newest recording */
		if (strstr(name, "video"))
			for (int i = 0; i < st->nlist; i++)
				if (album_at(st, i)->kind == ALB_VIDEO) { at = i; break; }
		/* A screenshot of a system turned off the home */
		if (!strcmp(name, "sheet-off"))
			for (int i = 0; i < st->nlist; i++) {
				const alb_item *it = album_at(st, i);

				if (it->kind == ALB_SHOT && it->owner >= st->a->sys.count) { at = i; break; }
			}
		view_open(&v, st, at, (SDL_Rect){ 0, 0, 0, 0 });
		album_focus(st, at);
		v.bars_off = !strcmp(name, "viewer-bars-off");
		if (!strcmp(name, "viewer-video-playing")) v.posed = .35f;
		v.cannot = !strcmp(name, "viewer-video-broken");
		/* Twice in, moved toward its corner */
		if (!strcmp(name, "viewer-zoom")) {
			want(&v);
			zoom_step(&v, 3);
			v.pan_x = v.pan_y = 9999;
			pan_keep(&v);
			v.z_at = 0;
		}
		if (!strncmp(name, "sheet", 5)) {
			v.sheet = true;
			/* What its rows offer, for the checks that run a shot of it */
			rows_for(&v);
			fprintf(stderr, "album: sheet of [%s]:", album_at(st, at)->path);
			for (int k = 0; k < v.nrows; k++)
				fprintf(stderr, " %s%s", v.rows[k] == ROW_PLAY ? "play" : v.rows[k] == ROW_COVER ? "cover" : "row",
				        v.dead[k] ? " (dead)" : "");
			fprintf(stderr, "\n");
		}
	}
	view_draw(&v);
}
