/* SPDX-License-Identifier: GPL-3.0-only */
/* The R36S as a profile (src/device/profile.h): a start, for volunteers to
 * take further (docs/devices/r36s.md says what is tried and what is not).
 * The Pixel 2's chip, the RK3326, with its Mali-G31, and the same RK817 for
 * power and sound; a 3.5 in 640x480 panel that scans as it is seen, not
 * turned (ROCKNIX's R36S panel mode is 640x480, and its device tree turns
 * nothing); two sticks; and no radio of its own (rocknix.org's R35S/R36S
 * page: "Connectivity: None").
 *
 * FN is the launcher's MENU, a round key with the word printed over it:
 * the Pixel 2's FUNCTION, seen when it is let go, and brightness is FN with
 * a volume key, as the R36S has no keys of its own for it. It has one light,
 * red or green, which MENU > Side Lights sets for the parts a colour can
 * say (side_lights below); one light cannot flash the battery's four
 * levels, so L2 and R2 are plain keys. Its left stick moves as
 * the d-pad does on the launcher's screens (src/device/pixel2.c, its
 * stickpad), its right stick does nothing there, and its clicks are L3 and
 * R3, which the launcher names and draws; in a game Diatom gives the core
 * both sticks and both clicks. */
#include "profile.h"
#include "pwron_chips.h"
#include "r36s_buttons.h"   /* its keys and sensors, the R36S Plus's too */
#include "../i18n_ids.h"   /* S_XFER_CABLE_A_TO_C */
#include "r36s_input.h"
#include "r36s_gpio.h"
#include "r36s_levels.h"     /* R36S_BOOST_VOL_CELLS */
#include "../sidelights.h"   /* LP_BAR ... */
#include "rk3326_rate.h"

/* Its core options (src/device/r36s_coreopts.c), linked in its build alone */
extern const dev_default dev_coreopts_r36s[];

/* Everything but the screen and the Wi-Fi, the same on every R36S board:
 * the R36S's 640x480 and, as its panel_twin, a clone board's 720x720
 * (below) */
