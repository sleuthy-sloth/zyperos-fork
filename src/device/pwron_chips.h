/* SPDX-License-Identifier: GPL-3.0-only */
/* The power chips that keep POWER's time to turn a handheld on (src/pwron.h),
 * for the profiles that name one (.pwron): in a header and static, so a
 * program that links a profile links nothing more for it. */
#ifndef ZYPEROS_PWRON_CHIPS_H
#define ZYPEROS_PWRON_CHIPS_H

#include "../pwron.h"

/* RK817, and the RK809 the same: PMIC_PWRON_KEY 0xF7, bit 7 PWRON_ON_TIME,
 * 0 is 500 ms and 1 is 100 ms (RK817 datasheet Rev 2.1). The Pixel 2's, the
 * R36S's and its family's, the G350's. */
__attribute__((unused))
static const pwron_chip PWRON_RK817 = {
	.names = "rk817 rk809", .addr = 0x20, .reg = 0xf7, .mask = 0x80, .n = 2,
	.times = { { 100, 0x80 }, { 500, 0x00 } },
};

/* AXP717, which Allwinner's kernels call AXP2202: 0x26, bits 1:0 ONLEVEL,
 * 128 ms, 512 ms, 1 s, 2 s (AXP717 datasheet V1.2, 6.15.2.25). The Brick's,
 * the Smart Pro's, the Smart Pro S's and the RG35XX SP's. */
__attribute__((unused))
static const pwron_chip PWRON_AXP717 = {
	.names = "axp717 axp2202", .addr = 0x34, .reg = 0x26, .mask = 0x03, .n = 4,
	.times = { { 128, 0x00 }, { 512, 0x01 }, { 1000, 0x02 }, { 2000, 0x03 } },
};

#endif
