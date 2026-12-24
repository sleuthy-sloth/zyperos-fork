/* SPDX-License-Identifier: GPL-3.0-only */
/* source.h on a handheld with a DRM display: the panel, by the GPU or else by
 * the CPU. The sound is tap.c's. */
#include "cpuread.h"
#include "gpu.h"
#include "panel.h"
#include "source.h"

#include <stdio.h>

static enum { UNKNOWN, GPU, CPU } g_by;
static bool g_cpu;                    /* --cpu */
static bool g_made;                   /* the GPU's picture is out */

static void choose(void)
{
	if (g_by != UNKNOWN) return;
	g_by = !g_cpu && gpu_open() ? GPU : CPU;
	if (g_by == CPU) gpu_close();
}

/* The picture's size for the panel's: upright, and even as an encoder has it */
static bool whole(const panel_fb *f, bool half, cap_slot *is, bool *turn)
{
	*turn = f->h > f->w;
	is->w = (*turn ? f->h : f->w) / (half ? 2 : 1) & ~1u;
	is->h = (*turn ? f->w : f->h) / (half ? 2 : 1) & ~1u;
	is->fmt = g_by == GPU ? CAP_NV12 : CAP_XRGB8888;
	/* Every such panel's pixels are square */
	is->aspect = is->h ? (uint32_t)(((uint64_t)is->w << 16) / is->h) : 0;
	return cap_bytes(is) != 0;
}

bool source_is(bool half, cap_slot *is)
{
	const panel_fb *f = panel_shows();
	bool turn;

	choose();
	return f && whole(f, half, is, &turn);
}

const uint8_t *source_look(bool half, cap_slot *is, double *waited)
{
	const panel_fb *f = panel_shows();
	const uint8_t *px;
	bool turn;

	choose();
	*waited = 0;
	if (!f || !whole(f, half, is, &turn)) return NULL;
	if (g_by == GPU) {
		if ((px = gpu_make(f, is->w, is->h, turn, waited))) {
			g_made = true;
			return px;
		}
		fprintf(stderr, "zycap: the CPU reads the panel from here\n");
		gpu_close();
		g_by = CPU;
		if (!whole(f, half, is, &turn)) return NULL;
	}
	return cpuread_make(f, is->w, is->h, turn, half);
}

void source_done(void)
{
	if (g_made) gpu_done();
	g_made = false;
}

void source_close(void)
{
	gpu_close();
	cpuread_close();
	panel_close();
	g_by = UNKNOWN;
}

bool source_arg(const char *arg)
{
	if (strcmp(arg, "--cpu")) return false;
	return g_cpu = true;
}

const char *source_name(void)
{
	choose();
	return g_by == GPU ? "by the GPU" : "by the CPU";
}
