/* SPDX-License-Identifier: GPL-3.0-only */
/* The TrimUI Smart Pro S (TG5050) as a profile (src/device/profile.h). An
 * Allwinner A523 (eight Cortex-A55, a Mali-G57) on a board of its own, in
 * the Smart Pro's body: TrimUI keeps its layout and its 4.96 in 720x1280
 * panel, mounted turned. Its own image (plastron's board/smartpros), its
 * kernel Allwinner's 5.15 for the A523 with its display on DRM, so its
 * platform layer and Diatom port are the GKD Pixel 2's KMS, GBM and EGL path
 * with its own parts (src/device/smartpros.c, diatom/port/smartpros.c).
 *
 * Facts from TrimUI's firmware 1.0.1 (20251218), its device tree and its
 * programs, unless a line says otherwise; nothing here is seen on a unit
 * yet. A feature is on when ZyperOS has what runs it on this board; the
 * rest stays off until it has. */
#include "profile.h"
#include "pwron_chips.h"
#include "try_rec.h"
#include "smartpros_input.h"
#include "smartpros_buttons.h"
#include "smartpros_gpio.h"
#include "../sidelights.h"   /* LIGHTS_ALL */
#include "../fnswitch.h"    /* FNS_MUTE */
#include "../i18n_ids.h"     /* S_LIGHTS_ZONE_CENTER ... */

extern const dev_default dev_coreopts_smartpros[];

/* The A523's sensors as its device tree names their zones (plastron's
 * board/smartpros dts, TrimUI's names): the big cores, the little ones, the
 * GPU */
static const char *const smartpros_zones[] = {
	"cpub_thermal_zone", "cpul_thermal_zone", "gpu_thermal_zone", NULL
};

/* LED Lights' zones (src/device/profile.h, light_zones), as its gauge file's
 * FRAME_ZONES names them */
static const dev_light_zone smartpros_zones_lit[] = {
	{ "center", S_LIGHTS_ZONE_CENTER },
	{ "left",   S_LIGHTS_ZONE_LEFT },
	{ "right",  S_LIGHTS_ZONE_RIGHT },
	{ NULL, 0 },
};

