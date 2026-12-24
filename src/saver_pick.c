/* SPDX-License-Identifier: GPL-3.0-only */
/* Screensaver Shows' pictures. See src/saver_pick.h. */
#include "saver_pick.h"

#include "app.h"
#include "clock_saver.h"
#include "ds/preview.h"
#include "panel.h"

#include <stdio.h>

static SDL_Texture *t[SAVER_SHOWS];
static bool asked[SAVER_SHOWS];

void saver_pick_free(void)
{
	for (int k = 0; k < SAVER_SHOWS; k++) {
		if (t[k]) SDL_DestroyTexture(t[k]);
		t[k] = NULL;
		asked[k] = false;
	}
	clock_saver_small_free();
}

void saver_pick_draw(SDL_Renderer *r, int k, const SDL_Rect *screen)
{
	static int tw[SAVER_SHOWS], th[SAVER_SHOWS];
	static const char *const ART[SAVER_SHOWS] = { [SAVER_SHOWS_GAMES] = "MP4", [SAVER_SHOWS_ALBUM] = "SCREENSHOTS" };
	const SDL_Rect in = ds_preview_screen_begin(r, screen);

	if (k == SAVER_SHOWS_CLOCK) {
		/* A shot is one moment: the host's time would change it each time */
		if (shot_st.shot && !g_shot_clock) g_shot_clock = "10:08";
		clock_saver_small(r, &in, plat_now_ms());
	} else if (k >= 0 && k < SAVER_SHOWS) {
		char path[LIB_PATH * 2];
		int side = in.h * 3 / 4;

		/* Once: a card without the picture is not asked again every frame */
		if (!asked[k]) {
			asked[k] = true;
			snprintf(path, sizeof path, "%s/system-icons/%s-still.png", P_ROOT, ART[k]);
			t[k] = load_image(r, path, &tw[k], &th[k], NULL);
		}
		SDL_SetRenderDrawColor(r, 17, 19, 16, 255);
		SDL_RenderFillRect(r, &in);
		if (t[k]) SDL_RenderCopy(r, t[k], NULL, &(SDL_Rect){ in.x + (in.w - side) / 2, in.y + (in.h - side) / 2, side, side });
	}
	ds_preview_screen_end(r, screen);
}
