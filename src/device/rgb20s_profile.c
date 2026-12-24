/* SPDX-License-Identifier: GPL-3.0-only */
/* The Powkiddy RGB20S as a profile (src/device/profile.h): the R36S's board
 * design in a case of its own, with another 640x480 panel and a rumble
 * motor, so the R36S's image carries it (config/handhelds: "rgb20s r36s").
 * Its keys and sticks send the R36S's codes on the same pins (its device
 * trees name its pad r36s_Gamepad), and its sound, charger line, light,
 * card slots and USB are the R36S's; its panel and its motor are its own
 * (docs/devices/r36s.md, "The Powkiddy RGB20S", names the trees). Its card lines
 * (r36s-boot.txt): zy_panel=rgb20s for its panel, which also names this
 * profile on the kernel's line (boot-prelude.cmd), and zy_board=rgb20s for
 * its motor (plastron's board/r36s/overlays/).
 *
 * So everything here is the R36S's (src/device/r36s_profile.c says why each
 * is so) but its names, its keys as its case prints them (rgb20s_buttons.h:
 * FN a crescent), its motor, its GPIO lines, the OTG port's 5 V and its drawing
 * (rgb20s_model.c), and tools/devices-check.c holds the rest to the
 * R36S's. */
#include "profile.h"
#include "pwron_chips.h"
#include "rgb20s_buttons.h"
#include "../i18n_ids.h"   /* S_XFER_CABLE_A_TO_C */
#include "r36s_input.h"
#include "rgb20s_gpio.h"
#include "r36s_levels.h"     /* R36S_BOOST_VOL_CELLS */
#include "../sidelights.h"   /* LP_BAR ... */
#include "rk3326_rate.h"

/* The R36S's core options (src/device/r36s_coreopts.c), in its image */
extern const dev_default dev_coreopts_r36s[];

const device_profile device_profile_rgb20s = {
	.id = "rgb20s",
	.name = "Powkiddy RGB20S",
	.short_name = "RGB20S",
	.kernel = "ROCKNIX",
	.userdata = "r36s",
	.boot_label = "R36SBOOT",
	.screen = {
		/* 640x480 as it scans (its panel's first mode in both its trees).
		 * Its glass: 3.5 in at 4:3, as the R36S's; its tree's panel
		 * description says 52 x 70 mm, the R36S's two */
		.panel_w = 640, .panel_h = 480, .turn = 0,
		.active_w_mm = 70.0f, .active_h_mm = 52.5f,
		.aspect_w = 4, .aspect_h = 3,
		.still = true,
	},
	.chords = {
		.bright = DEV_BRIGHT_MENU_VOL,
		.menu_on_release = true,
		.lr2_taps = false,
		.home_chord = true,
		.battery_chord = false,
		.stick_dpad = true,
	},
	.input = R36S_INPUT,
	.sdl_pad = R36S_SDL_PAD,
	.buttons = rgb20s_buttons,
	.n_buttons = (int)(sizeof rgb20s_buttons / sizeof rgb20s_buttons[0]),
	.model = &td_model_rgb20s,
	.bluetooth = false,
	.gpu_shaders = true,
	.gpu_frames = true,
	.coreopts = dev_coreopts_r36s,
	.rate30 = RK3326_RATE30,
	/* One speaker, its slots between the sticks */
	.speaker_mono = true,
	.boost_vol_cells = R36S_BOOST_VOL_CELLS,
	/* A motor on PWM0, the joypad's force feedback once its board's
	 * overlay gives it the line (rgb20s_gpio.h). Tried in a game on a
	 * unit (Diatom, a Game Boy Color game that rumbles) */
	.rumble = true,
	.stick_gains = true,
	.player2 = true,
	.link_wifi = true,
	.link_cable = true,
	/* DC and OTG, each a USB-C port of its own on its bottom edge, the
	 * headphone jack between them */
	.usb_shared_port = true,
	/* The R36S's OTG port and its policy (r36s_profile.c says why). File
	 * Transfer on that port tried on a unit */
	.usb_port = { .host_default = true, .udc_peer = true, .cable_hint = S_XFER_CABLE_A_TO_C },
	/* Two card slots, the R36S's: TF1-OS on the right side (sdmmc, the
	 * system card) and TF2-GAME on the left (sdio), the words printed
	 * beside each. Its tree turns both on with the R36S's card-detect
	 * pins (gpio0 PA3, gpio3 PB6). Not yet tried with a card in TF2 */
	.card_slots = 2,
	.slot2_name = "TF2",
	.no_charge_limit = true,
	.screen_colors = true,
	/* One light, on the R36S's line (gpio2 PB5): its tree keeps that one
	 * and deletes the other, as it has only the one */
	.side_lights = (1u << LP_BAR) | (1u << LP_LOW) | (1u << LP_DONE) | (1u << LP_CHEER),
	.one_light = true,
	/* A USB adapter on the OTG port, as the R36S takes one: no tree for it
	 * names a radio, and its listings say an external Wi-Fi module. Tried
	 * on a unit with an RTL8821CU, as a hotspot and joining a network */
	.wifi = DEV_WIFI_ADAPTER,
	.pwron = &PWRON_RK817,
	.thermal_zones = rgb20s_zones,
	.throttle = DEV_THROTTLE_PX30(85),
	.batt_empty_mv = 0,
	.gpio = RGB20S_GPIO,
	.n_gpio = (int)(sizeof RGB20S_GPIO / sizeof RGB20S_GPIO[0]),
	/* The port's 5 V: the fixed one its board's overlay gives the OTG
	 * controller as vbus-supply, with no switch (board-rgb20s.dts) */
	.usb_5v = "vbus_otg",
};
