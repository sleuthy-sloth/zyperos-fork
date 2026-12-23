/* SPDX-License-Identifier: GPL-3.0-only */
/* The Search page's boxes, its window and its opening row (src/searchlist.h,
 * DESIGN.md 11.89).
 *
 *     make check-searchlist
 *
 * On every canvas a handheld has: the covers on the heading's left edge, the
 * rows' right ends on its right one, the details on the names' edge, every
 * box on the units of its grid, the list between the heading and the keys;
 * the cursor's row whole in sight wherever it goes; and the rows past the
 * two that trade places never moving while they do. */
#include <math.h>
#include <stdio.h>

#include "../src/searchlist.h"

static int failures;

#define CHECK(cond, ...)                                                      \
	do {                                                                      \
		if (!(cond)) {                                                        \
			printf("  FAIL: ");                                               \
			printf(__VA_ARGS__);                                              \
			printf("\n");                                                     \
			failures++;                                                       \
		}                                                                     \
	} while (0)

static void boxes(int w, int h, int rows)
{
	/* The heading's line and the keys' top on that canvas (games_frame) */
	const SDL_Rect sys = { DS_MARGIN, 132, w - 2 * DS_MARGIN, DS_LINE_META };
	const int keys = h - DS_FOOT_INSET - DS_HINT_GLYPH;
	const sl_boxes b = sl_boxes_for(sys, keys, w, h);
	const int right = sys.x + sys.w;

	printf("%d x %d: %d rows\n", w, h, b.rows);
	CHECK(b.rows == rows, "%d rows, not %d", b.rows, rows);
	CHECK(b.list.x == sys.x && b.list.w == sys.w, "the column is not the heading's");
	CHECK(b.list.h == b.rows * SL_ROW + SL_OPEN, "the list is %d tall", b.list.h);
	CHECK(b.list.y >= sys.y + sys.h && b.list.y + b.list.h <= keys, "the list runs into the heading or the keys");
	CHECK(b.art.x == 0 && b.art.w == SL_ART && b.art.h == SL_ART, "the cover is off the heading's edge");
	CHECK(b.art.y * 2 + b.art.h == SL_ROW, "the cover is not in the middle of its row");
	CHECK(b.name.y * 2 + b.name.h == SL_ROW, "the name is not in the middle of its row");
	CHECK(b.name.x + b.name.w == b.list.w, "the name's room does not end at the margin");
	CHECK(b.plate_x + b.plate_w - right == sys.x - b.plate_x, "the fill is not the same past both margins");
	for (int k = 0; k < 2; k++) {
		CHECK(b.fact[k].x == b.name.x, "details %d are off the name's edge", k);
		CHECK(b.fact[k].x + b.fact[k].w == b.list.w, "details %d do not end at the margin", k);
		CHECK(b.fact[k].y >= b.name.y + b.name.h && b.fact[k].y + b.fact[k].h <= SL_ROW + SL_OPEN,
		      "details %d are out of the open row", k);
	}
	CHECK(b.fact[1].y == b.fact[0].y + b.fact[0].h, "the details' lines are not one under the other");
	CHECK(SL_ROW + SL_OPEN - (b.fact[1].y + b.fact[1].h) == b.name.y, "the open row's air is not the same over and under");
}

static void window(void)
{
	const int rows = 5;

	for (int n = 1; n <= 12; n++) {
		int top = -1;

		for (int step = 0; step < 4 * n; step++) {
			/* down to the end, then up again */
			const int c = step < n ? step : step < 2 * n ? 2 * n - 1 - step : (step * 5) % n;

			top = sl_window(c, n, rows, top);
			CHECK(top >= 0 && (top == 0 || top + rows <= n), "%d games, on %d: the window is at %d", n, c, top);
			CHECK(c >= top && c < top + rows, "%d games: %d is out of the window at %d", n, c, top);
		}
	}
}

static void opening(void)
{
	/* The focus on its way from 2 to 3, the window still */
	for (float f = 2; f <= 3; f += .125f) {
		CHECK(fabsf(sl_row_open(2, f) + sl_row_open(3, f) - 1) < .001f, "at %.2f the two rows open to more than one", f);
		CHECK(fabsf(sl_row_y(1, 0, f) - SL_ROW) < .01f, "at %.2f the row over them moves", f);
		CHECK(fabsf(sl_row_y(4, 0, f) - (4 * SL_ROW + SL_OPEN)) < .01f, "at %.2f the row under them moves", f);
	}
	CHECK(sl_row_y(3, 0, 2) == 3 * SL_ROW + SL_OPEN && sl_row_y(3, 0, 3) == 3 * SL_ROW, "the row under the open one");
}

int main(void)
{
	boxes(1024, 768, 5);
	boxes(1624, 912, 6);
	boxes(1184, 888, 6);
	boxes(1024, 1024, 8);
	boxes(1056, 1056, 8);
	window();
	opening();
	printf(failures ? "%d failed\n" : "the Search page's boxes: ok\n", failures);
	return failures != 0;
}
