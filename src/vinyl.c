/* SPDX-License-Identifier: GPL-3.0-only */
/* The record's grooves and the tonearm's geometry: see vinyl.h. Its
 * drawing is src/pixvinyl.c's. */
#include "vinyl.h"

#include "mp4look.h"

float vin_groove_r(int place, int n, float f)
{
	return mp4l_groove_r(place, n, f, VIN_GROOVE_OUT, VIN_GROOVE_IN);
}

float vin_arm_angle(float r)
{
	return mp4l_arm_angle(r, VIN_PIVOT_D, VIN_PIVOT_A, VIN_ARM_L);
}
