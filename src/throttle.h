/* SPDX-License-Identifier: GPL-3.0-only */
/* MENU > System > Slow Down At (DESIGN.md 11.23): the temperature at which
 * the kernel starts to slow the chip down to cool it.
 *
 * On the RK3326 handhelds px30.dtsi gives soc-thermal and gpu-thermal three
 * trips each: 70 C, passive, with no cooling map, so nothing slows there;
 * 85 C, passive, the one their cooling maps hang on (the CPU's cpufreq on
 * soc-thermal, the GPU's devfreq on gpu-thermal), where step_wise starts to
 * take the CPU down a step at a time; and 115 C, critical, an orderly
 * power-off. At full load a genuine R36S passes 85 C in about two and a half
 * minutes, and from there the kernel holds its CPU at 1008 MHz about half of
 * the time, not 1296. The row lets a player trade heat for speed: the
 * second trip at the device tree's 85 C, or 90 or 95 C, still 20 C under
 * the critical trip, which is never touched. Until the player picks, it is
 * the profile's default: 90 C on the R36S, the tree's own on the others.
 *
 * The kernel takes the trip in its zones' trip_point_<n>_temp (writable by
 * root on these kernels) and forgets it at a power-off, so the launcher
 * gives it at every start and when the row changes (plat_throttle_set);
 * "Getting hot" moves with it (src/heat.h, heat_set_trip). Which trip,
 * the tree's degrees and the default are the profile's (src/device/profile.h's throttle);
 * a handheld whose tree slows its chip elsewhere has no row.
 *
 * Pure: no SDL, no files, so tools/heat-check.c holds it on a build machine
 * and portkeys reads the same choice from the device database. */
#ifndef ZYPEROS_THROTTLE_H
#define ZYPEROS_THROTTLE_H

/* The device database's key, the degrees as a number ("90"); none saved is
 * the profile's default */
#define THROTTLE_KEY "throttle"

/* The row's choices: the tree's own trip, then THROTTLE_STEP_C over it each */
#define THROTTLE_CHOICES 3
#define THROTTLE_STEP_C  5

/* Choice `i` (0 to THROTTLE_CHOICES - 1) on a tree whose trip is `tree_c`,
 * in degrees C; 0 for none (no tree, or `i` past the last) */
int throttle_choice(int tree_c, int i);

/* Where `c` is among the choices, from 0; -1 when it is none of them */
int throttle_index(int tree_c, int c);

/* A saved value as the degrees in force: `saved` when it is one of the
 * choices, else the handheld's default `def_c` (nothing saved, a value from
 * another tree, a number no choice has), or the tree's own where that is no
 * choice either. 0 where there is no tree trip (`tree_c` 0). */
int throttle_valid(int tree_c, int def_c, int saved);

/* The choice `d` steps away from `c` (-1 or +1), round past either end, as
 * Charge Limit's go; from the tree's own when `c` is none of them */
int throttle_step(int tree_c, int c, int d);

#endif
