/* SPDX-License-Identifier: GPL-3.0-only */
/* The GKD Pixel 2's hardware as portkeys drives it (tools/pkdev.h): the
 * RK817's "Master Playback Volume" in the window of the output in use and a
 * USB-C DAC's "USB Playback Volume", the backlight's sysfs file, and the
 * RK817's fuel gauge and charger. The numbers are src/device/
 * pixel2_levels.h's, the launcher's own (src/device/pixel2.c).
 *
 * The R36S's too (tools/pkdev_r36s.c), as the launcher's src/device/r36s.c
 * is pixel2.c with a few things said first: its levels header
 * (PKDEV_LEVELS_H), no jack read (PKDEV_JACK 0: the speaker's window
 * always, as its RK_JACK 0), and its DC port's charger input
 * (PKDEV_DC_ONLINE), the cable in when either input says so. And the
 * TrimUI Smart Pro S's (tools/pkdev_smartpros.c), with its own battery and
 * charger (PKDEV_BATTERY, PKDEV_CHARGER: the launcher's RK_BATTERY and
 * RK_CHARGER). */
#include "pkdev.h"

#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linux/input.h>

#ifndef PKDEV_LEVELS_H
#define PKDEV_LEVELS_H   "device/pixel2_levels.h"
#endif
#ifndef PKDEV_JACK
#define PKDEV_JACK       1
#endif
#ifndef PKDEV_DC_ONLINE
#define PKDEV_DC_ONLINE  NULL
#endif
#ifndef PKDEV_BATTERY
#define PKDEV_BATTERY    "/sys/class/power_supply/battery"
#endif
#ifndef PKDEV_CHARGER
#define PKDEV_CHARGER    "/sys/class/power_supply/rk817-charger"
#endif
/* An FN switch, its EV_SW code on the input node that has it, as the
 * launcher's RK_FN_SW (the Smart Pro S's SW_TABLET_MODE); -1 for none */
#ifndef PKDEV_FN_SW
#define PKDEV_FN_SW      -1
#endif

#include PKDEV_LEVELS_H

_Static_assert(VOL_MAX == PK_VOL_MAX && BRIGHT_MAX == PK_BRIGHT_MAX,
               "the levels header's scale is the launcher's (pkkeys.h)");

const unsigned char *const pkdev_ladder = bright_ladder;

const char *const pkdev_backlight_file = BACKLIGHT;

/* Its display is DRM's (the VOP's), whose master the port holds */
const char *const pkdev_menu_fb = NULL;

/* And the overlay goes on its cursor window, with a copy of the port's
 * file (tools/portkeys.c): no layer of its own */
const struct pklayer_ops *const pkdev_layer = NULL;
/* The motor is force feedback: the joypad's, or a device's of its own */
const struct pkmotor_line *const pkdev_motor = NULL;

#if PKDEV_FN_SW >= 0
#include "device/profile.h"
extern const device_profile ZYPEROS_PROFILE;

/* The FN switch on, as the launcher reads it (src/device/pixel2.c,
 * plat_fn_switch): its node found once by what it reports, then its state
 * (EVIOCGSW) at every step, so a level set under it stays cut */
static bool fn_switch_on(void)
{
	static int fd = -2;
	unsigned long bits[SW_MAX / (8 * sizeof(long)) + 1];

	if (fd == -2) {
		fd = -1;
		for (int i = 0; i < 32 && fd < 0; i++) {
			char path[32];
			int f;

			snprintf(path, sizeof path, "/dev/input/event%d", i);
			if ((f = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC)) < 0) continue;
			memset(bits, 0, sizeof bits);
			if (ioctl(f, EVIOCGBIT(EV_SW, sizeof bits), bits) >= 0 &&
			    (bits[PKDEV_FN_SW / (8 * sizeof(long))] >> (PKDEV_FN_SW % (8 * sizeof(long)))) & 1)
				fd = f;
			else
				close(f);
		}
	}
	if (fd < 0) return false;
	memset(bits, 0, sizeof bits);
	if (ioctl(fd, EVIOCGSW(sizeof bits), bits) < 0) return false;
	return (bits[PKDEV_FN_SW / (8 * sizeof(long))] >> (PKDEV_FN_SW % (8 * sizeof(long)))) & 1;
}
#endif

/* The FN switch on with its job Mute (pkdev_switch_mutes, from MENU >
 * System > FN Switch as portkeys starts) */
bool pkdev_muted(void)
{
#if PKDEV_FN_SW >= 0
	return ZYPEROS_PROFILE.fn_switch && pkdev_switch_mutes && fn_switch_on();
#else
	return false;
#endif
}

/* The level, cut under the switch, as the launcher cuts it */
void pkdev_volume(int mixer, int vol, bool jack)
{
	if (pkdev_muted()) vol = 0;
	pkdev_ctl_write(mixer, GAIN_CTL, px2_gain_raw(vol, PKDEV_JACK && jack));
	pkdev_ctl_write(mixer, USB_CTL, px2_usb_raw(vol));
}

void pkdev_brightness(int level)
{
	FILE *f = fopen(BACKLIGHT, "w");

	if (!f) return;
	fprintf(f, "%d\n", bright_ladder[level]);
	fclose(f);
}

/* As the launcher reads it (plat_battery, src/device/pixel2.c): the level
 * from the fuel gauge, and for the charger the cable, not the battery's
 * status, which says Discharging on the cable too; the status only when the
 * charger has no online file. The cable is the RK817's input, or the
 * board's own charger input where it has one (PKDEV_DC_ONLINE), in when
 * either says so, as the launcher's charger_online. /tmp/zyperos_fake_batt,
 * a level, stands in for both, as it does for the launcher. */
bool pkdev_battery(int *pct, bool *charging)
{
	const char *dc = PKDEV_DC_ONLINE;
	char st[16];
	int v = pkdev_read_int("/tmp/zyperos_fake_batt"), d, fd;
	ssize_t r;

	*charging = false;
	if (v >= 0) {
		*pct = v;
		return true;
	}
	if ((*pct = pkdev_read_int(PKDEV_BATTERY "/capacity")) < 0) return false;
	v = pkdev_read_int(PKDEV_CHARGER "/online");
	d = dc ? pkdev_read_int(dc) : -1;
	if (v == 1 || d == 1) {
		*charging = true;
		return true;
	}
	if (v == 0 || d == 0) return true;
	if ((fd = open(PKDEV_BATTERY "/status", O_RDONLY | O_CLOEXEC)) >= 0) {
		r = read(fd, st, sizeof st - 1);
		close(fd);
		if (r > 0) {
			st[r] = '\0';
			*charging = !strncmp(st, "Charging", 8) || !strncmp(st, "Full", 4);
		}
	}
	return true;
}

/* voltage_avg, in uV (plat_charge_read's) */
int pkdev_battery_mv(void)
{
	int uv = pkdev_read_int(PKDEV_BATTERY "/voltage_avg");

	return uv > 0 ? uv / 1000 : 0;
}
