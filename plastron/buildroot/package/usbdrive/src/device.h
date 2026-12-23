/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * The handheld usbdrive runs on, as facts: its games partition, its gadget,
 * its cable, its panel's pages, its port and its keys. A handheld whose
 * board has its own facts gets them from there (usbdrive.mk names its
 * board/<id>/usbdrive.h as USBDRIVE_FACTS: the R36S's). Else the GKD Pixel
 * 2's unless the build says USBDRIVE_BRICK (usbdrive.mk, from the image's
 * system), the TrimUI Brick's, which the Smart Pro's board shares. What the
 * drive tells a computer it is, the same on every handheld, is inquiry.h's.
 *
 * The pages ZyperOS leaves in FRAMES are 640x480 on all (its
 * usbdrive_screen.c lays the atlas out in those units): the Pixel 2's as its
 * 480x640 panel scans them, turned; the Brick's landscape, which its panel
 * (panel_fb.c) shows scaled to its 1024x768.
 */
#ifndef USBDRIVE_DEVICE_H
#define USBDRIVE_DEVICE_H

#if defined(USBDRIVE_FACTS)
#include USBDRIVE_FACTS
#elif defined(USBDRIVE_BRICK)
/* plastron's Brick card: the games partition is 5 (datapart), the gadget
 * its usbgadget script makes, the AXP2202's USB input */
#define DEV_PART       "/dev/mmcblk0p5"
#define DEV_PART_STAT  "/sys/class/block/mmcblk0p5/stat"
#define DEV_GADGET     "/sys/kernel/config/usb_gadget/brick"
#define DEV_VBUS_IN    "/sys/class/power_supply/axp2202-usb/online"
#define DEV_TURNED     false
/* One program alone writes the board's USB controller (plastron's usbrole,
 * LINK_GADGET in its defaults): the gadget's binds are asked of it here
 * (gbind.h), never written */
#define DEV_LINK_OWNER "/run/usbrole"
/* MENU, on the Brick's, the Brick Pro's and the Smart Pro's pads alike */
#define DEV_KEY_FN     BTN_MODE
#else
#define DEV_PART       "/dev/mmcblk0p3"
#define DEV_PART_STAT  "/sys/class/block/mmcblk0p3/stat"
#define DEV_GADGET     "/sys/kernel/config/usb_gadget/px2"
#define DEV_VBUS_IN    "/sys/class/power_supply/rk817-charger/online"
#define DEV_TURNED     true
#endif

/* Where power coming in is read (DEV_VBUS_IN): the cable's end after
 * DRV_UNPLUG_MS with none. NULL on a port that reads none, whose cable's
 * end is the gadget's bus suspended (drive.h's drv_wait_bus, hostport.h).
 *
 * usbrole's request, written with this process's id while the card is the
 * computer's and removed after (DEV_PORT_HOLD), on a port that is a USB
 * host by default; NULL on a port that is a device first, which nothing
 * needs to hold. */
#ifndef DEV_PORT_HOLD
#define DEV_PORT_HOLD  NULL
#endif

/* The USB link's owner's folder (gbind.h), or NULL where this writes the
 * gadget's UDC file itself */
#ifndef DEV_LINK_OWNER
#define DEV_LINK_OWNER NULL
#endif

/* The panel's backlight, where it is a backlight class device (the Brick's
 * is its display engine's): the brightness steps on the page */
#ifndef DEV_BACKLIGHT
#define DEV_BACKLIGHT  "/sys/class/backlight/backlight/brightness"
#endif

/* The joypad's A and B caps and FUNCTION (the launcher's MENU) as its
 * driver sends them, unless the handheld's facts say otherwise: the Pixel
 * 2's. tools/usbdrive-keys-check.sh holds them to the launcher's table */
#ifndef DEV_KEY_A
#define DEV_KEY_A      BTN_SOUTH
#endif
#ifndef DEV_KEY_B
#define DEV_KEY_B      BTN_EAST
#endif
#ifndef DEV_KEY_FN
#define DEV_KEY_FN     BTN_TRIGGER_HAPPY1
#endif

#endif
