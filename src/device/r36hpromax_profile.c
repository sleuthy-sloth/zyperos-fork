/* SPDX-License-Identifier: GPL-3.0-only */
/* The R36H Pro Max as a profile (src/device/profile.h): the R36S's board in
 * a landscape case of its own with a 4.2 in screen, an FN key on its top
 * edge and Wi-Fi inside, so the R36S's image carries it (config/handhelds:
 * "r36hpromax r36s"). Its board, HL-R45H-V22, has the R36S's keys, sticks,
 * sound, card slots and USB on the same pins; what is its own is its panel,
 * FN's pin, its Wi-Fi chip's power and its CPU's top step left off, all in
 * its two overlays. Its card lines (r36s-boot.txt): zy_panel=r45hv22,
 * zy_board=r45hv22 (plastron's board/r36s/overlays/) and
 * zy_handheld=r36hpromax for this profile.
 *
 * So everything here is the R36S's (src/device/r36s_profile.c says why each
 * is so) but its names, its screen, its keys as its case has them
 * (r36hpromax_buttons.h), its Wi-Fi and its drawing, and
 * tools/devices-check.c holds the rest to the R36S's. What was tried, on
 * gustavost3's unit: the screen, every key the tutorial asks for, both
 * sticks, the speaker, the headphones, brightness and Wi-Fi
 * (docs/devices/r36s.md, "The R36H Pro Max"). */
#include "profile.h"
#include "r36hpromax_buttons.h"
#include "r36hpromax_input.h"
#include "r36hpromax_gpio.h"
#include "pwron_chips.h"
#include "../i18n_ids.h"   /* S_XFER_CABLE_A_TO_C */
#include "r36s_levels.h"     /* R36S_BOOST_VOL_CELLS */
#include "../sidelights.h"   /* LP_BAR ... */

/* The R36S's core options (src/device/r36s_coreopts.c), in its image */
extern const dev_default dev_coreopts_r36s[];

const device_profile device_profile_r36hpromax = {
	.id = "r36hpromax",
	.name = "R36H Pro Max",
	.short_name = "R36H Pro Max",
	.kernel = "ROCKNIX",
	.userdata = "r36s",
	.boot_label = "R36SBOOT",
	.screen = {
		/* 1024x768 as it scans (its stock tree's panel, lit on a unit), 4.2
		 * in at 4:3 by its listings: 85.3 x 64.0 by its diagonal. A photo of
		 * one held straight on makes it 84.5 across, by the body's 172 */
		.panel_w = 1024, .panel_h = 768, .turn = 0,
		.active_w_mm = 85.3f, .active_h_mm = 64.0f,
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
	.input = R36HPROMAX_INPUT,
	.sdl_pad = R36HPROMAX_SDL_PAD,
	.buttons = r36hpromax_buttons,
	.n_buttons = (int)(sizeof r36hpromax_buttons / sizeof r36hpromax_buttons[0]),
	.model = &td_model_r36hpromax,
	.bluetooth = false,
	.gpu_shaders = true,
	.gpu_frames = true,
	.coreopts = dev_coreopts_r36s,
	/* One speaker path in the R36S's tree, which it boots; its case has two
	 * speakers, one under each stick */
	.speaker_mono = true,
	.boost_vol_cells = R36S_BOOST_VOL_CELLS,
	/* Its overlay names a motor's line, but the unit tried gave no
	 * vibration at any strength: on once one is felt */
	.rumble = false,
	.stick_gains = true,
	.player2 = true,
	.link_wifi = true,
	.link_cable = true,
	/* OTG and DC, each a USB-C port of its own on its bottom edge, as the
	 * R36S's two */
	.usb_shared_port = true,
	/* The R36S's OTG port and its policy (r36s_profile.c says why) */
	.usb_port = { .host_default = true, .udc_peer = true, .cable_hint = S_XFER_CABLE_A_TO_C },
	/* Two card slots, the R36S's: TF1-OS (sdmmc, the system card) and
	 * TF2-GAME (sdio), the words moulded beside each on its bottom edge.
	 * Not yet tried with a card in TF2 on one */
	.card_slots = 2,
	.slot2_name = "TF2",
	.pwron = &PWRON_RK817,
	.no_charge_limit = true,
	.screen_colors = true,
	/* The R36S's light line; its case has one light beside the glass. Its
	 * colours are not reported yet */
	.side_lights = (1u << LP_BAR) | (1u << LP_LOW) | (1u << LP_DONE) | (1u << LP_CHEER),
	.one_light = true,
	/* Inside: a Realtek 0bda:0179 (rtl8188eu) on the board's USB hub, which
	 * its overlay powers (LDO9, 3.3 V); it joined a network on a unit */
	.wifi = DEV_WIFI_BUILTIN,
	.thermal_zones = r36hpromax_zones,
	.throttle = DEV_THROTTLE_PX30(85),
	.batt_empty_mv = 0,
	.gpio = R36HPROMAX_GPIO,
	.n_gpio = (int)(sizeof R36HPROMAX_GPIO / sizeof R36HPROMAX_GPIO[0]),
	/* The port's 5 V: the R36S tree's vcc_host, its controller's
	 * vbus-supply */
	.usb_5v = "vcc_host",
};
