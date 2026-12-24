/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYCAP_CPUREAD_H
#define ZYCAP_CPUREAD_H

/* The panel's framebuffer read by the CPU: XRGB8888, upright. For a handheld
 * whose GPU cannot (gpu.h), at three to four times its cost. */
#include "panel.h"

const uint8_t *cpuread_make(const panel_fb *f, uint32_t w, uint32_t h, bool turn, bool half);
void           cpuread_close(void);

#endif
