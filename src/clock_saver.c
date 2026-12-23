/* SPDX-License-Identifier: GPL-3.0-only */
/* The clock screensaver on the screen. See src/clock_saver.h. */
#include "clock_saver.h"

#include "clock.h"
#include "clockscene.h"
#include "ds/focus.h"
#include "ds/layout.h"
#include "hemisphere.h"
#include "i18n.h"
#include "panel.h"
#include "randgame.h"
#include "ui.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

const char *g_shot_clock, *g_shot_clock_day;
int g_shot_clock_ms = 2000;
bool g_shot_clock_south;

static SDL_Texture *g_tex, *g_small;
static uint32_t *g_px;
static int g_w, g_h;
static unsigned g_drawn, g_from, g_turn;   /* when it began, and at which of his turns */
static clockscene_now g_is;

/* The time, and the place it is told over; `ms` for what moves */
static void now_is(clockscene_now *n, unsigned ms)
{
	struct timespec wall = { 0 };
	struct tm *tm = &n->tm;
	time_t t;

	/* The wall's clock to the millisecond: what a minute of its own does begins on its second */
	clock_gettime(CLOCK_REALTIME, &wall);
	t = wall.tv_sec;
	*n = (clockscene_now){ .h24 = g_clock24, .south = zone_south(getenv("TZ")), .ms = ms, .sub = (uint16_t)(wall.tv_nsec / 1000000) };
	localtime_r(&t, tm);
	/* Never set, on the tutorial's step: any time but a wrong one */
	if (!clock_is_set(t)) {
		tm->tm_hour = 10;
		tm->tm_min = 8;
	}
	if (g_shot_clock) {
		n->ms = (uint32_t)g_shot_clock_ms;
		n->south = g_shot_clock_south;
		n->sub = 0;
	}
	if (g_shot_clock && sscanf(g_shot_clock, "%d:%d", &tm->tm_hour, &tm->tm_min) == 2) {
		static const int KEY[12] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
		int y = 2026, m = 12, d = 22;

		/* A shot of another day: --saver-day 2026-06-24 */
		if (g_shot_clock_day && (sscanf(g_shot_clock_day, "%d-%d-%d", &y, &m, &d) != 3 || m < 1 || m > 12 || d < 1 || d > 31)) y = 2026, m = 12, d = 22;
		tm->tm_sec = 0;
		tm->tm_year = y - 1900;
		tm->tm_mon = m - 1;
		tm->tm_mday = d;
		/* Its day of the week, for the words under the time */
		y -= m < 3;
		tm->tm_wday = (y + y / 4 - y / 100 + y / 400 + KEY[m - 1] + d) % 7;
	}
}

bool clock_saver_time(struct tm *tm)
{
	const time_t t = time(NULL);

	localtime_r(&t, tm);
	if (g_shot_saver < 0) return clock_is_set(t);
	tm->tm_hour = 10;
	tm->tm_min = 8;
	tm->tm_sec = 0;
	return true;
}

void clock_saver_small_free(void)
{
	if (g_small) SDL_DestroyTexture(g_small);
	g_small = NULL;
}

/* A texture of w x h cells, drawn sharp; NULL with none to be had */
static SDL_Texture *cells(SDL_Renderer *r, int w, int h)
{
	SDL_Texture *t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);

	if (t) SDL_SetTextureScaleMode(t, SDL_ScaleModeNearest);
	return t;
}

void clock_saver_end(void)
{
	if (g_tex) SDL_DestroyTexture(g_tex);
	if (g_small) SDL_DestroyTexture(g_small);
	free(g_px);
	g_tex = g_small = NULL;
	g_px = NULL;
	g_w = g_h = 0;
	g_drawn = 0;
}

bool clock_saver_step(unsigned now)
{
	return !g_drawn || now - g_drawn >= clockscene_frame_ms(&g_is);
}

/* "Tuesday, December 22", and before it AM or PM where the clock has twelve
 * hours, since the digits do not say */