#define R36S_PROFILE \
	.id = "r36s", \
	.name = "R36S", \
	.short_name = "R36S", \
	/* ROCKNIX's RK3326 patches, its R36S device tree (from JELOS) */ \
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
	.input = R36S_INPUT, \
	.sdl_pad = R36S_SDL_PAD, \
	.buttons = r36s_buttons, \
	.n_buttons = (int)(sizeof r36s_buttons / sizeof r36s_buttons[0]), \
	.model = &td_model_r36s, \
	.bluetooth = false, \
	/* The Pixel 2's GPU and driver (Panfrost on the Mali-G31): the old \
	 * screens' pass and the GPU consoles as there, not yet tried on an \
	 * R36S */ \
	.gpu_shaders = true, \
	.gpu_frames = true, \
	.coreopts = dev_coreopts_r36s, \
	.rate30 = RK3326_RATE30, \
	.speaker_mono = true,   /* one speaker, between the d-pad and A B X Y */ \
	/* Four of the boost's 3 dB cells: 12 dB over its top is test.7's first \
	 * cell, as far as I want it (r36s_levels.h) */ \
	.boost_vol_cells = R36S_BOOST_VOL_CELLS, \
	/* None: ROCKNIX's R36S joypad sets no rumble and its tree has no \
	 * pwm-vibrator */ \
	.rumble = false, \
	/* rocknix-singleadc-joypad, the Pixel 2's driver, with its sticks' \
	 * gains in sysfs (src/stickcal.h) */ \
	.stick_gains = true, \
	/* NES Player 2, as the Pixel 2's: a phone on the handheld's own Wi-Fi \
	 * (the hotspot, on a USB Wi-Fi adapter that can make one), or a \
	 * computer on the cable, the port held for it as File Transfer holds it \
	 * (src/usbport.h). Not tried on an R36S yet */ \
	.player2 = true, \
	/* The Game Boy's Link Cable: the in-game row (link_wifi, which also \
	 * lets a USB Wi-Fi adapter carry it, as the Pixel 2's) and one USB-C \
	 * cable with a Pixel 2 (link_cable). Its OTG port is a host from the \
	 * boot on (ROLE=host), so on the cable it always gives the power and \
	 * joins, and the Pixel 2 is the gadget that hosts at its own cable \
	 * address (link.h). Tried with a Pixel 2 on the cable (2026-12-02: two \
	 * games of 5 and 15 minutes); over an adapter's Wi-Fi not yet. Two \
	 * R36Ses have no cable link: neither port is ever the gadget. */ \
	.link_wifi = true, \
	.link_cable = true, \
	/* Its OTG port is for the computer and accessories alike; its DC port \
	 * charges */ \
	.usb_shared_port = true, \
	/* Two card slots: TF1-OS (sdmmc, mmc0, the system card) and TF2-GAME \
	 * (sdio, mmc1), each with its own card-detect pin (TF2's gpio3 PB6, \
	 * rk3326-gameconsole-r3xs.dtsi; plastron's r36s tree pins the mmc \
	 * aliases so TF2 is mmcblk1). The R36S Plus and the clone boards print \
	 * the same names. plastron's cardslot mounts TF2 (board/r36s's \
	 * /etc/default/cardslot) */ \
	.card_slots = 2, \
	.slot2_name = "TF2", \
	/* ...and it is a USB host by default, as ArkOS, dArkOSRE-R36 and \
	 * ArkOS4Clone have it: a USB Wi-Fi adapter (the R36S has no Wi-Fi of its \
	 * own) works on a plain USB-C to USB-A adapter with no question and no \
	 * setting, and it charges from its DC port. USB pads and drives would \
	 * need USB HID and usb-storage, which its kernel, the Pixel 2's \
	 * (board/px2/linux.config), leaves out on both. Its board agrees: the \
	 * OTG port's CC lines say "source" (test.2 fed a Mac that took the sink \
	 * side) and nothing reads an ID pin. plastron's usbrole holds it a host \
	 * (board/r36s's etc/default/usbrole, ROLE=host) and makes it a computer's \
	 * device only while File Transfer over the cable or the Link Cable holds \
	 * it. \
	 * \
	 * While it is held, a computer is what the computer did to the gadget, \
	 * the controller's state (udc_peer, src/udcpeer.h): its PHY's otg-port is \
	 * off in every tree it has and its RK817 reads no power there (test.3, \
	 * 2026-11-28). Each change is said in the log with the kernel's clock, to \
	 * read beside its lines (sd/r36s/device.sh). \
	 * \
	 * And File Transfer says which cable: a USB-A to USB-C one from the \
	 * computer, whose A end always gives power and never asks a C port's CC \
	 * lines (a USB-C to USB-C cable meets the R36S's "source" and the Mac \
	 * waits as a sink). docs/devices/r36s.md, "What the port can tell". */ \
	.usb_port = { .host_default = true, .udc_peer = true, .cable_hint = S_XFER_CABLE_A_TO_C }, \
	/* No Charge Limit: its DC port feeds a charger of its own, beside the \
	 * RK817's, and no line in its stock tree turns it off. With a charger \
	 * in, the RK817's charger says CHRG_OFF and its input reads 0 V while \
	 * the battery's current stops being negative (test.8, 2026-11-30), so the \
	 * RK817's limit holds nothing (docs/devices/r36s.md, "Charging") */ \
	.no_charge_limit = true, \
	/* The PX30 VOP's gamma table, as the Pixel 2's (the same display \
	 * block), not yet tried on an R36S */ \
	.screen_colors = true, \
	/* Its one light, red or green on one line (gpio2 PB5) and never dark, \
	 * shows what a colour can say: the charging (red, green when full), the \
	 * low battery's red flash, files moving and Done, the sparkle. Not \
	 * Battery Level's four steps or the volume's eight (docs/devices/ \
	 * r36s.md, "The light") */ \
	.side_lights = (1u << LP_BAR) | (1u << LP_LOW) | (1u << LP_DONE) | (1u << LP_CHEER), \
	/* ...on one LED of two colours: LED Lights' Color where its tree names them */ \
	.one_light = true, \
	.pwron = &PWRON_RK817, \
	.thermal_zones = r36s_zones, \
	/* None until a real R36S's cutoff is measured: ROCKNIX's battery table \
	 * for it (rk3326-gameconsole-r3xs.dtsi, the BSP's curve) puts 3.38 V at \
	 * 20%, under the design minimum its trees give (3.50 V in its 20260901 \
	 * release, 3.40 V since), so the Pixel 2's 3.45 V would power it off \
	 * with a fifth of the battery left. The level's rule alone. */ \
	.batt_empty_mv = 0, \
	.gpio = R36S_GPIO, \
	.n_gpio = (int)(sizeof R36S_GPIO / sizeof R36S_GPIO[0]), \
	/* The port's 5 V: a GPIO 5 V switch, the controller's vbus-supply (rk3326-gameconsole-r36s-zyperos.dts) */ \
	.usb_5v = "vcc_host"

