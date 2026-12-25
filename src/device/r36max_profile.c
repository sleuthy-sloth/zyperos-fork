/* SPDX-License-Identifier: GPL-3.0-only */
/* The XiFan R36Max as a profile (src/device/profile.h): a clone board the
 * R36S's image carries (config/handhelds: "r36max r36s"), the R36S's RK3326,
 * RK817, keys, sticks and card slots on the clone tree's pins, with a 4.0 in
 * square 720x720 panel and no built-in radio.
 *
 * Its stock trees are arkos4clone's rk3326-r36max-type{1,2,3}-linux.dts
 * (GPL-2.0+ OR MIT): Type 1's amplifier, Type 2's own panel lines and pwm0
 * backlight, Type 3's panel lines with the class D alone. The launcher wears
 * this one profile for all three; the boot names it from its clone board
 * (plastron's board/r36s/boot-prelude.cmd). Everything else is the R36S's
 * (src/device/r36s_profile.c says why each is so), and tools/devices-check.c
 * holds it to the R36S's. No drawing of its own yet: its model stays NULL
 * until photos and measures make one (docs/devices/r36max.md). */
#include "profile.h"
#include "pwron_chips.h"
#include "r36s_buttons.h"
#include "../i18n_ids.h"   /* S_XFER_CABLE_A_TO_C */
#include "r36s_input.h"
#include "r36max_gpio.h"
#include "r36s_levels.h"     /* R36S_BOOST_VOL_CELLS */
#include "../sidelights.h"   /* LP_BAR ... */

/* The R36S's core options (src/device/r36s_coreopts.c), in its image */
extern const dev_default dev_coreopts_r36s[];

const device_profile device_profile_r36max = {
	.id = "r36max",
	.name = "R36Max",
	.short_name = "R36Max",
	.kernel = "ROCKNIX",
	.userdata = "r36s",
	.boot_label = "R36SBOOT",
	.screen = {
		/* 720x720 as it scans (its stock trees' mode). Its glass: 4.0 in
		 * at 1:1, 71.8 mm a side by the diagonal, as the R36S Plus's and
		 * the R36 Ultra's; its stock tree's 153 x 85 mm is a 16:9
		 * template's */
		.panel_w = 720, .panel_h = 720, .turn = 0,
		.active_w_mm = 71.8f, .active_h_mm = 71.8f,
		.aspect_w = 1, .aspect_h = 1,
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
	.buttons = r36s_buttons,
	.n_buttons = (int)(sizeof r36s_buttons / sizeof r36s_buttons[0]),
	/* No drawing yet: the tutorial and Controls tab stay without one until
	 * r36max_model.c is made (docs/devices/r36max.md) */
	.model = NULL,
	.bluetooth = false,
	.gpu_shaders = true,
	.gpu_frames = true,
	.coreopts = dev_coreopts_r36s,
	.speaker_mono = true,
	.boost_vol_cells = R36S_BOOST_VOL_CELLS,
	.rumble = false,
	.stick_gains = true,
	.player2 = true,
	.link_wifi = true,
	.link_cable = true,
	.usb_shared_port = true,
	.usb_port = { .host_default = true, .udc_peer = true, .cable_hint = S_XFER_CABLE_A_TO_C },
	/* Two card slots: TF1-OS and TF-game, both on the clone tree's
	 * controllers, the second with card detect on gpio0 PA2 */
	.card_slots = 2,
	.slot2_name = "TF2",
	.no_charge_limit = true,
	.screen_colors = true,
	.side_lights = (1u << LP_BAR) | (1u << LP_LOW) | (1u << LP_DONE) | (1u << LP_CHEER),
	.one_light = true,
	/* No radio inside: a USB adapter on the OTG port, as on the R36S */
	.wifi = DEV_WIFI_ADAPTER,
	.pwron = &PWRON_RK817,
	.thermal_zones = r36s_zones,
	/* 85 C, the tree's: nobody measured this board's heat */
	.throttle = DEV_THROTTLE_PX30(85),
	.batt_empty_mv = 0,
	.gpio = R36MAX_GPIO,
	.n_gpio = (int)(sizeof R36MAX_GPIO / sizeof R36MAX_GPIO[0]),
	/* The port's 5 V: the clone tree's vcc_host switch, gpio3 PA4 */
	.usb_5v = "vcc_host",
};
