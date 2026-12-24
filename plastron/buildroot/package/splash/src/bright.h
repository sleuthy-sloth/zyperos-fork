/* SPDX-License-Identifier: GPL-3.0-only */
/* The backlight at the player's brightness from the first light: ZyperOS keeps
 * the backlight's own value at the player's rung in theme.txt on the boot
 * partition (its src/boottheme.h), boot.scr puts it on the kernel's line as
 * zybright, and the kernel hands it to init's environment, where the splash
 * reads it before it lights the panel: splash.c through each backlight in
 * /sys/class/backlight, splash-fb.c through the display engine's
 * (splash_bright_disp), and on a card that keeps none yet at a new card's
 * level (splash_bright_disp_first). Pure, so ZyperOS's check-splashbright
 * holds it. */
#ifndef SPLASH_BRIGHT_H
#define SPLASH_BRIGHT_H

/* `word` as a backlight value for a backlight of `max`, -1 for none to set:
 * no word, "-" (none was ever kept, so the kernel's own level stays), 0 (no
 * light at all), a leading zero, anything but digits, or above `max` */
static inline int splash_bright_value(const char *word, int max)
{
	const char *p;
	long v = 0;

	if (!word || !*word || *word == '0' || max < 1) return -1;
	for (p = word; *p; p++) {
		if (*p < '0' || *p > '9') return -1;
		v = v * 10 + (*p - '0');
		if (v > max) return -1;
	}
	return (int)v;
}

/* The backlight of Allwinner's display engine (disp2, /dev/disp), the only
 * one the kernel of splash-fb.c's handhelds has (the TrimUI Brick's and the
 * Smart Pro's: no /sys/class/backlight): DISP_LCD_SET_BRIGHTNESS, screen 0
 * and the value, 0 to 255, the way ZyperOS's src/device/brick.c sets it from
 * its ladder, whose values zybright carries there (plat_brightness_raw). */
#define SPLASH_DISP_LCD_SET_BRIGHTNESS 0x102
#define SPLASH_DISP_BRIGHT_MAX         255

/* `word` as DISP_LCD_SET_BRIGHTNESS's four arguments in `a`, and the value;
 * -1 and `a` untouched for none to set, as splash_bright_value has it */
static inline int splash_bright_disp(const char *word, unsigned long a[4])
{
	int v = splash_bright_value(word, SPLASH_DISP_BRIGHT_MAX);

	if (v < 0) return -1;
	a[0] = 0;               /* screen 0, the panel */
	a[1] = (unsigned long)v;
	a[2] = 0;
	a[3] = 0;
	return v;
}

/* The same, but for a card that keeps no level yet, "-" (no theme.txt on its
 * boot partition: a card just written, until ZyperOS's first start writes
 * one), the display engine at `first`, the level splash-fb.c gives such a
 * card. The kernel's own there is its device tree's lcd_backlight, 4 of 255,
 * all but black for the whole first start, a minute and more of copying
 * ZyperOS onto the card. No word (a boot.scr from before zybright) stays
 * none, as do the words splash_bright_disp refuses; a `first` outside 1 to
 * 255 is none too. */
static inline int splash_bright_disp_first(const char *word, int first, unsigned long a[4])
{
	if (!word || word[0] != '-' || word[1]) return splash_bright_disp(word, a);
	if (first < 1 || first > SPLASH_DISP_BRIGHT_MAX) return -1;
	a[0] = 0;               /* screen 0, the panel */
	a[1] = (unsigned long)first;
	a[2] = 0;
	a[3] = 0;
	return first;
}

/* The same for a backlight in /sys/class/backlight (splash.c): `first`, a new
 * card's level on that handheld (splash.mk), only for "-" and only while the
 * backlight is at 0 (`now`), so a kernel that lights the panel itself keeps
 * its own level. `first` 0 (the handheld names none) or above `max`, and a
 * `now` that could not be read (-1), are none. Any other word is
 * splash_bright_value's. */
static inline int splash_bright_sysfs_first(const char *word, int now, int first, int max)
{
	if (!word || word[0] != '-' || word[1]) return splash_bright_value(word, max);
	if (now != 0 || first < 1 || first > max) return -1;
	return first;
}

#endif
