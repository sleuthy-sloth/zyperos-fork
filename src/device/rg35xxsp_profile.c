/* SPDX-License-Identifier: GPL-3.0-only */
/* The Anbernic RG35XX SP as a profile (src/device/profile.h): its glass is
 * 3.5 in at 640x480, 70 x 52.5 mm, scanned as it is seen (no turn), and it
 * has no touch and no HDMI. Its chip is Allwinner's H700, a quad Cortex-A53
 * with a Mali-G31 under Panfrost, which is the Pixel 2's GPU and driver.
 *
 * Its controls are its joypad's and its own two keys (src/device/
 * rg35xxsp_input.h): A, B, X, Y, the d-pad, L1/L2/R1/R2, SELECT, START,
 * MENU, VOL+ and VOL-, and POWER. It has no sticks, so no L3 or R3, and no
 * brightness keys of its own: brightness is MENU with a volume key, as on
 * the Pixel 2. Its drawing (src/device/rg35xxsp_model.c) is the open
 * clamshell, measured from published photos until a unit is measured. */
#include "profile.h"
#include "pwron_chips.h"
#include "rg35xxsp_input.h"
#include "rg35xxsp_gpio.h"

/* Its core options (src/device/rg35xxsp_coreopts.c), linked in its build alone */
extern const dev_default dev_coreopts_rg35xxsp[];

static const dev_button rg35xxsp_buttons[] = {
	{ IN_UP,     "UP",     DEV_CAP_DPAD,     DEV_ICON_NONE, 0 },
	{ IN_DOWN,   "DOWN",   DEV_CAP_DPAD,     DEV_ICON_NONE, 0 },
	{ IN_LEFT,   "LEFT",   DEV_CAP_DPAD,     DEV_ICON_NONE, 0 },
	{ IN_RIGHT,  "RIGHT",  DEV_CAP_DPAD,     DEV_ICON_NONE, 0 },
	{ IN_ACCEPT, "A",      DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	{ IN_BACK,   "B",      DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	{ IN_X,      "X",      DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	{ IN_Y,      "Y",      DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	{ IN_L1,     "L1",     DEV_CAP_SHOULDER, DEV_ICON_NONE, 0 },
	{ IN_R1,     "R1",     DEV_CAP_SHOULDER, DEV_ICON_NONE, 0 },
	{ IN_L2,     "L2",     DEV_CAP_SHOULDER, DEV_ICON_NONE, 0 },
	{ IN_R2,     "R2",     DEV_CAP_SHOULDER, DEV_ICON_NONE, 0 },
	/* The words printed on the body under the round blank keys */
	{ IN_SELECT, "SELECT", DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	{ IN_START,  "START",  DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	{ IN_MENU,   "MENU",   DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	/* Two volume keys, not a rocker, on the left side, and POWER on the
	 * right (Anbernic's product sheet and side views; not seen on a unit) */
	{ IN_VOLUP,  "VOL+",   DEV_CAP_PILL,     DEV_ICON_NONE, 0 },
	{ IN_VOLDN,  "VOL-",   DEV_CAP_PILL,     DEV_ICON_NONE, 0 },
	{ IN_POWER,  "POWER",  DEV_CAP_PILL,     DEV_ICON_NONE, 0 },
};

/* The H700's thermal sensor as the device tree names its zones: its CPU's,
 * whose passive trips slow the cores, and its GPU's, whose critical trip
 * powers the handheld off (sun50i-h700-anbernic-rg35xx-sp.dts's
 * thermal-zones). Its third and fourth, the video engine's and the DDR's,
 * are not the chip's warning to the player. */
static const char *const rg35xxsp_zones[] = { "cpu-thermal", "gpu-thermal", NULL };

const device_profile device_profile_rg35xxsp = {
	.id = "rg35xxsp",
	.name = "Anbernic RG35XX SP",
	/* As another handheld names it down the Link Cable (src/link.h's
	 * LINK_MODEL_MAX) */
	.short_name = "RG35XX SP",
	/* Linux 7.2.0 with ROCKNIX's H700 patch stack (plastron's
	 * board/rg35xxsp/patches/linux) */
	.kernel = "ROCKNIX",
	.userdata = "rg35xxsp",
	.boot_label = "RG35XXSP",
	.screen = {
		/* 640x480 as it scans. Its glass: 3.5 in at 4:3. Both panel
		 * descriptors the kernel loads (anbernic,rg35xx-plus-panel and
		 * anbernic,rg35xx-sp-v2-panel) say 70 x 53 mm in whole mm: 70
		 * wide at 4:3 is 52.5 high, the R36S's size. Not yet measured on
		 * a unit's lit area. No touch, no HDMI. */
		.panel_w = 640, .panel_h = 480, .turn = 0,
		.active_w_mm = 70.0f, .active_h_mm = 52.5f,
		.aspect_w = 4, .aspect_h = 3,
		.still = true,
	},
	.chords = {
		.bright = DEV_BRIGHT_MENU_VOL,
		.menu_on_release = false,
		.lr2_taps = false,
		.home_chord = true,
		.battery_chord = false,
		.stick_dpad = false,
	},
	.input = RG35XXSP_INPUT,
	.buttons = rg35xxsp_buttons,
	.n_buttons = (int)(sizeof rg35xxsp_buttons / sizeof rg35xxsp_buttons[0]),
	/* The open clamshell, from the maker's pictures until a unit is
	 * measured (src/device/rg35xxsp_model.c) */
	.model = &td_model_rg35xxsp,
	/* The RTL8821CS is on the board (plastron's kernel and firmware); no
	 * Bluetooth radio is built */
	.bluetooth = false,
	/* The H700's Mali-G31 under Panfrost: the Pixel 2's GPU and driver,
	 * so its old screens' GPU pass and its GPU frames */
	.gpu_shaders = true,
	.gpu_frames = true,
	.coreopts = dev_coreopts_rg35xxsp,
	.speaker_mono = true,   /* one speaker */
	.fn_switch = false,     /* no side switch */
	/* Two card slots on the SP; the second (TF2) is not read yet */
	.card_slots = 1,
	.gpio = RG35XXSP_GPIO,
	.n_gpio = (int)(sizeof RG35XXSP_GPIO / sizeof RG35XXSP_GPIO[0]),
	/* The port's 5 V: a GPIO 5 V switch (PI16) off the AXP717's boost,
	 * the USB PHY's usb0_vbus-supply (patch 0152-rg35xx-2024-enable-usb-otg) */
	.usb_5v = "usb0-vbus",
	/* The joypad's motor is on PWM channel 2 and the pad is its
	 * FF_RUMBLE device (plastron's dts: pwms "enable"; the kernel builds
	 * the single-ADC joypad driver). On for this test card, so MENU >
	 * Sound > Rumble is there: nobody has said yet that an SP shakes. */
	.rumble = true,
	.player2 = false,       /* not built or tried on it */
	/* Its USB-C is the port to a computer and its charger; the Wi-Fi radio
	 * is built in, so no adapter shares the port and nothing is unplugged
	 * for the cable (the Pixel 2's and R36S's shared port is not this) */
	.usb_shared_port = false,
	/* This kernel has no gamma table: mainline sun4i-drm has no DRM
	 * GAMMA_LUT and does not build the sunxi node (/dev/disp), so the
	 * Screen Colors and Night Mode rows would offer controls that do
	 * nothing. */
	.screen_colors = false,
	.wifi = DEV_WIFI_BUILTIN,
	.pwron = &PWRON_AXP717,
	.thermal_zones = rg35xxsp_zones,
	/* None until a real SP's cutoff is measured: the level's rule alone */
	.batt_empty_mv = 0,
};
