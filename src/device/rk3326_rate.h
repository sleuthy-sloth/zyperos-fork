/* SPDX-License-Identifier: GPL-3.0-only */
/* The PSP games the RK3326 cannot keep at 60, by a part of their names: they
 * start at an even 30 on Frame Rate's Auto (src/gamerate.h). God of War's
 * first fight ran at 0.75x to 0.80x of its speed at up to 60 on the GKD
 * Pixel 2 and at 0.65x on the R36S, and at 1.00x and 0.98x at 30
 * (2026-12-24). */
#ifndef ZYPEROS_RK3326_RATE_H
#define ZYPEROS_RK3326_RATE_H

#define RK3326_RATE30 "god of war"

#endif
