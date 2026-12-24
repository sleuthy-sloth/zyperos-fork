/* SPDX-License-Identifier: GPL-3.0-only OR MPL-2.0 */
/* Vendored from ZyperOS src/recplane.c, which is where it is changed. Copy it
 * back here whole, below this note, when it changes there: make check fails
 * while the two differ (tools/check-copies.py). */
/* See recplane.h. */
#include "recplane.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/types.h>

/* Linux's _IOWR('d', nr, type), written out: a Mac's macros pack them
 * differently. The structures are the kernel's drm_mode.h, field for field. */
#define RP_IOWR(nr, size) ((unsigned long)(3u << 30 | (unsigned)(size) << 16 | 'd' << 8 | (nr)))

struct rp_cursor {                     /* DRM_IOCTL_MODE_CURSOR */
	uint32_t flags, crtc_id;
	int32_t  x, y;
	uint32_t width, height, handle;
};
struct rp_create_dumb {                /* DRM_IOCTL_MODE_CREATE_DUMB */
	uint32_t height, width, bpp, flags, handle, pitch;
	uint64_t size;
};
struct rp_map_dumb {                   /* DRM_IOCTL_MODE_MAP_DUMB */
	uint32_t handle, pad;
	uint64_t offset;
};
_Static_assert(sizeof(struct rp_cursor) == 28, "drm_mode_cursor");
_Static_assert(sizeof(struct rp_create_dumb) == 32, "drm_mode_create_dumb");
_Static_assert(sizeof(struct rp_map_dumb) == 16, "drm_mode_map_dumb");

#define RP_CURSOR       RP_IOWR(0xA3, sizeof(struct rp_cursor))
#define RP_CREATE_DUMB  RP_IOWR(0xB2, sizeof(struct rp_create_dumb))
#define RP_MAP_DUMB     RP_IOWR(0xB3, sizeof(struct rp_map_dumb))
#define RP_DESTROY_DUMB RP_IOWR(0xB4, sizeof(uint32_t))
#define RP_CURSOR_BO    1u
#define RP_CURSOR_MOVE  2u

static int sys_ioctl(int fd, unsigned long request, void *arg) { return ioctl(fd, request, arg); }

static void *sys_map(int fd, size_t len, uint64_t at)
{
	void *p = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, (off_t)at);

	return p == MAP_FAILED ? NULL : p;
}

static void sys_unmap(void *p, size_t len) { munmap(p, len); }

static const recplane_sys SYS = { sys_ioctl, sys_map, sys_unmap };
const recplane_sys *recplane_os = &SYS;

/* Two, so the one on the panel is never written to */
static struct {
	int       fd;
	uint32_t  handle[2];
	uint32_t *map[2];
	size_t    size[2];
	int       cur;
	bool      made;
} B = { .fd = -1 };
static bool g_none;                    /* this display has no cursor window */
static int  g_refused;                 /* ...or one that took none of this many in a row */
#define REFUSED_MOST 8

void recplane_forget(void)
{
	for (int i = 0; i < 2; i++) {
		if (B.map[i]) recplane_os->unmap(B.map[i], B.size[i]);
		if (B.handle[i]) recplane_os->ioctl(B.fd, RP_DESTROY_DUMB, &B.handle[i]);
	}
	memset(&B, 0, sizeof B);
	B.fd = -1;
}

static bool buffers(int fd)
{
	if (B.made && B.fd == fd) return true;
	recplane_forget();
	B.fd = fd;
	for (int i = 0; i < 2; i++) {
		struct rp_create_dumb c = { .width = RECPLANE_H, .height = RECPLANE_W, .bpp = 32 };
		struct rp_map_dumb m = { 0 };

		if (recplane_os->ioctl(fd, RP_CREATE_DUMB, &c) < 0) break;
		B.handle[i] = m.handle = c.handle;
		B.size[i] = (size_t)c.size;
		if (c.size < (uint64_t)RECPLANE_W * RECPLANE_H * 4 || recplane_os->ioctl(fd, RP_MAP_DUMB, &m) < 0 ||
		    !(B.map[i] = recplane_os->map(fd, B.size[i], m.offset)))
			break;
	}
	B.made = B.map[0] && B.map[1];
	if (!B.made) recplane_forget();
	return B.made;
}

/* The window takes its colors multiplied by their alpha */
static uint32_t premul(uint32_t v)
{
	const uint32_t a = v >> 24;
	uint32_t out = a << 24;

	if (a == 255) return v;
	for (int c = 0; c < 24; c += 8) out |= (((v >> c & 255) * a + 127) / 255) << c;
	return out;
}

bool recplane_show(const recplane_panel *p, const uint32_t *px, int w, int h, int x, int y)
{
	const bool turned = p->ph > p->pw;
	const int bw = ((turned ? h : w) + 15) / 16 * 16, bh = turned ? w : h, next = B.cur ^ 1;
	struct rp_cursor c = { .flags = RP_CURSOR_BO | RP_CURSOR_MOVE, .crtc_id = p->crtc,
	                       .x = turned ? y : x, .y = turned ? p->ph - x - w : y,
	                       .width = (uint32_t)bw, .height = (uint32_t)bh };
	uint32_t *to;

	if (g_none || p->fd < 0 || w < 1 || h < 1 || w > RECPLANE_W || h > RECPLANE_H || !buffers(p->fd)) return false;
	/* The ioctl takes a width and no pitch: the window reads rows of exactly
	 * width * 4 bytes, whatever rows the buffer was made with, and 16 pixels
	 * are the 64 bytes this display wants a row to be a multiple of */
	to = B.map[next];
	memset(to, 0, (size_t)bw * (size_t)bh * 4);
	for (int j = 0; j < h; j++)
		for (int i = 0; i < w; i++) {
			const uint32_t v = premul(px[(size_t)j * (size_t)w + (size_t)i]);

			if (turned) to[(size_t)(w - 1 - i) * (size_t)bw + (size_t)j] = v;
			else        to[(size_t)j * (size_t)bw + (size_t)i] = v;
		}
	c.handle = B.handle[next];
	if (recplane_os->ioctl(p->fd, RP_CURSOR, &c) < 0) {
		if (errno == ENXIO || (errno == EINVAL && ++g_refused >= REFUSED_MOST)) {
			fprintf(stderr, "recplane: no cursor window for the recording's pill (%s)\n", strerror(errno));
			g_none = true;
		}
		return false;
	}
	B.cur = next;
	g_refused = 0;
	return true;
}

void recplane_hide(const recplane_panel *p)
{
	struct rp_cursor c = { .flags = RP_CURSOR_BO, .crtc_id = p->crtc };

	if (p->fd >= 0 && p->crtc) recplane_os->ioctl(p->fd, RP_CURSOR, &c);
}
