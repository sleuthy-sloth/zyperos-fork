/* SPDX-License-Identifier: GPL-3.0-only */
/* The recording pill (src/recpill.h), at the scales it is drawn at. */
#include "../src/recpill.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;

static void ck(bool ok, const char *name, float scale)
{
	if (ok) return;
	printf("FAIL at %.3f: %s\n", scale, name);
	fails++;
}

static uint32_t px[1024 * 128];
static uint8_t words[RECPILL_WORDS_W * RECPILL_WORDS_H * 4];

static recpill_look at(uint32_t ms) { recpill_look l; recpill_at(ms, &l); return l; }

int main(void)
{
	static const float SCALE[] = { 0.625f, 0.789f, 1.0f };
	const int ww = 330, wh = 40;

	ck(at(0).secs == 0 && at(999).secs == 0 && at(1000).secs == 1 && at(299999).secs == 299, "the time", 1);
	{
		/* An hour takes its own digit and a colon more, and holds as still */
		const recpill_look m = { .secs = 3599 }, h = { .secs = 3600 }, l = { .secs = 13 * 3600 + 1799 };
		int wm, wh1, wl, hh;

		recpill_size(1, &m, 0, &wm, &hh);
		recpill_size(1, &h, 0, &wh1, &hh);
		recpill_size(1, &l, 0, &wl, &hh);
		ck(wm < wh1 && wh1 < wl, "an hour, and ten of them, have their room", 1);
	}
	ck(at(0).lit && at(499).lit && !at(500).lit && at(1000).lit, "the dot, lit for half of each second", 1);
	ck(at(0).open == 1 && at(DS_MS_HOLD_REC_WORDS).open == 1 && at(DS_MS_HOLD_REC_WORDS + DS_MS_QUICK).open == 0, "the words, and then none", 1);
	for (uint32_t ms = DS_MS_HOLD_REC_WORDS; ms < DS_MS_HOLD_REC_WORDS + DS_MS_QUICK; ms += 10)
		ck(at(ms + 10).open <= at(ms).open, "the words only close", 1);
	{
		/* The second words: closed before, up from their first moment, whole as
		 * long as the first, and closed after; and the wait ends at each change */
		const uint32_t from = DS_MS_HOLD_REC_WORDS + DS_MS_QUICK + 80, end = from + DS_MS_HOLD_REC_WORDS + 2 * DS_MS_QUICK;
		float was = -1;

		for (uint32_t ms = 0; ms < end + 2000; ms++) {
			recpill_look l = at(ms), next = at(ms + 1);
			const int wait = recpill_words_wait(ms, from);

			recpill_again(ms, from, &l);
			recpill_again(ms + 1, from, &next);
			if (ms < from) ck(l.open == at(ms).open, "the first words are as they were", 1);
			/* The curve comes to nothing a few ms before its end */
			else if (ms < end - 10) ck(l.open > 0, "the second are up from their first moment", 1);
			else if (ms >= end) ck(l.open == 0, "and close", 1);
			if (ms >= from + DS_MS_QUICK && ms <= end - DS_MS_QUICK) ck(l.open == 1, "whole as long as the first", 1);
			ck(ms != from + 20 || l.open > was, "they open", 1);
			ck(wait == 0 || next.open == l.open || wait == 1, "no change while it waits", 1);
			ck(wait >= 0 || ms >= end, "never only once they are over", 1);
			was = l.open;
			l = at(ms);
			recpill_again(ms, 0, &l);
			ck(l.open == at(ms).open, "with no second words, as ever", 1);
		}
	}
	for (int i = 0; i < ww * wh; i++) memcpy(words + i * 4, (uint8_t[]){ 10, 250, 10, 255 }, 4);

	for (size_t k = 0; k < sizeof SCALE / sizeof *SCALE; k++) {
		const float s = SCALE[k];
		const int sw = (int)lroundf(1024 * s);
		int w0, h0, x0, y0, wmin = 0;

		for (uint32_t ms = 0; ms < 300000; ms += ms > 3000 && ms < 3400 ? 16 : 730) {
			const recpill_look l = at(ms);
			int w, h, x, y;
			long green = 0, solid = 0;

			recpill_size(s, &l, ww, &w, &h);
			recpill_place(s, w, sw, 0, false, &x, &y);
			if (!ms) { w0 = w; h0 = h; x0 = x; y0 = y; }
			ck(w > 0 && h == h0 && y == y0 && w <= w0, "one height, never wider than it opened", s);
			ck(x + w == x0 + w0, "its right edge stays", s);
			ck(x + w <= sw && x > 0 && (size_t)(w + 4) * (size_t)h <= sizeof px / sizeof *px, "on the screen", s);
			if (l.open == 0) {
				if (!wmin) wmin = w;
				ck(w == wmin, "closed, it holds one width", s);
			}
			for (size_t i = 0; i < sizeof px / sizeof *px; i++) px[i] = 0xdeadbeef;
			recpill_render(px, w, h, w + 4, s, &l, words, ww, wh, &DS_THEME[DS_DARK]);
			for (int r = 0; r < h; r++)
				for (int c = 0; c < w + 4; c++) {
					const uint32_t p = px[r * (w + 4) + c];

					if (c >= w) ck(p == 0xdeadbeef, "nothing past its width", s);
					else {
						solid += p >> 24 == 255;
						green += (p >> 24) > 200 && ((p >> 8) & 255) > 200 && ((p >> 16) & 255) < 60;
					}
				}
			ck(!(px[0] >> 24) && !(px[w - 1] >> 24), "round at its ends", s);
			ck(solid > (long)w * h * 7 / 10, "whole inside", s);
			if (l.open == 1) ck(labs(green - lroundf((float)ww * s) * lroundf((float)wh * s)) < (ww + wh) * 2, "the words are in it whole", s);
			if (l.open == 0) ck(!green, "and gone", s);
			/* Beside the low-battery disc: 69 units in, 39 to 69 down */
			recpill_place(s, w, sw, 0, true, &x, &y);
			ck((float)(x + w) <= (1024 - 69) * s, "clear of the low-battery disc", s);
			recpill_place(s, w, sw, 70, false, &x, &y);
			ck(y > 70, "under On-Screen Stats in its corner", s);
		}
	}
	/* The padlock is where the dot was, and the time where it was */
	for (size_t k = 0; k < sizeof SCALE / sizeof *SCALE; k++) {
		static uint32_t dot[1024 * 128];
		recpill_look l = at(20000);
		const float s = SCALE[k];
		int w, h, w2, h2, moved = 0, lock = 0;
		const int to = (int)((DS_REC_PILL_PAD + DS_REC_PILL_DOT + DS_REC_PILL_GAP) * s);

		recpill_size(s, &l, 0, &w, &h);
		recpill_render(dot, w, h, w, s, &l, NULL, 0, 0, &DS_THEME[DS_DARK]);
		l.hidden = true;
		recpill_size(s, &l, 0, &w2, &h2);
		recpill_render(px, w, h, w, s, &l, NULL, 0, 0, &DS_THEME[DS_DARK]);
		for (int y = 0; y < h; y++)
			for (int x = 0; x < w; x++) {
				const uint32_t p = px[y * w + x];

				if (x >= to) moved += p != dot[y * w + x];
				else lock += ((p >> 16) & 255) > 200 && ((p >> 8) & 255) > 200 && (p & 255) > 200;
			}
		ck(w == w2 && h == h2 && !moved, "a private screen moves nothing", s);
		ck((float)lock > 150 * s * s && (float)lock < 420 * s * s, "a padlock in the dot's place", s);
		ck(!at(20000).hidden, "and none by the clock alone", s);
	}
	if (!fails) printf("recpill: ok\n");
	return fails != 0;
}
