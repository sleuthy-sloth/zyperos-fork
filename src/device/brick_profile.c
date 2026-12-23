/* SPDX-License-Identifier: GPL-3.0-only */
/* The TrimUI Brick (TG3040) as a profile (src/device/profile.h). Its glass:
 * 3.2 in at 1024x768, 65.0 x 48.8 mm. Its own handheld beside the
 * tutorial's lessons and on the Controls tab (src/device/brick_model.c). */
#include "profile.h"
#include "pwron_chips.h"
#include "try_rec.h"
#include "brick_input.h"
#include "brick_gpio.h"
#include "brick_buttons.h"
#include "../sidelights.h"   /* LIGHTS_ALL */
#include "../fnswitch.h"    /* FNS_MUTE */

/* Its core options (src/device/brick_coreopts.c), linked in its build alone */
extern const dev_default dev_coreopts_brick[];

/* The A133's sensors as its device tree names their zones
 * (plastron/buildroot/board/brick/dts/sun50iw10p1-trimui-brick.dts): the
 * CPU's, whose trips slow the CPU at 58 and 63 C and power the Brick off at
 * 90 C, and the GPU's. Its third, the DDR's, is the memory's, not the chip's
 * to warn of. */
static const char *const brick_zones[] = { "cpu_thermal_zone", "gpu_thermal_zone", NULL };

const device_profile device_profile_brick = {
	.id = "brick",
	.name = "TrimUI Brick",
	.short_name = "Brick",
	/* Allwinner's Linux 4.9 for the A133 (plastron/THIRD-PARTY.md) */
	.kernel = "Allwinner",
	.userdata = "brick",
	.boot_label = "BRICKBOOT",
	.screen = {
		.panel_w = 1024, .panel_h = 768, .turn = 0,
		.active_w_mm = 65.0f, .active_h_mm = 48.8f,
		.aspect_w = 4, .aspect_h = 3,
		.still = false,
	},
	/* L2 and R2 as taps, both together the battery's level on its LEDs,
	 * which plastron's gauge drives (its board's /etc/default/gauge, kernel
	 * patch 0046), and MENU > Side Lights for them; and Home, MENU+START
	 * held a second: zyhome runs in its payload (src/device/brick_build.c).
	 * Both as on the Pixel 2 */
	.chords = { .bright = DEV_BRIGHT_KEYS, .lr2_taps = true, .home_chord = true, .battery_chord = true },
	.input = BRICK_INPUT,
	.sdl_pad = BRICK_SDL_PAD,
	.buttons = brick_buttons,
	.n_buttons = (int)(sizeof brick_buttons / sizeof brick_buttons[0]),
	.model = &td_model_brick,
	.bluetooth = true,
	/* The old screens' shaders and the GPU consoles on the GPU path (#312),
	 * tried on real Bricks in the test kits (the picture's way up fixed in
	 * #422) and on in releases from 1.1.0 (2026-11-21: a tester checked it
	 * on the Brick, and it was all good) */
	.gpu_shaders = true,
	.gpu_frames = true,
	/* The Pixel 2's, its rumble too, until a Brick's own are measured
	 * (src/device/brick_coreopts.c) */
	.coreopts = dev_coreopts_brick,
	.speaker_mono = false,
	/* The side switch, gpio243, 1 when down: Mute, as it always was, until
	 * MENU > System > FN Switch gives it another job */
	.fn_switch = true,
	.fn_switch_job = FNS_MUTE,
	/* PH3 (GPIO 227) on BLDO3: two testers felt kit v1.0.7-kit.1's
	 * Hardware Check buzz it (a white and a red Brick, 2026-11-20 and 21),
	 * so games run it, as a duty cycle (diatom/port/brick_motor.h) */
	.rumble = true,
	/* NES Player 2 on its own radio's hotspot (hostapd on the XR829,
	 * plastron's brick_defconfig) and on the USB cable to a computer
	 * (usb0, its own address, src/cableid.h). Not yet tried on a Brick
	 * (1.1.1's test images). */
	.player2 = true,
	/* The Link Cable over its own Wi-Fi, with a Brick or a Pixel 2, the
	 * same hotspot as Player 2's; and over one USB-C cable (link_cable).
	 * plastron's kernel has its USB host back as TrimUI's firmware has it
	 * (which powers USB-C sound dongles there: NextUI's issues 485, 715,
	 * 865): ehci0 and ohci0, the AXP2202's drivevbus, Allwinner's USB
	 * manager (kernel patches 0059 to 0061). The AXP2202's Type-C logic
	 * takes one side at each plug: where it took the source (a sink on the
	 * other end), usbrole lets the port be the host for that plug, so this
	 * one gives the power and joins; where it took the sink, the port is
	 * fed and this one hosts at its own cable address (link.h). Not tried
	 * on a Brick yet */
	.link_wifi = true,
	.link_cable = true,
	.usb_shared_port = false,
	.card_slots = 1,          /* one card slot */
	/* The A133's TCON has a gamma table, set through /dev/disp
	 * (src/panelgamma_sunxi.h), and its display engine a saturation */
	.screen_colors = true,
	/* Its LEDs as the Pixel 2's four lights show every part (DESIGN.md 11.27) */
	.side_lights = LIGHTS_ALL,
	/* RGB, with Color, Effect and Brightness at rest; no zones, since
	 * which LED is where is not seen on a unit yet */
	.rgb_lights = true,
	.wifi = DEV_WIFI_BUILTIN,
	.pwron = &PWRON_AXP717,
	.thermal_zones = brick_zones,
	/* 3.40 V, a careful guess, nothing measured: no cutoff is set or named
	 * for its battery (its kernel's axp2202_charger.c sets no power-off
	 * voltage and its device tree gives none; Allwinner's other AXP drivers
	 * default to 3.3 V), a 4.2 V cell whose own gauge reads its level */
	.batt_empty_mv = 3400,
	.gpio = BRICK_GPIO,
	.n_gpio = (int)(sizeof BRICK_GPIO / sizeof BRICK_GPIO[0]),
	/* The port's 5 V: the AXP2202's DRIVEVBUS (sun50iw10p1-trimui-brick.dts) */
	.usb_5v = "axp2202-drivevbus",
	.rec_systems = try_rec,
};
