/* SPDX-License-Identifier: GPL-3.0-only */
/* The R36H as a profile (src/device/profile.h): the R36S's board in a
 * landscape case of its own, with no FN key, so the R36S's image carries it
 * (config/handhelds: "r36h r36s"). Its two boards, HL-R36H-V20 2024-05-18
 * and HL-R36H-V21 2024-11-18, have stock device trees that are the R36S's
 * (dArkOSen-R36S at 28f5427f7ae953ee6e813618705baf569fef0f27,
 * boot/dtb/r36s/<board>/rk3326-r36h-linux.dtb, against its R36S trees): the
 * V21's is board R36S-V21 2024-12-18 2544's but for its name and one line
 * of the BSP charger's, the V20's board R36S-V21 2024-12-18 2537's but for
 * its name and its battery's numbers. The keys, sticks, sound, card slots,
 * USB and panels are the same pins and parts, so its panel is one of the
 * R36S's (4 on a V20, 4v22 on a V21).
 *
 * So everything here is the R36S's (src/device/r36s_profile.c says why each
 * is so) but its names, its keys as its case has them (r36h_buttons.h: no
 * FN) and its drawing, and tools/devices-check.c holds the rest to the
 * R36S's. */
#include "profile.h"
#include "pwron_chips.h"
#include "r36h_buttons.h"
#include "r36h_input.h"
#include "r36s_gpio.h"
#include "../i18n_ids.h"   /* S_XFER_CABLE_A_TO_C */
#include "r36s_levels.h"     /* R36S_BOOST_VOL_CELLS */
#include "../sidelights.h"   /* LP_BAR ... */
#include "rk3326_rate.h"

/* The R36S's core options (src/device/r36s_coreopts.c), in its image */
extern const dev_default dev_coreopts_r36s[];

const device_profile device_profile_r36h = {
	.id = "r36h",
	.name = "R36H",
	.short_name = "R36H",
	.kernel = "ROCKNIX",
	.userdata = "r36s",
	.boot_label = "R36SBOOT",
	.screen = {
		/* The R36S's panels, 640x480 as they scan, 3.5 in at 4:3: a tester's
		 * HL-R36H-V21 shows ZyperOS's on panel 4v22 */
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
	.input = R36H_INPUT,
	.sdl_pad = R36H_SDL_PAD,
	.buttons = r36h_buttons,
	.n_buttons = (int)(sizeof r36h_buttons / sizeof r36h_buttons[0]),
	.model = &td_model_r36h,
	.bluetooth = false,
	.gpu_shaders = true,
	.gpu_frames = true,
	.coreopts = dev_coreopts_r36s,
	.rate30 = RK3326_RATE30,
	/* One speaker path in its trees, as the R36S's; its case has a grille
	 * at each end of the bottom edge */
	.speaker_mono = true,
	.boost_vol_cells = R36S_BOOST_VOL_CELLS,
	.rumble = false,
	.stick_gains = true,
	.player2 = true,
	.link_wifi = true,
	.link_cable = true,
	/* OTG and DC, each a USB-C port of its own, printed so on its bottom
	 * edge, as the R36S's two */
	.usb_shared_port = true,
	/* The R36S's OTG port and its policy (r36s_profile.c says why): the
	 * R36S's image holds it a host (its usbrole's ROLE=host), so the
	 * launcher must know it as one, and make it a computer's USB device
	 * only while File Transfer over the cable or the Link Cable holds it */
	.usb_port = { .host_default = true, .udc_peer = true, .cable_hint = S_XFER_CABLE_A_TO_C },
	/* Two card slots, the R36S's: TF1-OS (sdmmc, the system card) and
	 * TF2-GAME (sdio), the words printed beside each on its bottom edge.
	 * Both stock trees for its boards (dArkOSen-R36S at 28f5427f,
	 * boot/dtb/r36s/HL-R36H-V20 and HL-R36H-V21) turn both controllers on,
	 * with the R36S's card-detect pins: gpio0 PA3 for sdmmc, gpio3 PB6 for
	 * sdio. Its card runs the R36S's tree, so TF2 is mmcblk1 and the R36S's
	 * cardslot mounts it. Not yet tried with a card in TF2 on an R36H */
	.card_slots = 2,
	.slot2_name = "TF2",
	.no_charge_limit = true,
	.screen_colors = true,
	/* The V21's tree has the R36S V21's light line (the BSP charger's
	 * bat_low_gpio, gpio2 PB5); the V20's has none, as the R36S V12's.
	 * Not yet seen lit on an R36H */
	.side_lights = (1u << LP_BAR) | (1u << LP_LOW) | (1u << LP_DONE) | (1u << LP_CHEER),
	.one_light = true,
	/* No radio of its own (its trees have none); a USB adapter on the OTG
	 * port, as the R36S takes one */
	.wifi = DEV_WIFI_ADAPTER,
	.pwron = &PWRON_RK817,
	.thermal_zones = r36h_zones,
	.throttle = DEV_THROTTLE_PX30(85),
	.batt_empty_mv = 0,
	/* Its GPIO lines: the R36S's tree's, which it boots, the BTN_FN pin
	 * with no key on this case (r36s_gpio.h) */
	.gpio = R36H_GPIO,
	.n_gpio = (int)(sizeof R36H_GPIO / sizeof R36H_GPIO[0]),
	/* The port's 5 V: the R36S tree's vcc_host, its controller's
	 * vbus-supply */
	.usb_5v = "vcc_host",
};
