/* SPDX-License-Identifier: GPL-3.0-only */
/* The TrimUI Brick Pro (TG4040) as a profile (src/device/profile.h): the
 * Brick's A133P on a board of its own, which the Brick's image carries
 * (config/handhelds: "brickpro brick"; its device tree, plastron's
 * board/brick/dts/sun50iw10p1-trimui-brickpro.dts, boots when the card
 * names it). Its stock firmware (TrimUI's 1.1.1 for the TG4040) has the
 * Brick's memory, Wi-Fi and Bluetooth chip, sound, rumble, side switch and
 * LED controller on the same pins; what is its own is the panel's timings
 * and backlight pin, its keys' pins, three keys more (HOME and the sticks'
 * clicks) and two sticks on I2C (brick-pad, kernel patch 0057).
 *
 * So everything here is the Brick's (src/device/brick_profile.c says why
 * each is so) but its names, its screen, its keys and sticks, and its
 * drawing (brickpro_model.c, from TrimUI's dimension sheet and straight
 * views). tools/devices-check.c holds the rest to the Brick's. Only the
 * TG4040: TrimUI's TG4070, the Brick Pro U, is another chip (Snapdragon)
 * in the same body. */
#include "profile.h"
#include "pwron_chips.h"
#include "try_rec.h"
#include "brick_input.h"
#include "brickpro_buttons.h"
#include "brickpro_gpio.h"
#include "../sidelights.h"   /* LIGHTS_ALL */
#include "../fnswitch.h"    /* FNS_MUTE */
#include "../i18n_ids.h"    /* S_LIGHTS_ZONE_TOP ... */

/* The Brick's core options (src/device/brick_coreopts.c), in its image */
extern const dev_default dev_coreopts_brick[];

/* LED Lights' zones (src/device/profile.h, light_zones), as its own gauge
 * file's FRAME_ZONES names them (plastron's
 * board/brick/rootfs-overlay/etc/default/gauge.brickpro, from TrimUI's
 * Brick Pro kernel): the two lights at the top of its face, each stick's
 * ring, and the LEDs not on its face */
static const dev_light_zone brickpro_zones_lit[] = {
	{ "top",   S_LIGHTS_ZONE_TOP },
	{ "left",  S_LIGHTS_ZONE_LEFT },
	{ "right", S_LIGHTS_ZONE_RIGHT },
	{ "back",  S_LIGHTS_ZONE_BACK },
	{ NULL, 0 },
};

/* The A133's sensors, as the Brick's tree names their zones (its tree
 * includes the Brick's) */
static const char *const brickpro_zones[] = { "cpu_thermal_zone", "gpu_thermal_zone", NULL };

