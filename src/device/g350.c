/* SPDX-License-Identifier: GPL-3.0-only */
/* The BatleXP G350: the GKD Pixel 2's device file (src/device/pixel2.c),
 * whose RK3326, RK817, Panfrost, PWM0 rumble motor and DRM handover it shares,
 * with what tells the two apart (docs/devices/g350.md):
 *
 * - its folder on the card, .userdata/g350;
 * - its keys and two sticks, its profile's table (src/device/g350_input.h):
 *   A on BTN_EAST, B on BTN_SOUTH, M (MENU) on BTN_MODE (gpio3 PC5), L2 and
 *   R2 plain keys, left stick as d-pad, right stick its own four, L3 and R3;
 * - headphone jack detection on (RK_JACK 1): gpio2 PC6 active-high (as in
 *   ROCKNIX's r3xs.dtsi; proven on hardware 2026-12-07 that gpio2-22 has
 *   pull-down and reads low unplugged), with mono speaker on RK817 SPKO (SPK)
 *   and 3.5 mm jack on HPOL/HPOR (HP);
 * - charging read from dc-charger (gpio0 PB3, RK_DC_ONLINE): proven on
 *   hardware 2026-12-07 that the single USB-C port feeds an external charger
 *   IC (dc-charger/online=1 while rk817-charger/online=0 and in=0 V), an
 *   ME4057AN as the R36S's, so a charge that is over turns it off as there
 *   (RK_DC_ENDS_OFF);
 * - its levels (RK_LEVELS_H, src/device/g350_levels.h): SPK 0..97, HP 7..188
 *   (HP_ATT_TOP tuned by ear on hardware) and backlight ladder;
 * - single top USB-C port defaulting to cold device mode (0 V) with
 *   demand-driven sticky host mode (board/g350's etc/default/usbrole:
 *   ROLE=demand with SUPPLY=dc-charger and LINK_GADGET; u2phy_otg disabled
 *   because ID is grounded on the PCB), its policy in g350_profile.c's
 *   usb_port (host_demand, S_XFER_CABLE_A_TO_C) and gadget link owned by
 *   usbrole via RK_LINK_OWNER.
 *
 * Its panel scans 640x480 landscape, so pixel2.c's panel_turn (derived from
 * mode.h > mode.w) is automatically 0 here. */
#define RK_ID            "g350"
#define RK_DC_ONLINE     "/sys/class/power_supply/dc-charger/online"
#define RK_LINK_OWNER    "/run/usbrole"
#define RK_LEVELS_H      "g350_levels.h"
#define RK_JACK          1
#define RK_DC_ENDS_OFF   1

#include "pixel2.c"

/* ---- the USB-C port -------------------------------------------------------
 *
 * Cold device default with demand-driven sticky host mode (yielding to device
 * on incoming dc-charger power or automatically dropping back to cold device
 * when a plugged-in USB accessory is removed), its policy in its profile
 * (g350_profile.c's usb_port, src/usbport.h's usbport_of): plat_usb_port is
 * the default's. */
