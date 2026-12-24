/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_PKDEV_H
#define ZYPEROS_PKDEV_H

/* What portkeys (tools/portkeys.c) asks of the handheld it runs on, each
 * one's own: tools/pkdev_<backend>.c, which mk/cross.mk builds in by the
 * device's backend (config/device/<id>.mk's ZYDEV_BACKEND), as the
 * launcher's platform layer is src/device/<backend>.c. What is plain data
 * about the handheld comes from its profile instead (src/device/profile.h,
 * linked in: its table of codes, its thermal zones, its battery's empty
 * voltage); what is here is how its hardware is driven: the codec's
 * controls, the backlight, the battery's files.
 *
 * Both handhelds keep the launcher's levels: 21 volume positions and 12
 * backlight rungs (src/platform.h's PLAT_VOL_MAX and PLAT_BRIGHT_MAX,
 * pkkeys.h's PK_VOL_MAX and PK_BRIGHT_MAX), each turned into its own
 * register values by the same arithmetic the launcher's device file uses.
 *
 * No SDL. */

#include <stdbool.h>

#include "pkkeys.h"   /* PK_VOL_MAX, PK_BRIGHT_MAX */

/* The backlight's rungs as its driver takes them, PK_BRIGHT_MAX + 1 of
 * them, darkest first: the launcher's ladder, from the device's levels
 * header */
extern const unsigned char *const pkdev_ladder;

/* A file that holds the backlight's value now, for the rung nearest it
 * when the launcher never saved one (pk_levels_load); NULL where the
 * backlight is read no such way (the Brick's display engine) */
extern const char *const pkdev_backlight_file;

/* The panel as a Linux framebuffer, for the in-game menu over a port
 * (tools/pkfb.h): the framebuffer's file where the display is one whose
 * pages each program's own display context pans (the Brick's fb0 and its
 * PowerVR), NULL where the display is DRM's and the port holds its master,
 * which the menu borrows instead (the Pixel 2's) */
extern const char *const pkdev_menu_fb;

/* A layer of the display's own for the overlay over a port, the bar, the
 * notices, the disc and the line (tools/pklayer.h): the display engine's
 * where the panel is one no program is the master of (the A133's disp2,
 * tools/pklayer_sunxi.c), NULL where the overlay goes on the DRM display's
 * cursor window, borrowed from the port (the Pixel 2's) */
struct pklayer_ops;
extern const struct pklayer_ops *const pkdev_layer;

/* The rumble motor where it is a plain line, on or off, that no input device
 * drives (tools/pkmotor.h): the A133 boards' PH3. NULL where the kernel gives
 * the motor force feedback, on the joypad (the Pixel 2's) or a device of its
 * own (the Smart Pro S's), which portkeys finds by itself, and where there is
 * no motor */
struct pkmotor_line;
extern const struct pkmotor_line *const pkdev_motor;

/* Position `vol` (0 to PK_VOL_MAX) on the codec, by its controls on the
 * mixer `mixer` (/dev/snd/controlC0, -1 for none), for the output in use:
 * `jack` a plug in the headphone jack */
void pkdev_volume(int mixer, int vol, bool jack);
/* The FN switch's job is Mute (src/fnswitch.h), as portkeys read it from the
 * database as it started: where it is not, the switch cuts nothing */
extern bool pkdev_switch_mutes;

/* Whether the FN switch cuts the sound now (its job Mute and it is on), as
 * pkdev_volume cuts the codec by it: for an output the codec is not in, a
 * Bluetooth headset */
bool pkdev_muted(void);

/* Rung `level` (0 to PK_BRIGHT_MAX) on the backlight */
void pkdev_brightness(int level);

/* The battery as the launcher reads it: its level in percent and whether
 * it charges; false with no level to read. And off the charger its voltage
 * under load, in mV (the driver's average where it has one), 0 for none. */
bool pkdev_battery(int *pct, bool *charging);
int pkdev_battery_mv(void);

/* One of the codec's integer controls set by name, both channels, by ioctl
 * (no alsa-lib), for the device files: a control the codec has not is no
 * fault (a USB-C DAC's that is not plugged in) */
void pkdev_ctl_write(int mixer, const char *name, long raw);

/* A sysfs number, -1 for no file or nothing in it */
int pkdev_read_int(const char *path);

#endif
