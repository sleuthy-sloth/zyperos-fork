/* SPDX-License-Identifier: GPL-3.0-only */
/* The sign on the display's cursor window (src/recplane.c) against a display
 * made here: what the kernel is asked, and what the window then reads. */
#include "../src/recplane.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* drm_mode.h's three, as the kernel reads them */
typedef struct { uint32_t flags, crtc; int32_t x, y; uint32_t w, h, handle; } cursor;
typedef struct { uint32_t h, w, bpp, flags, handle, pitch; uint64_t size; } dumb;
typedef struct { uint32_t handle, pad; uint64_t at; } mapped;

enum { BO = 1, MOVE = 2, MOST = 8 };

static int fails;
static int refuse;                     /* the cursor's errno, 0 to take it */
static int asked, gone;                /* cursor ioctls; buffers let go of */
static cursor last;
static uint32_t *mem[MOST];
static size_t len[MOST];
static int made;
static bool room = true;

static void ck(bool ok, const char *what)
{
	if (ok) return;
	fprintf(stderr, "recplane-check: FAIL %s\n", what);
	fails++;
}

static int fake_ioctl(int fd, unsigned long req, void *arg)
{
	(void)fd;
	switch (req & 0xff) {
	case 0xB2: {
		dumb *d = arg;

		if (!room || made == MOST - 1) { errno = ENOMEM; return -1; }
		d->handle = (uint32_t)++made;
		/* Rows wider than were asked for, as a driver may make them */
		d->pitch = (d->w * 4 + 255) / 256 * 256;
		d->size = (uint64_t)d->pitch * d->h;
		len[made] = (size_t)d->size;
		mem[made] = malloc(len[made]);
		memset(mem[made], 0x5a, len[made]);
		return 0;
	}
	case 0xB3: ((mapped *)arg)->at = ((mapped *)arg)->handle; return 0;
	case 0xB4: gone++; return 0;
	case 0xA3:
		asked++;
		if (refuse) { errno = refuse; return -1; }
		last = *(cursor *)arg;
		return 0;
	}
	errno = EINVAL;
	return -1;
}

static void *fake_map(int fd, size_t n, uint64_t at)
{
	(void)fd;
	return at && at < MOST && n == len[at] ? mem[at] : NULL;
}

static void fake_unmap(void *p, size_t n) { (void)p; (void)n; }

static const recplane_sys FAKE = { fake_ioctl, fake_map, fake_unmap };

/* What the window reads at (x, y) of the panel: rows of exactly its width */
static uint32_t window(int x, int y)
{
	const int i = x - last.x, j = y - last.y;

	if (i < 0 || j < 0 || i >= (int)last.w || j >= (int)last.h) return 0;
	return mem[last.handle][(size_t)j * last.w + (size_t)i];
}

int main(void)
{
	enum { W = 101, H = 30, X = 500, Y = 14 };
	static uint32_t px[W * H];
	const recplane_panel up = { 3, 40, 480, 640 }, wide = { 3, 40, 640, 480 };
	uint32_t was;
	int n;

	recplane_os = &FAKE;
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++) px[y * W + x] = 0xff000000u | (uint32_t)(x << 8 | y);
	px[0] = 0x80ff4000;            /* half there */
	px[1] = 0x00ffffff;            /* and not there at all */

	ck(recplane_show(&up, px, W, H, X, Y), "it goes up on a panel held on its side");
	ck(last.flags == (BO | MOVE) && last.crtc == 40, "its picture and its place in one");
	ck(last.w % 16 == 0 && last.w >= H && last.h == W, "turned, in rows the window can read");
	for (int y = 0; y < H; y++)
		for (int x = 2; x < W; x++)
			if (window(Y + y, 640 - 1 - (X + x)) != px[y * W + x]) {
				ck(false, "each of its points where the frame has it, turned");
				y = H;
				break;
			}
	ck(window(Y, 639 - X) == 0x80802000, "its colors multiplied by their alpha");
	ck(window(Y, 639 - X - 1) == 0, "and none where it is clear");
	ck(window(Y + H, 639 - X - 5) == 0, "nothing in the columns that fill the row");

	was = last.handle;
	ck(recplane_show(&up, px, W - 40, H, X + 40, Y) && last.handle != was, "the next is not painted into the one that shows");
	ck(last.h == W - 40 && last.y == 640 - (X + W), "and its right edge stays");
	ck(made == 2, "two buffers, however many are shown");

	ck(recplane_show(&wide, px, W, H, X, Y) && last.x == X && last.y == Y && window(X + 7, Y + 3) == px[3 * W + 7],
	   "as it is on a panel that is not turned");

	recplane_hide(&up);
	ck(last.flags == BO && !last.handle && !last.w, "taken down: no picture on the window");
	recplane_forget();
	ck(gone == 2, "both buffers let go of");
	recplane_hide(&up);
	ck(!last.handle, "asked again with nothing up: another's sign goes");

	n = asked;
	ck(!recplane_show(&up, px, RECPLANE_W + 1, H, 0, 0) && !recplane_show(&up, px, W, RECPLANE_H + 1, 0, 0) &&
	   !recplane_show(&(recplane_panel){ -1, 40, 480, 640 }, px, W, H, X, Y) && asked == n, "too large, or no display: not asked for");
	room = false;
	ck(!recplane_show(&up, px, W, H, X, Y) && asked == n, "no memory for it: not up");
	room = true;

	/* Another has the display: asked again, however often */
	refuse = EACCES;
	for (int i = 0; i < 20; i++) ck(!recplane_show(&up, px, W, H, X, Y), "refused");
	refuse = 0;
	ck(recplane_show(&up, px, W, H, X, Y), "up as soon as the display is ours");
	/* One it did not take now and then is only that one */
	for (int i = 0; i < 20; i++) {
		refuse = i % 4 ? EINVAL : 0;
		recplane_show(&up, px, W, H, X, Y);
	}
	refuse = 0;
	ck(recplane_show(&up, px, W, H, X, Y), "still asked after some it did not take");
	refuse = ENXIO;
	recplane_show(&up, px, W, H, X, Y);
	refuse = 0;
	n = asked;
	ck(!recplane_show(&up, px, W, H, X, Y) && asked == n, "no such window on this display: not asked again");

	recplane_forget();
	for (int i = 1; i <= made; i++) free(mem[i]);
	if (!fails) printf("ok: the sign on the display's own window, turned, premultiplied, and down again\n");
	return fails != 0;
}
