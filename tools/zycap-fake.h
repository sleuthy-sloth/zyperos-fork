/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYCAP_FAKE_H
#define ZYCAP_FAKE_H

/* What tools/zycap-fake.c shows and plays, for the checks that look for it */
#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#define FAKE_W 320
#define FAKE_H 240
#define FAKE_MARK(i) ((uint8_t)(0x31 + (i) * 37))      /* the picture's first 64 bytes */

static inline bool fake_flash(double t) { return t >= 1 && t - floor(t) < 0.1; }

static inline int16_t fake_tone(int64_t i)
{
	const double t = (double)i / 48000;

	return (int16_t)((fake_flash(t) ? 12000 : 600) * sin(2 * 3.14159265358979 * 440 * t));
}

#endif