const device_profile device_profile_smartpros = {
	.id = "smartpros",
	.name = "TrimUI Smart Pro S",
	.short_name = "Smart Pro S",
	/* Allwinner's Linux 5.15 for the A523 (plastron/THIRD-PARTY.md) */
	.kernel = "Allwinner",
	.userdata = "smartpros",
	.boot_label = "SMARTSBOOT",
	.screen = {
		/* 720x1280 as it scans (TrimUI's tree: the panel's 720 x 1280
		 * on DSI1), mounted turned as the Smart Pro's, in the same body:
		 * 270, the Pixel 2's way (src/device/pixel2.c turns a portrait
		 * panel by -90). TrimUI's start script turns its DRM output a
		 * quarter (card0-DSI-1/rotate 1); which way is to see on a unit.
		 * The glass: 4.96 in at 16:9, the Smart Pro's */
		.panel_w = 720, .panel_h = 1280, .turn = 270,
		.active_w_mm = 109.8f, .active_h_mm = 61.8f,
		.aspect_w = 16, .aspect_h = 9,
		.still = false,
	},
	/* The Smart Pro's chords: no brightness keys, so MENU with a volume
	 * key, MENU seen when let go. L2 and R2 keys of their own, so together
	 * they are the battery on its LEDs (plastron's gauge), as on the Smart
	 * Pro. Home on MENU+START held and on HOME, a key of its own, as on the
	 * Brick Pro (zyhome reads both); the left stick moves as the d-pad,
	 * which the pages say by L3 */
	.chords = {
		.bright = DEV_BRIGHT_MENU_VOL,
		.menu_on_release = true,
		.lr2_taps = true,
		.battery_chord = true,
		.home_chord = true,
		.home_key = true,
		.stick_dpad = true,
	},
	.input = SMARTPROS_INPUT,
	.sdl_pad = SMARTPROS_SDL_PAD,
	.buttons = smartpros_buttons,
	.n_buttons = (int)(sizeof smartpros_buttons / sizeof smartpros_buttons[0]),
	.model = &td_model_smartpros,
	/* Its AIC8800's Bluetooth, on UART1 beside its Wi-Fi on SDIO: BlueZ
	 * attaches it (plastron's board/smartpros init.d/bluetooth, hciattach's
	 * aic type), for headsets and pads as on the Brick */
	.bluetooth = true,
	/* The GPU path, Diatom's GLES on the Mali-G57 (ARM's own driver, which
	 * the installer puts on the card) */
	.gpu_shaders = true,
	.gpu_frames = true,
	/* Its motor's options: the N64's Rumble Pak, PrBoom's rumble
	 * (src/device/smartpros_coreopts.c) */
	.coreopts = dev_coreopts_smartpros,
	/* Two speakers on the codec's line out, one amplifier (TrimUI's tree:
	 * LINEOUTL and LINEOUTR, PH6) */
	.speaker_mono = false,
	/* The FN switch, PL11 (gpio-keys' SW_TABLET_MODE, plastron's
	 * board/smartpros dts), read by its node (src/device/smartpros.c,
	 * RK_FN_SW): its job is MENU > System > FN Switch's, Mute on a new card,
	 * as the Brick's switch has always muted. Which side is on is TrimUI's
	 * pin level, 1, not yet seen on a unit */
	.fn_switch = true,
	.fn_switch_job = FNS_MUTE,
	/* A PWM motor, PWM0 channel 7 (PK23), which the kernel's pwm-vibrator
	 * makes a force-feedback device of its own (plastron's board/smartpros
	 * dts), as TrimUI's tree has it: the launcher and Diatom run it as the
	 * Pixel 2's, whose motor is its pad's (src/device/pixel2.c,
	 * diatom/port/pixel2.c find it by what it reports) */
	.rumble = true,
	/* sppad's gain for each stick direction (tools/sppad.h), given by the
	 * calibration (src/device/sppad_sticks.c), as on the Smart Pro */
	.stick_gains = true,
	/* NES Player 2 on its own radio's hotspot (hostapd on its AIC8800,
	 * plastron's board/smartpros init.d/wpa_supplicant's radio) and on the
	 * USB cable to a computer (usb0, the Brick's gadget scripts), as on the
	 * Smart Pro, with p2d in its payload */
	.player2 = true,
	/* The Link Cable over its own Wi-Fi, the same hotspot as Player 2's.
	 * Not on the USB cable: its port's role is its Type-C chip's (HUSB311),
	 * which no driver of this system runs yet, so usbrole could never make
	 * it the host */
	.link_wifi = true,
	.link_cable = false,
	.usb_shared_port = false,
	.card_slots = 1,
	/* MENU > Display > Screen Colors and Night Mode on the display's own
	 * gamma table, the Pixel 2's way (src/panelgamma.h): the A523's display
	 * engine takes a GAMMA_LUT of 1024 entries, which panelgamma fills at its
	 * own size */
	.screen_colors = true,
	/* Its 17 LEDs on the LED controller (TrimUI's tree): the middle one and
	 * a ring of eight round each stick, which plastron's gauge draws as
	 * four lights, every part as the Smart Pro's (its board/smartpros
	 * gauge file, the frame of its kernel patch 0003) */
	.side_lights = LIGHTS_ALL,
	/* RGB, with Color, Effect and Brightness at rest; and its three places
	 * one by one, as its gauge file's FRAME_ZONES names them: the middle
	 * light (LED 0) and the rings round the left (1-8) and right (9-16)
	 * sticks, the order TrimUI's kernel fills its frames in */
	.rgb_lights = true,
	.light_zones = smartpros_zones_lit,
	.wifi = DEV_WIFI_BUILTIN,
	/* The GPIO lines its device tree names, for Developer Tools' GPIO page:
	 * the FN switch, the pads' and LEDs' power, the motor's line, the
	 * amplifier, the card, the panel and the AIC8800's (smartpros_gpio.h) */
	.gpio = SMARTPROS_GPIO,
	.n_gpio = (int)(sizeof SMARTPROS_GPIO / sizeof SMARTPROS_GPIO[0]),
	.pwron = &PWRON_AXP717,
	.thermal_zones = smartpros_zones,
	/* 3.40 V, the Smart Pro's: the same AXP2202 and a 4.2 V cell
	 * (TrimUI's tree: pmu_init_chgvol 4200), and TrimUI's U-Boot names a
	 * safe voltage of 3.4 V (charger0's pmu_safe_vol). Not measured */
	.batt_empty_mv = 3400,
	/* The port's 5 V: none in this image. Its tree keeps the USB-C port
	 * the gadget's alone (plastron's board/smartpros dts: usbc0's
	 * usb_port_type 0, the HUSB311 Type-C chip and the OTG port's host
	 * off), so nothing gives 5 V out. TrimUI's own tree gives the port's
	 * 5 V through the HUSB311's vbus-supply, usb0-vbus (PD8), with the OTG
	 * host's on the AXP2202's DRIVEVBUS (firmware 1.0.1): which one feeds
	 * the connector is to see on a unit once the host is on */
	.usb_5v = NULL,
	.rec_systems = try_rec,
};
