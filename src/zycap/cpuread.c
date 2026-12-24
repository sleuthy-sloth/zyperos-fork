/* SPDX-License-Identifier: GPL-3.0-only */
/* See cpuread.h. */
#include "cpuread.h"

#include <linux/dma-buf.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>

#define FMT_AR24 0x34325241u
#define FMT_XR24 0x34325258u
#define FMT_RG16 0x36314752u
#define SIDE     4096u

static struct { unsigned made; void *map; size_t len; } g_from[PANEL_KEEP];
static uint32_t *g_px, *g_up;
static size_t    g_n;

static void from_gone(int i)
{
	if (g_from[i].made) munmap(g_from[i].map, g_from[i].len);
	memset(&g_from[i], 0, sizeof g_from[i]);
}

static const uint8_t *mapped(const panel_fb *f)
{
	int at = -1;
	void *m;

	for (int i = 0; i < PANEL_KEEP; i++) {
		if (g_from[i].made && g_from[i].made != panel_kept(i)->made) from_gone(i);
		if (panel_kept(i) == f) at = i;
	}
	if (at < 0) return NULL;
	if (!g_from[at].made) {
		const size_t len = (size_t)f->off + (size_t)f->pitch * f->h;

		m = mmap(NULL, len, PROT_READ, MAP_SHARED | MAP_POPULATE, f->buf, 0);
		if (m == MAP_FAILED) return NULL;
		g_from[at].made = f->made;
		g_from[at].map = m;
		g_from[at].len = len;
	}
	return (const uint8_t *)g_from[at].map + f->off;
}

static void sync_read(int buf, bool end)
{
	struct dma_buf_sync s = { DMA_BUF_SYNC_READ | (end ? DMA_BUF_SYNC_END : DMA_BUF_SYNC_START) };

	ioctl(buf, DMA_BUF_IOCTL_SYNC, &s);
}

/* A row into memory the CPU caches: the panel's own is slow to read, so each
 * of its bytes is read once */
static void row(const panel_fb *f, const uint8_t *px, uint32_t y, uint32_t *to)
{
	const uint8_t *s = px + (size_t)y * f->pitch;

	if (f->fmt != FMT_RG16) {
		memcpy(to, s, (size_t)f->w * 4);
		return;
	}
	for (uint32_t x = 0; x < f->w; x++) {
		uint16_t v;

		memcpy(&v, s + 2 * x, 2);
		to[x] = ((v >> 11) * 255u / 31) << 16 | ((v >> 5 & 63) * 255u / 63) << 8 | (v & 31) * 255u / 31;
	}
}

/* A panel on its side back upright: (x, y) of the picture is (y, W - 1 - x)
 * of the panel, in blocks the cache holds */
static void upright(const uint32_t *in, uint32_t pw, uint32_t ph, uint32_t *out)
{
	for (uint32_t by = 0; by < ph; by += 16)
		for (uint32_t bx = 0; bx < pw; bx += 16)
			for (uint32_t y = by; y < by + 16 && y < ph; y++)
				for (uint32_t x = bx; x < bx + 16 && x < pw; x++) out[(size_t)x * ph + (ph - 1 - y)] = in[(size_t)y * pw + x];
}

const uint8_t *cpuread_make(const panel_fb *f, uint32_t w, uint32_t h, bool turn, bool half)
{
	const size_t n = (size_t)w * h;
	const uint32_t pw = turn ? h : w, ph = turn ? w : h;     /* the picture as the panel has it */
	const uint8_t *px;
	uint32_t a[SIDE], b[SIDE];

	if (f->mod || f->w > SIDE || (f->fmt != FMT_AR24 && f->fmt != FMT_XR24 && f->fmt != FMT_RG16)) return NULL;
	if (n > g_n) {
		free(g_px);
		free(g_up);
		g_px = malloc(n * 4);
		g_up = malloc(n * 4);
		g_n = g_px && g_up ? n : 0;
		if (!g_n) return NULL;
	}
	if (!(px = mapped(f))) return NULL;
	sync_read(f->buf, false);
	for (uint32_t y = 0; y < ph; y++) {
		uint32_t *o = g_px + (size_t)y * pw;

		row(f, px, half ? 2 * y : y, a);
		if (!half) {
			memcpy(o, a, (size_t)pw * 4);
			continue;
		}
		row(f, px, 2 * y + 1, b);
		for (uint32_t x = 0; x < pw; x++) {
			const uint32_t p = a[2 * x], q = a[2 * x + 1], r = b[2 * x], s = b[2 * x + 1];
			const uint32_t rb = (p & 0xff00ff) + (q & 0xff00ff) + (r & 0xff00ff) + (s & 0xff00ff) + 0x20002;
			const uint32_t g = (p & 0xff00) + (q & 0xff00) + (r & 0xff00) + (s & 0xff00) + 0x200;

			o[x] = (rb >> 2 & 0xff00ff) | (g >> 2 & 0xff00);
		}
	}
	sync_read(f->buf, true);
	if (!turn) return (const uint8_t *)g_px;
	upright(g_px, pw, ph, g_up);
	return (const uint8_t *)g_up;
}

void cpuread_close(void)
{
	for (int i = 0; i < PANEL_KEEP; i++) from_gone(i);
	free(g_px);
	free(g_up);
	g_px = g_up = NULL;
	g_n = 0;
}
