/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYCAP_GPU_H
#define ZYCAP_GPU_H

/* The panel's framebuffer made into the picture an encoder takes, by the GPU:
 * NV12, upright, the whole size or half of each side. The CPU then only copies
 * a third of the panel's bytes, from memory it caches: 9 % of a core where its
 * own read took 25 to 36 (Pixel 2 and R36S, 640x480 at 30, 2026-12-23), and a
 * Super Nintendo game on an R36S lost 0.7 % of its frames in place of 7.8.
 *
 * Its context is the GPU's lowest in rank. */
#include "panel.h"

bool gpu_open(void);
void gpu_close(void);

/* The picture (w by h, both even), good until gpu_done; NULL where the GPU
 * could not. `turn`: the panel stands on its side. `ms`: the wait for it. */
const uint8_t *gpu_make(const panel_fb *f, uint32_t w, uint32_t h, bool turn, double *ms);
void           gpu_done(void);

#endif
