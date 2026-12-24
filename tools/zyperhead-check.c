/* SPDX-License-Identifier: GPL-3.0-only */
/* Zyper's pixel head in C (src/zyperhead.c) is design/tools/zyperdef.py's, cell for
 * cell: the definition's frames come in on stdin (python3 design/tools/zyperdef.py
 * cells), one a line, and each is made here in the same pose and size and
 * compared, its box and every cell. Then what the launcher leans on: the
 * rig's poses land on the cells as the lab's did, the grid's sizes are the
 * ones I picked, and a frame made twice is the same frame.
 *
 *   python3 design/tools/zyperdef.py cells | build-native/zyperhead-check
 */
#include "zyper.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;

#define CHECK(c, ...) do { if (!(c)) { fails++; fprintf(stderr, "zyperhead: " __VA_ARGS__); fputc('\n', stderr); } } while (0)

static zy_frame f, g;

static int definition(void)
{
	static char line[1 << 16];
	int frames = 0, bad = 0;

	while (fgets(line, sizeof line, stdin)) {
		int n, tilt, tongue, tdx, ears, asleep, squash, shut, pant, outline, i0, j0, w, h, used, x, y;
		const char *c;
		zy_look o;

		if (sscanf(line, "%d %d %d %d %d %d %d %d %d %d %d %d %d %d %n", &n, &tilt, &tongue, &tdx,
		           &ears, &asleep, &squash, &shut, &pant, &outline, &i0, &j0, &w, &h, &used) != 14) {
			CHECK(0, "a line of the definition's I cannot read: %.60s", line);
			continue;
		}
		frames++;
		memset(&o, 0, sizeof o);
		o.tilt = tilt; o.tongue = tongue; o.tdx = tdx; o.ears = ears; o.asleep = asleep;
		o.squash = squash; o.shut = shut; o.pant = pant; o.outline = outline;
		if (!zy_head(n, &o, &f)) {
			bad++;
			CHECK(0, "n %d tilt %d tongue %d/8: no frame made", n, tilt, tongue);
			continue;
		}
		if (f.i0 != i0 || f.j0 != j0 || f.w != w || f.h != h) {
			bad++;
			CHECK(bad > 5, "n %d tilt %d tongue %d/8: box %d,%d %dx%d, the definition's %d,%d %dx%d",
			      n, tilt, tongue, f.i0, f.j0, f.w, f.h, i0, j0, w, h);
			continue;
		}
		c = line + used;
		for (y = 0; y < h; y++, c++)
			for (x = 0; x < w; x++, c++)
				if (f.c[y][x] != *c - '0') {
					bad++;
					CHECK(bad > 5, "n %d tilt %d tongue %d/8 tdx %d ears %d asleep %d squash %d shut %d "
					      "pant %d outline %d: cell %d,%d is %d, the definition's %c",
					      n, tilt, tongue, tdx, ears, asleep, squash, shut, pant, outline, x, y,
					      f.c[y][x], *c);
					y = h;
					break;
				}
	}
	CHECK(frames >= 100, "only %d of the definition's frames came in", frames);
	CHECK(bad == 0, "%d of %d frames are not the definition's", bad, frames);
	return frames;
}

static int count(const zy_frame *a, int col)
{
	int x, y, k = 0;

	for (y = 0; y < a->h; y++)
		for (x = 0; x < a->w; x++) k += a->c[y][x] == col;
	return k;
}

static void launcher(void)
{
	zr_pose p = { 10.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
	zy_look o;
	int n, cpx;

	/* the grid: a cell of 2, 3 or 4 Pixel 2 pixels by size, the Brick's the
	 * nearest of its own */
	zy_grid(64.0f, 0.625f, &n, &cpx);
	CHECK(n == 20 && cpx == 2, "the menu's 64 units on the Pixel 2: n %d, a cell %d px", n, cpx);
	zy_grid(124.0f, 0.625f, &n, &cpx);
	CHECK(n == 26 && cpx == 3, "a page's 124 units on the Pixel 2: n %d, a cell %d px", n, cpx);
	zy_grid(230.0f, 0.625f, &n, &cpx);
	CHECK(n == 36 && cpx == 4, "low battery's 230 units on the Pixel 2: n %d, a cell %d px", n, cpx);
	zy_grid(230.0f, 1.0f, &n, &cpx);
	CHECK(n == 36 && cpx == 6, "low battery's 230 units on the Brick: n %d, a cell %d px", n, cpx);
	zy_grid(4.0f, 0.625f, &n, &cpx);
	CHECK(n == 10 && cpx == 2, "the smallest is 10 cells across: n %d", n);

	/* the rig's poses on the cells: rest, a blink past half, a pant past
	 * half a beat with the tongue out, a landing, the failure's 18 */
	o = zy_look_at(&p);
	CHECK(o.tilt == 10 && o.tongue == 8 && !o.shut && !o.pant && !o.squash && o.outline,
	      "at rest: tilt %d, tongue %d/8", o.tilt, o.tongue);
	p.blink = 0.6f; p.pant = 0.7f; p.squash = 0.95f; p.tilt = 17.1f; p.tongue = 0.56f;
	o = zy_look_at(&p);
	CHECK(o.shut && o.pant && o.squash && o.tilt == 18 && o.tongue == 4,
	      "mid move: shut %d pant %d squash %d tilt %d tongue %d/8", o.shut, o.pant, o.squash,
	      o.tilt, o.tongue);
	p.tongue = 0.4f;
	o = zy_look_at(&p);
	CHECK(!o.pant, "no pant with the tongue more in than out");

	/* the same frame made twice is the same, cell for cell */
	o = zy_rest();
	zy_head(36, &o, &f);
	zy_head(36, &o, &g);
	CHECK(f.w == g.w && f.h == g.h && !memcmp(f.c, g.c, sizeof f.c), "a frame made twice differs");

	/* the tongue in shuts the mouth: no open mouth to see, and no tongue */
	o.tongue = 0;
	zy_head(36, &o, &g);
	CHECK(count(&g, ZY_TONGUE) == 0 && count(&g, ZY_INK) < count(&f, ZY_INK),
	      "the tongue in: %d tongue cells, ink %d of rest's %d", count(&g, ZY_TONGUE),
	      count(&g, ZY_INK), count(&f, ZY_INK));
	/* a big eye has its light, and a blink has none */
	CHECK(count(&f, ZY_SHINE) == 2, "at rest, n 36: %d light cells in the eyes", count(&f, ZY_SHINE));
	o = zy_rest();
	o.shut = true;
	zy_head(36, &o, &g);
	CHECK(count(&g, ZY_SHINE) == 0, "eyes shut: %d light cells", count(&g, ZY_SHINE));
	/* the cell round him is round all of him: no cell of his at the box's edge */
	{
		int x, y, edge = 0;

		for (y = 0; y < f.h; y++)
			for (x = 0; x < f.w; x++)
				if ((x == 0 || y == 0 || x == f.w - 1 || y == f.h - 1) && f.c[y][x] &&
				    f.c[y][x] != ZY_OUT) edge++;
		CHECK(edge == 0, "%d of his cells at the box's edge, outside the cell round him", edge);
	}
	CHECK(!zy_head(200, &o, &g), "a head too big for ZY_MAX is made");
}

int main(void)
{
	int frames = definition();

	launcher();
	if (fails) {
		fprintf(stderr, "check-zyperhead: %d failed\n", fails);
		return 1;
	}
	printf("check-zyperhead: the pixel head in C is the definition's in %d frames, cell for cell; "
	       "the rig's poses and the grid's sizes are the ones picked\n", frames);
	return 0;
}
