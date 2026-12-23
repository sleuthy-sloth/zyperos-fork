/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * The TrimUI Smart Pro S's facts for plastron's usbdrive (package/usbdrive/
 * src/device.h includes this file; usbdrive.mk names it for ZYDEV_ID
 * smartpros).
 *
 * Its card is laid out as the Brick's (the games partition the fifth,
 * config/device/smartpros.system) and its gadget is the Brick's, which the
 * Brick's usbgadget makes on this image too. Its port is a device for good
 * (etc/default/usbrole, ROLE=device), so nothing holds it; usbrole owns the
 * gadget's link and binds it when asked (DEV_LINK_OWNER, gbind.h), and the
 * cable's power is the AXP2202's USB input, as usbrole and the launcher read
 * it. Its 720x1280 panel is mounted portrait, so ZyperOS's pictures are
 * turned, as the Pixel 2's; its backlight is backlight0. Its pad sends the
 * Brick family's codes: BTN_SOUTH for the A cap and BTN_EAST for the B cap,
 * as the Pixel 2's, and BTN_MODE for MENU (ZyperOS's
 * src/device/smartpros_input.h); the volume keys are the LRADC's.
 */
#define DEV_PART       "/dev/mmcblk0p5"
#define DEV_PART_STAT  "/sys/class/block/mmcblk0p5/stat"
#define DEV_GADGET     "/sys/kernel/config/usb_gadget/brick"
#define DEV_VBUS_IN    "/sys/class/power_supply/axp2202-usb/online"
#define DEV_TURNED     true
#define DEV_LINK_OWNER "/run/usbrole"
#define DEV_BACKLIGHT  "/sys/class/backlight/backlight0/brightness"
#define DEV_KEY_FN     BTN_MODE
