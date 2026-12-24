/* SPDX-License-Identifier: GPL-3.0-only */
/* See panel.h. */
#include "panel.h"

#include <drm/drm.h>
#include <drm/drm_mode.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

#define P(x) ((uint64_t)(uintptr_t)(x))
/* A buffer not shown in this many looks is not a game's next one */
#define UNSEEN 90

static int      g_card = -1;
static panel_fb g_kept[PANEL_KEEP];
static unsigned g_made, g_looks;

static void let_go(panel_fb *f)
{
	if (f->made) close(f->buf);
	memset(f, 0, sizeof *f);
}

/* The kernel gave a handle for each buffer of a framebuffer, one for two
 * planes in the same */
static void handles_gone(int fd, const struct drm_mode_fb_cmd2 *b)
{
	for (int i = 0; i < 4; i++) {
		bool had = !b->handles[i];

		for (int k = 0; k < i; k++) had |= b->handles[k] == b->handles[i];
		if (!had) ioctl(fd, DRM_IOCTL_GEM_CLOSE, &(struct drm_gem_close){ .handle = b->handles[i] });
	}
}

/* The largest framebuffer a plane shows: what is above it is somebody's bar,
 * pointer or pill */
static uint32_t shown(int fd, struct drm_mode_fb_cmd2 *is)
{
	uint32_t ids[64], best = 0;
	struct drm_mode_get_plane_res r = { .plane_id_ptr = P(ids), .count_planes = 64 };
	uint64_t most = 0;

	if (ioctl(fd, DRM_IOCTL_MODE_GETPLANERESOURCES, &r) < 0) return 0;
	for (uint32_t i = 0; i < r.count_planes && i < 64; i++) {
		struct drm_mode_get_plane p = { .plane_id = ids[i] };
		struct drm_mode_fb_cmd2 b;

		if (ioctl(fd, DRM_IOCTL_MODE_GETPLANE, &p) < 0 || !p.crtc_id || !p.fb_id) continue;
		b = (struct drm_mode_fb_cmd2){ .fb_id = p.fb_id };
		if (ioctl(fd, DRM_IOCTL_MODE_GETFB2, &b) < 0) continue;
		if ((uint64_t)b.width * b.height > most) {
			if (best) handles_gone(fd, is);
			most = (uint64_t)b.width * b.height;
			best = p.fb_id;
			*is = b;
		} else handles_gone(fd, &b);
	}
	return best;
}

static bool card_open(void)
{
	for (int i = 0; i < 4 && g_card < 0; i++) {
		struct drm_set_client_cap all = { DRM_CLIENT_CAP_UNIVERSAL_PLANES, 1 };
		struct drm_mode_get_plane_res r = { 0 };
		char name[32];

		snprintf(name, sizeof name, "/dev/dri/card%d", i);
		if ((g_card = open(name, O_RDWR | O_CLOEXEC)) < 0) continue;
		ioctl(g_card, DRM_IOCTL_DROP_MASTER, 0);
		if (ioctl(g_card, DRM_IOCTL_SET_CLIENT_CAP, &all) < 0 ||
		    ioctl(g_card, DRM_IOCTL_MODE_GETPLANERESOURCES, &r) < 0 || !r.count_planes) {
			close(g_card);         /* a GPU with no display of its own */
			g_card = -1;
		}
	}
	return g_card >= 0;
}

const panel_fb *panel_shows(void)
{
	struct drm_mode_fb_cmd2 b = { 0 };
	struct drm_prime_handle h = { .flags = DRM_CLOEXEC };
	panel_fb *to = NULL;
	struct stat st;
	int r;

	if (g_card < 0 && !card_open()) return NULL;
	g_looks++;
	for (int i = 0; i < PANEL_KEEP; i++)
		if (g_kept[i].made && g_looks - g_kept[i].seen > UNSEEN) let_go(&g_kept[i]);
	if (!shown(g_card, &b)) return NULL;
	h.handle = b.handles[0];
	r = ioctl(g_card, DRM_IOCTL_PRIME_HANDLE_TO_FD, &h);
	handles_gone(g_card, &b);
	if (r < 0) return NULL;
	/* The buffer itself says which it is: a framebuffer's number is given
	 * again to another program's once its own is gone */
	if (fstat(h.fd, &st) != 0) st.st_ino = 0;
	for (int i = 0; i < PANEL_KEEP; i++) {
		panel_fb *f = &g_kept[i];

		if (f->made && st.st_ino && f->ino == st.st_ino && f->w == b.width && f->h == b.height &&
		    f->fmt == b.pixel_format && f->off == b.offsets[0] && f->pitch == b.pitches[0]) {
			close(h.fd);
			f->seen = g_looks;
			return f;
		}
		if (!to || (to->made && (!f->made || f->seen < to->seen))) to = f;
	}
	let_go(to);
	*to = (panel_fb){ ++g_made, h.fd, b.width, b.height, b.pixel_format, b.offsets[0], b.pitches[0],
	                  b.flags & DRM_MODE_FB_MODIFIERS ? b.modifier[0] : 0, st.st_ino, g_looks };
	return to;
}

const panel_fb *panel_kept(int i) { return &g_kept[i]; }

void panel_close(void)
{
	for (int i = 0; i < PANEL_KEEP; i++) let_go(&g_kept[i]);
	if (g_card >= 0) close(g_card);
	g_card = -1;
}
