/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * The Anbernic RG35XX SP's facts for plastron's usbdrive (package/usbdrive/
 * src/device.h includes this file when ZYDEV_ID = rg35xxsp).
 *
 * Its games partition is the card's third (datapart, as on the Pixel 2) and
 * its gadget is the Pixel 2's px2 (board/px2's S40usbgadget makes it on this
 * image too, on the MUSB's musb-hdrc.5.auto). Its 640x480 panel is
 * landscape, so ZyperOS's pictures are not turned. Its USB-C port is a device
 * for good in usbrole's eyes (etc/default/usbrole, ROLE=device with
 * LINK_GADGET): usbrole alone writes the gadget's UDC file, so the binds are
 * asked of it (gbind.h, DEV_LINK_OWNER), and power coming in is the AXP717's
 * USB input, where usbrole and the launcher read it too (SUPPLY=axp20x-usb,
 * src/device/rg35xxsp_usb.c's CABLE_ONLINE). Its joypad sends BTN_EAST for
 * the A cap, BTN_SOUTH for the B cap and BTN_MODE for MENU (ZyperOS's
 * src/device/rg35xxsp_input.h).
 */
#define DEV_PART       "/dev/mmcblk0p3"
#define DEV_PART_STAT  "/sys/class/block/mmcblk0p3/stat"
#define DEV_GADGET     "/sys/kernel/config/usb_gadget/px2"
#define DEV_VBUS_IN    "/sys/class/power_supply/axp20x-usb/online"
#define DEV_TURNED     false
#define DEV_LINK_OWNER "/run/usbrole"
#define DEV_KEY_A      BTN_EAST
#define DEV_KEY_B      BTN_SOUTH
#define DEV_KEY_FN     BTN_MODE