const device_profile device_profile_brickpro = {
	.id = "brickpro",
	.name = "TrimUI Brick Pro",
	.short_name = "Brick Pro",
	/* The Brick's kernel, Allwinner's Linux 4.9 for the A133 */
	.kernel = "Allwinner",
	/* The Brick's card: its folder and boot partition */
	.userdata = "brick",
	.boot_label = "BRICKBOOT",
	.screen = {
		/* 1024x768 as it scans, no turn (TrimUI's TG4040 tree: lcd_x
		 * 0x400, lcd_y 0x300). Its glass: 3.95 in at 4:3 (TrimUI's sheet),
		 * 80.3 x 60.2 mm by the diagonal; not measured on a unit */
		.panel_w = 1024, .panel_h = 768, .turn = 0,
		.active_w_mm = 80.3f, .active_h_mm = 60.2f,
		.aspect_w = 4, .aspect_h = 3,
		.still = false,
	},
	/* The Brick's chords: F1 and F2 its brightness; L2 and R2 taps, both
	 * the battery's level on its LEDs; Home on MENU+START held, and on
	 * HOME, a key of its own, which the pages name for it (zyhome reads
	 * both, tools/zychord.h); the left stick moves as the d-pad, which the
	 * pages say by L3 */
	.chords = {
		.bright = DEV_BRIGHT_KEYS,
		.lr2_taps = true,
		.home_chord = true,
		.home_key = true,
		.battery_chord = true,
		.stick_dpad = true,
	},
	.input = BRICKPRO_INPUT,
	/* brick-pad, named as on the Brick, with the Brick's codes first: SDL
	 * makes the same GUID of its name, and numbers its buttons by their
	 * codes, so the d-pad from b13 and the A cap b0, as on the Brick; its
	 * L3, R3 (BTN_TRIGGER_HAPPY2, 3) and HOME (KEY_HOMEPAGE) come after */
	.sdl_pad = BRICK_SDL_PAD,
	.buttons = brickpro_buttons,
	.n_buttons = (int)(sizeof brickpro_buttons / sizeof brickpro_buttons[0]),
	.model = &td_model_brickpro,
	.bluetooth = true,
	.gpu_shaders = true,
	.gpu_frames = true,
	.coreopts = dev_coreopts_brick,
	.speaker_mono = false,
	/* The side switch, gpio243 (PH19) as on the Brick (TrimUI's start
	 * script reads the same pin, its FN switch): Mute, as on the Brick */
	.fn_switch = true,
	.fn_switch_job = FNS_MUTE,
	/* PH3 (GPIO 227), as on the Brick (TrimUI's start script sets it low) */
	.rumble = true,
	/* brick-pad's gain for each stick direction, in sysfs as the R36S's
	 * joypad has them (src/device/rocknix_sticks.c reads both) */
	.stick_gains = true,
	.player2 = true,
	/* The Link Cable over Wi-Fi and over one USB-C cable, as the Brick's:
	 * the Brick's image (its kernel's USB host, usbrole), and a tree that
	 * includes the Brick's and leaves its USB as it is, which TrimUI's own
	 * Brick Pro tree (firmware 1.1.1) has too: ehci0 and ohci0 on with the
	 * AXP2202's drivevbus as their 5 V, the PMIC's Type-C logic on
	 * (pmu_usb_typec_used 1) and the same OTG port (usbc0, its ID line on
	 * PH8). Not tried on a Brick Pro yet */
	.link_wifi = true,
	.link_cable = true,
	.usb_shared_port = false,
	/* One card slot, the Brick's: a microSD on its bottom edge (TrimUI's
	 * views). TrimUI's TG4040 tree (its 1.1.1 firmware) turns on sdc0 alone
	 * as an SD card, with its card-detect pin; sdc1 is the Wi-Fi's SDIO
	 * (no-sd), sdc2 the 8 GB eMMC (non-removable, no-sd), sdc3 off */
	.card_slots = 1,
	.screen_colors = true,
	/* Its LEDs on the Brick's controller (TrimUI's tree: led_count 0x17;
	 * TrimUI's kernel drives 22), driven by the Brick's gauge with its own
	 * board file, where each LED is as TrimUI's kernel lays them out */
	.side_lights = LIGHTS_ALL,
	/* RGB, with Color, Effect and Brightness at rest, and its four zones */
	.rgb_lights = true,
	.light_zones = brickpro_zones_lit,
	.wifi = DEV_WIFI_BUILTIN,
	.pwron = &PWRON_AXP717,
	.thermal_zones = brickpro_zones,
	/* The Brick's 3.40 V: the same AXP2202 and a 4.2 V cell; nothing
	 * measured on a Brick Pro */
	.batt_empty_mv = 3400,
	/* Its GPIO lines: its own tree's keys, the sticks' 5 V and backlight
	 * pin, and the Brick's on the same pins (brickpro_gpio.h) */
	.gpio = BRICKPRO_GPIO,
	.n_gpio = (int)(sizeof BRICKPRO_GPIO / sizeof BRICKPRO_GPIO[0]),
	/* The port's 5 V: the Brick's AXP2202 DRIVEVBUS, from the Brick's tree
	 * its own includes */
	.usb_5v = "axp2202-drivevbus",
	.rec_systems = try_rec,
};