static void day_words(const struct tm *tm, char *out, size_t n)
{
	static const str_id WDAY[7] = { S_ALBUM_WDAY_SUN, S_ALBUM_WDAY_MON, S_ALBUM_WDAY_TUE, S_ALBUM_WDAY_WED,
	                                S_ALBUM_WDAY_THU, S_ALBUM_WDAY_FRI, S_ALBUM_WDAY_SAT };
	char day[96], whole[192];

	snprintf(day, sizeof day, T(S_ALBUM_DAY), T((str_id)(S_CLOCK_MONTH_JAN + tm->tm_mon)), tm->tm_mday);
	snprintf(whole, sizeof whole, T(S_SAVER_CLOCK_DAY), T(WDAY[tm->tm_wday % 7]), day);
	if (g_clock24) snprintf(out, n, "%s", whole);
	else snprintf(out, n, "%s \xc2\xb7 %s", tm->tm_hour < 12 ? "AM" : "PM", whole);
}

void clock_saver_draw(app *a, unsigned now)
{
	SDL_Renderer *r = a->r;
	const float k = ds_focus_k();
	const int pw = (int)lroundf((float)ZYPEROS_SCREEN_W * k), ph = (int)lroundf((float)ZYPEROS_SCREEN_H * k);
	int px = (int)lroundf((float)ph / CLOCKSCENE_ROWS), w, h;

	if (px < 1) px = 1;
	/* A wall of a screen has larger cells, not more than the picture takes */
	while (pw / px + 1 > CLOCKSCENE_MOST || ph / px + 1 > CLOCKSCENE_MOST) px++;
	w = (pw + px - 1) / px;
	h = (ph + px - 1) / px;
	if (w != g_w || h != g_h) {
		clock_saver_end();
		g_px = malloc((size_t)w * (size_t)h * sizeof *g_px);
		g_tex = cells(r, w, h);
		g_w = w;
		g_h = h;
	}
	/* It begins a turn, so what he gets up to is seen from its start, and
	 * another one each time */
	if (!g_drawn) {
		g_from = now;
		g_turn = rg_random() % 4096;
	}
	now_is(&g_is, g_turn * CLOCKSCENE_TURN_MS + (now - g_from));
	SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
	SDL_RenderClear(r);
	if (g_px && g_tex) {
		clockscene_draw(g_px, w, h, &g_is);
		SDL_UpdateTexture(g_tex, NULL, g_px, w * (int)sizeof *g_px);
		SDL_RenderCopyF(r, g_tex, NULL, &(SDL_FRect){ 0, 0, (float)(w * px) / k, (float)(h * px) / k });
	}
	{
		TTF_Font *f = ui_face_at(34, true);
		const uint32_t ink = clockscene_words_ink(&g_is.tm);
		const int y = (int)lroundf((float)(clockscene_words_row(h) * px) / k) + ui_font_line(UI_F_META) / 2;
		char words[256], fit[256];

		day_words(&g_is.tm, words, sizeof words);
		ui_fit_text(f, words, fit, sizeof fit, ZYPEROS_SCREEN_W - 2 * DS_ALBUM_SIDE);
		/* Light words have their shade a cell down, as the digits do */
		if ((ink & 255) > 127) ui_text(r, f, fit, ZYPEROS_SCREEN_W / 2, ui_cap_y(f, y) + (int)lroundf((float)px / k / 2), 0, (SDL_Color){ 8, 10, 22, 150 });
		ui_text(r, f, fit, ZYPEROS_SCREEN_W / 2, ui_cap_y(f, y), 0, (SDL_Color){ (Uint8)(ink >> 16), (Uint8)(ink >> 8), (Uint8)ink, 255 });
	}
	g_drawn = now ? now : 1;
}

void clock_saver_small(SDL_Renderer *r, const SDL_Rect *in, unsigned now)
{
	/* The place whole, the width the small screen's shape asks for */
	static uint32_t *px;
	static int w;
	static unsigned at;
	static clockscene_now is;
	const int h = CLOCKSCENE_ROWS, want = in->h > 0 ? in->w * h / in->h : h;

	if (want < 60 || want > CLOCKSCENE_MOST) return;
	if (w != want || !g_small) {
		if (g_small) SDL_DestroyTexture(g_small);
		free(px);
		w = want;
		px = malloc((size_t)w * (size_t)h * sizeof *px);
		g_small = cells(r, w, h);
		if (g_small) SDL_SetTextureScaleMode(g_small, SDL_ScaleModeLinear);
		at = 0;
	}
	if (!px || !g_small) return;
	if (!at || now - at >= clockscene_frame_ms(&is)) {
		now_is(&is, now);
		clockscene_draw(px, w, h, &is);
		SDL_UpdateTexture(g_small, NULL, px, w * (int)sizeof *px);
		at = now ? now : 1;
	}
	SDL_RenderCopy(r, g_small, NULL, in);
}
