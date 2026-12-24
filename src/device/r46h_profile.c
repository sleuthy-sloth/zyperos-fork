/* SPDX-License-Identifier: GPL-3.0-only */
/* The R46H as a profile (src/device/profile.h): the R36S's board in a
 * landscape case of its own with a 4.0 in screen and no FN key, so the
 * R36S's image carries it (config/handhelds: "r46h r36s"). Its two boards'
 * stock device trees (rk3326-r46h-linux.dtb, read as data) are the R36S's
 * but for the panel and a few lines: HL-R46H-V20 2025-09-09's is board
 * R36S-V21 2024-12-18 2544's with a 1024x768 panel and a vibration motor;
 * HL-R46H-V22 2026-03-12's is board R36S-V12 2023-08-18 Panel 0's with a
 * 640x480 panel, its motor on another line and the OTG port's 5 V switch.
 * The keys, sticks, sound, card slots and USB are the same pins and parts.
 * Its card lines (r36s-boot.txt): zy_panel=r46h or r46hv22 for its panel,
 * zy_board=r46h or r46hv22 for its motor and battery (plastron's
 * board/r36s/overlays/), zy_handheld=r46h for this profile.
 *
 * So everything here is the R36S's (src/device/r36s_profile.c says why each
 * is so) but its names, its screen, its keys as its case has them
 * (r46h_buttons.h: no FN, as the R36H's), its motor and its drawing, and
 * tools/devices-check.c holds the rest to the R36S's.
 *
 * One profile for the case, two screens: the V20's (device_profile_r46h)
 * and the V22's (its panel_twin), the same glass at 1024x768 and at
 * 640x480. The boot names the handheld; the panel's mode picks which
 * board's screen it wears (plat_profile_panel). Both are 4:3, so the
 * canvas is the same on both. */
#include "profile.h"
#include "pwron_chips.h"
#include "r46h_buttons.h"
#include "r46h_input.h"
#include "r36s_input.h"
#include "r46h_gpio.h"
#include "../i18n_ids.h"   /* S_XFER_CABLE_A_TO_C */
#include "r36s_levels.h"     /* R36S_BOOST_VOL_CELLS */
#include "../sidelights.h"   /* LP_BAR ... */
#include "rk3326_rate.h"

/* The R36S's core options (src/device/r36s_coreopts.c), in its image */
extern const dev_default dev_coreopts_r36s[];

/* Everything but the screen's pixels and the GPIO lines, the same on both
 * boards */
#define R46H_PROFILE(input_map, has_fn) \
	.id = "r46h", \
	.name = "R46H", \
	.short_name = "R46H", \
	.kernel = "ROCKNIX", \
	.userdata = "r36s", \
	.boot_label = "R36SBOOT", \
	.chords = { \
		.bright = DEV_BRIGHT_MENU_VOL, \
		.menu_on_release = true, \
		.lr2_taps = false, \
		.home_chord = true, \
		.battery_chord = false, \
		.stick_dpad = true, \
	}, \
	.input = input_map, \
	.sdl_pad = R46H_SDL_PAD, \
	.buttons = r46h_buttons, \
	.n_buttons = (int)(sizeof r46h_buttons / sizeof r46h_buttons[0]) - !(has_fn), \
	.model = &td_model_r46h, \
	.bluetooth = false, \
	.gpu_shaders = true, \
	.gpu_frames = true, \
	.coreopts = dev_coreopts_r36s, \
	.rate30 = RK3326_RATE30, \
	/* One speaker path in its trees, as the R36S's; its case has a grille \
	 * under each grip, and its listings say two speakers */ \
	.speaker_mono = true, \
	.boost_vol_cells = R36S_BOOST_VOL_CELLS, \
	/* A motor on a plain line, the joypad's force feedback once its \
	 * board's overlay names the line (r46h_gpio.h). Not every unit has \
	 * the motor fitted, its owners say */ \
	.rumble = true, \
	.stick_gains = true, \
	.player2 = true, \
	.link_wifi = true, \
	.link_cable = true, \
	/* OTG and DC, each a USB-C port of its own on its bottom edge, as the \
	 * R36S's two */ \
	.usb_shared_port = true, \
	/* The R36S's OTG port and its policy (r36s_profile.c says why) */ \
	.usb_port = { .host_default = true, .udc_peer = true, .cable_hint = S_XFER_CABLE_A_TO_C }, \
	/* Two card slots, the R36S's: TF1-OS (sdmmc, the system card) and \
	 * TF2-GAME (sdio), the words printed beside each on its bottom edge. \
	 * Both boards' stock trees turn both controllers on with the R36S's \
	 * card-detect pins (gpio0 PA3, gpio3 PB6) */ \
	.card_slots = 2, \
	.slot2_name = "TF2", \
	.no_charge_limit = true, \
	.screen_colors = true, \
	/* Both boards' trees have the R36S V21's light line (the BSP \
	 * charger's bat_low_gpio, gpio2 PB5); the maker's picture names a \
	 * light beside START. Not yet seen lit on an R46H */ \
	.side_lights = (1u << LP_BAR) | (1u << LP_LOW) | (1u << LP_DONE) | (1u << LP_CHEER), \
	.one_light = true, \
	/* Wi-Fi: an RTL8188ETV on some V20 boards, a USB adapter in the box \
	 * of others; the trees name no radio, so a USB adapter, as the R36S \
	 * takes one (docs/devices/r36s.md, "The R46H") */ \
	.wifi = DEV_WIFI_ADAPTER, \
	.pwron = &PWRON_RK817, \
	.thermal_zones = r46h_zones, \
	.throttle = DEV_THROTTLE_PX30(85), \
	.batt_empty_mv = 0, \
	/* The port's 5 V: the R36S tree's vcc_host, its controller's \
	 * vbus-supply */ \
	.usb_5v = "vcc_host"

/* Board HL-R46H-V22's, below */
static const device_profile device_profile_r46h_v22;

/* The shared 1024x768 panel geometry and GPIO table. */
#define R46H_WIDE_PANEL \
	.screen = { \
		.panel_w = 1024, .panel_h = 768, .turn = 0, \
		.active_w_mm = 81.3f, .active_h_mm = 61.0f, \
		.aspect_w = 4, .aspect_h = 3, \
		.still = true, \
	}, \
	.gpio = R46H_GPIO, \
	.n_gpio = (int)(sizeof R46H_GPIO / sizeof R46H_GPIO[0]),

static const device_profile device_profile_r46h_with_fn = {
	R46H_PROFILE(R36S_INPUT, true),
	R46H_WIDE_PANEL
};

const device_profile device_profile_r46h = {
	R46H_PROFILE(R46H_INPUT, false),
	R46H_WIDE_PANEL
	.joypad_fn = &device_profile_r46h_with_fn,
	.panel_twin = &device_profile_r46h_v22,
};

/* Board HL-R46H-V22's: its panel 640x480, its motor on GPIO0_A0 */
static const device_profile device_profile_r46h_v22 = {
	R46H_PROFILE(R46H_INPUT, false),
	.screen = {
		/* 640x480 as it scans (its stock tree's mode), the same 4.0 in
		 * glass as the V20's */
		.panel_w = 640, .panel_h = 480, .turn = 0,
		.active_w_mm = 81.3f, .active_h_mm = 61.0f,
		.aspect_w = 4, .aspect_h = 3,
		.still = true,
	},
	.gpio = R46H_V22_GPIO,
	.n_gpio = (int)(sizeof R46H_V22_GPIO / sizeof R46H_V22_GPIO[0]),
};
