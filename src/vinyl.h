/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_VINYL_H
#define ZYPEROS_VINYL_H

/* MP4's Vinyl look measured (DESIGN.md 11.64): a 12-inch record, 302 mm
 * across, at 33 1/3 turns a minute on its platter, pressed in its cover's
 * main color (my pick, 2026-11-19), darkened so its grooves read, the cover
 * as its label; the tonearm's needle on the song's place in the album. A
 * drawing in units of a record 424 across (1.404 units a millimetre), each
 * part's millimetres beside it. src/pixvinyl.h draws it, in pixel art. */


/* The record and its platter: a 12-inch record, 151 mm a side of its
 * spindle, on a platter's rim of 8.5 mm round it */
#define VIN_R         212.0f
#define VIN_PLATTER_R 224.0f
/* The grooves, 146 to 60 mm out, the lead-in outside them and the
 * lead-out inside; the label 100 mm across; the spindle 7.2 */
#define VIN_GROOVE_OUT 205.0f
#define VIN_GROOVE_IN  84.0f
#define VIN_LABEL_R    70.0f
#define VIN_HOLE_R     5.0f
/* The tonearm: its pivot 215 mm from the spindle, up and right of it at
 * 40 degrees, its needle 230 mm from the pivot (a Technics' geometry) */
#define VIN_PIVOT_D    302.0f
#define VIN_PIVOT_A    (-40.0f)
#define VIN_ARM_L      323.0f
/* The needle's radius for song `place` of `n`, `f` into it: the grooves
 * shared out evenly, the first song's start at their outer edge */
float vin_groove_r(int place, int n, float f);

/* The tonearm's angle (degrees, SDL's clockwise) that puts its needle at
 * radius `r` from the spindle */
float vin_arm_angle(float r);

#endif