/* The 720x720 board's, below */
static const device_profile device_profile_r36s_720;

const device_profile device_profile_r36s = {
	R36S_PROFILE,
	.screen = {
		/* 640x480 as it scans. Its glass: 3.5 in at 4:3. ROCKNIX's mode
		 * says 52 x 70 mm, the two the other way round. */
		.panel_w = 640, .panel_h = 480, .turn = 0,
		.active_w_mm = 70.0f, .active_h_mm = 52.5f,
		.aspect_w = 4, .aspect_h = 3,
		.still = true,
	},
	/* A USB adapter on the OTG port, as the Pixel 2 takes one (docs/devices/
	 * r36s.md, "Wi-Fi"). Most boards have no radio of their own; some, the
	 * R36S-V22 for one, have an RTL8723BU soldered on the OTG port's own USB
	 * lines, which the system sees as an adapter in that port (rtl8xxxu,
	 * rtlwifi/rtl8723bu_nic.bin), so the answer is the same for both */
	.wifi = DEV_WIFI_ADAPTER,
	/* 90 C, not the tree's 85: at full load it passes 85 C in about two and
	 * a half minutes, and its CPU then runs slower about half of the time */
	.throttle = DEV_THROTTLE_PX30(90),
	.panel_twin = &device_profile_r36s_720,
};

/* A clone board's 720x720, the R36 Ultra's (zy_clone=ultrav1 or ultrav2):
 * the clone tree with its board's overlay, which names no other handheld,
 * so the boot wears the R36S and its panel picks this screen
 * (plat_profile_panel). 720x720 as it scans (both its stock trees' mode);
 * its glass 4.0 in at 1:1 by its listings, 71.8 mm a side by the diagonal,
 * the R36S Plus's (its stock trees' 153 x 85 mm is another panel's, as the
 * Plus's is). Square, so its canvas is the Plus's, not the R36S's 4:3: the
 * launcher lays out again when it wears this (src/device/pixel2.c), where
 * the R36S's canvas went on it at 720x540 with a band above and below. Its
 * board's own beside the screen: its Wi-Fi and Slow Down At's default
 * (below) */
static const device_profile device_profile_r36s_720 = {
	R36S_PROFILE,
	.screen = {
		.panel_w = 720, .panel_h = 720, .turn = 0,
		.active_w_mm = 71.8f, .active_h_mm = 71.8f,
		.aspect_w = 1, .aspect_h = 1,
		.still = true,
	},
	/* Wi-Fi inside: the R36 Ultra's RK915 on its sdio, which both its
	 * overlays turn on (docs/devices/r36s.md, "Built-in Wi-Fi"), so its
	 * words say "connect in MENU", not "plug in an adapter" (emptyhome.c,
	 * dl_screen.c). The only 720x720 board the card runs as the R36S;
	 * another one gets its own row in tools/devices-check.c */
	.wifi = DEV_WIFI_BUILTIN,
	/* 85 C, the tree's: the R36S's 90 was measured on an R36S, and nobody
	 * measured this board's heat */
	.throttle = DEV_THROTTLE_PX30(85),
};
