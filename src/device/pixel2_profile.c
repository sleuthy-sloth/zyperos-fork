/* SPDX-License-Identifier: GPL-3.0-only */
/* The GKD Pixel 2 as a profile (src/device/profile.h). Its 480x640 panel is
 * mounted turned, a quarter turn clockwise to the picture (src/device/
 * pixel2.c turns by -90), 48.8 x 36.6 mm of glass. MENU is the FUNCTION key,
 * a round cap with three dots, seen when it is let go; brightness is MENU
 * with a volume key, as it has no keys of its own; L2 and R2 are taps, so
 * that both together can show the battery on its four side lights. */
#include "profile.h"
#include "pwron_chips.h"
#include "pixel2_input.h"
#include "pixel2_gpio.h"
#include "pixel2_levels.h"   /* PX2_BATT_EMPTY_MV */
#include "../sidelights.h"   /* LIGHTS_ALL */

static const dev_button pixel2_buttons[] = {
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
	/* Round keys nearly as big as A B X Y, SE and ST engraved on them
	 * (design/tools/build-pixel2-model.py) */
	{ IN_SELECT, "SE",     DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	{ IN_START,  "ST",     DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	{ IN_MENU,   "MENU",   DEV_CAP_ROUND,    DEV_ICON_DOTS, 0 },
	{ IN_VOLUP,  "VOL+",   DEV_CAP_ROCKER,   DEV_ICON_NONE, 0 },
	{ IN_VOLDN,  "VOL-",   DEV_CAP_ROCKER,   DEV_ICON_NONE, 0 },
	{ IN_POWER,  "POWER",  DEV_CAP_PILL,     DEV_ICON_NONE, 0 },
};

/* The RK3326's two sensors as px30.dtsi names their zones: the CPU's and the
 * GPU's. Both slow their part at 70 and 85 C (src/heat.h). */
static const char *const pixel2_zones[] = { "soc-thermal", "gpu-thermal", NULL };

/* The systems it records (src/recsys.h): the ones drawn in 2D by a core on
 * the CPU, whose frames are small and which leave most of the RK3326 idle.
 * Measured on one (2026-12-22), a game recording against the same not: the
 * SNES, a game with its 3D chip too, and the Game Boy Advance, 60 frames a
 * second and full speed both ways, no frame and no sound dropped in five
 * recordings, the encoder a third of a core, 58% at most. The rest of the
 * list draw no larger a picture at no higher a rate, and were not each
 * measured. None whose core draws with the GPU (each frame would be read
 * back), and none that is known to need all four cores. */
static const char *const pixel2_rec[] = {
	"NES", "SFC", "GB", "GBC", "GBA", "SMS", "GG", "MD", "SG1000", "PCE", "SEGACD",
	"NEOGEO", "NEOCD", "NGP", "NGPC", "WS", "WSC", "A2600", "A5200", "A7800", "LYNX",
	"COLECO", "MSX2", "GW", "PKMINI", "ARCADE", "TIC80", "PICO8", NULL
};

const device_profile device_profile_pixel2 = {
	.id = "pixel2",
	.name = "GKD Pixel 2",
	.short_name = "Pixel 2",
	/* ROCKNIX's RK3326 patches, its Pixel 2 device tree */
	.kernel = "ROCKNIX",
	.userdata = "pixel2",
	.boot_label = "PX2BOOT",
	.screen = {
		.panel_w = 480, .panel_h = 640, .turn = 270,
		.active_w_mm = 48.8f, .active_h_mm = 36.6f,
		.aspect_w = 4, .aspect_h = 3,
		.still = true,
	},
	.chords = {
		.bright = DEV_BRIGHT_MENU_VOL,
		.menu_on_release = true,
		.lr2_taps = true,
		.home_chord = true,
		.battery_chord = true,
	},
	.input = PIXEL2_INPUT,
	.sdl_pad = PIXEL2_SDL_PAD,
	.buttons = pixel2_buttons,
	.n_buttons = (int)(sizeof pixel2_buttons / sizeof pixel2_buttons[0]),
	.model = &td_model_pixel2,
	.bluetooth = false,
	.gpu_shaders = true,
	.gpu_frames = true,
	.coreopts = dev_coreopts_pixel2,
	.speaker_mono = true,
	.rumble = true,   /* PWM0, the joypad's force feedback (diatom/port/rumble_evdev.c) */
	.player2 = true,
	.link_wifi = true,
	.link_cable = true,
	.usb_shared_port = true,
	.card_slots = 1,          /* one card slot */
	.screen_colors = true,
	/* Its four side lights show every part (DESIGN.md 11.27) */
	.side_lights = LIGHTS_ALL,
	.wifi = DEV_WIFI_ADAPTER,
	.pwron = &PWRON_RK817,
	.thermal_zones = pixel2_zones,
	.throttle = DEV_THROTTLE_PX30(85),
	/* 3.45 V: 50 mV over its battery's 3.40 V design minimum (pixel2_levels.h) */
	.batt_empty_mv = PX2_BATT_EMPTY_MV,
	.rec_systems = pixel2_rec,
	.gpio = PIXEL2_GPIO,
	.n_gpio = (int)(sizeof PIXEL2_GPIO / sizeof PIXEL2_GPIO[0]),
	/* The port's 5 V: its rk817's OTG_SWITCH, the controller's vbus-supply (rk3326s-gkd-pixel2.dts) */
	.usb_5v = "otg_switch",
};
