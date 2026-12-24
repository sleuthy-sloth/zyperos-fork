/* SPDX-License-Identifier: GPL-3.0-only */
/* The USB port's policy: what the port is when nothing holds it, how its far
 * end is told apart while something does, and a word about the cable. Each
 * device's platform file may give its own (plat_usb_port); the default, in
 * platform_default.c, is a port that is a USB device first, whose PHY tells a computer
 * by itself, and that gets the computer question at a plug: usblink.h's.
 *
 * A port that is a host by default (host_default) powers what is plugged
 * into it from the start, a USB Wi-Fi adapter or a DAC, with no question and
 * no setting, and becomes a computer's USB device only while a screen holds
 * it for one (usbport_hold): File Transfer over the cable, and the Link
 * Cable's ends, through usblink_for_transfer and usblink_after_transfer.
 * plastron's usbrole switches the role: with ROLE=host in its defaults it
 * yields to the launcher's request in /run/usbrole/device while the
 * launcher that wrote it lives, and the controller's driver turns the port's
 * 5 V off before its device role (dwc2's conn_id_status_change: its
 * vbus-supply let go, then the device mode). The launcher asks for the link
 * once the role reads "device". At the close the link is let go first and
 * then the hold, and usbrole makes the port a host again, its 5 V on, once
 * the gadget controller says no computer's session is left (the link
 * unbound says "not attached"). A launcher that is gone (a crash) holds
 * nothing; the next one's start (usblink_port_start) drops what the last one
 * left, the hold and the link, so a restart comes back to host. Such a port
 * is never asked about at a plug: while nothing holds it, usbport_peer says
 * it cannot tell.
 *
 * To give a device such a port: ROLE=host in its board's
 * rootfs-overlay/etc/default/usbrole, and its profile's usb_port
 * (src/device/profile.h) with host_default, udc_peer for a held port whose
 * PHY cannot tell a computer and, if it wants one, a line about the cable
 * (see src/device/r36s_profile.c). No shared file changes. The profile is
 * where it lives so that desk mode wears it with the rest of the device
 * (src/device/deskcable.h). */
#ifndef USBPORT_H
#define USBPORT_H

#include <stdbool.h>

#include "i18n_ids.h"
#include "usbpeer.h"

typedef struct {
	/* A USB host unless a screen holds it for a computer (above) */
	bool     host_default;
	/* The far end while it is held, in place of the platform's own reading
	 * (plat_usb_peer); NULL: the platform's own */
	usb_peer (*peer)(void);
	/* A line on File Transfer's way in over the cable about which cable to
	 * use, 0 for none */
	str_id   cable_hint;
	/* Cold device default (0 V), with demand-driven sticky host mode (ROLE=demand) */
	bool     host_demand;
} usb_port;

/* The device's port: the default (platform_default.c) is its profile's
 * (usbport_of); desk mode's is the worn profile's with its stand-in cable */
const usb_port *plat_usb_port(void);   /* optional: the profile's */
struct device_profile;
/* The port a profile's usb_port says (src/device/profile.h): a device
 * first, no peer of its own and no cable line for a profile that says
 * nothing, or NULL */
const usb_port *usbport_of(const struct device_profile *p);

/* How long usbport_hold(true) waits for usbrole to make the port a device
 * before the link is asked for anyway (its pull-up waits for the device role
 * in the controller's driver, so nothing reaches the cable before it) */
#define USBPORT_ROLE_WAIT_MS 1500u

/* Hold the port for a computer (on) or let it go (off). Nothing on a port
 * that is not a host by default. On one that is, the request for usbrole
 * written whole (beside it, then renamed) with this process's id, and the
 * role switch waited on until it reads "device" (USBPORT_ROLE_WAIT_MS at
 * most); or the request removed. Said in the log at each change. */
void usbport_hold(bool on);
/* Whether the port is held now */
bool usbport_held(void);
/* The hold handed on, at the next usbport_hold(false), to the process that
 * started this launcher (launch.sh) instead of let go: Flash Drive's way in
 * from File Transfer over the cable (usbdrive_screen.c's usb_drive), where
 * launch.sh becomes plastron's usbdrive in place (exec) once this launcher
 * ends, and usbdrive keeps the port a computer's USB device until the card
 * is back, then lets it go (its hostport.h). Asked before File Transfer
 * closes: its close lets the link go first, then hands the hold on, the
 * request written whole with the parent's id, so usbrole keeps the port a
 * device all the way. Nothing on a port that nothing holds. */
void usbport_hand_over(void);
/* SSH over USB (Developer Mode's switch, src/devmode.h): the port kept for a
 * computer while the handheld is on, not only while a screen holds it. The
 * request is written with the id of the process that started this launcher
 * (launch.sh), which lives from the start to the power-off, so the port stays
 * a device through a port (the launcher leaves for it), a launcher's restart
 * and a crash; a power-off empties /run, and the next start keeps it again
 * from the setting. A screen's hold and let-go (usbport_hold) change nothing
 * while it is kept; Flash Drive's hand-over (usbport_hand_over) still hands
 * it on, and usbdrive lets it go at its end, and the launcher that comes
 * after keeps it again. Off: let go, unless a screen holds it now (then that
 * hold stays, by this launcher's id). Nothing on a port that is not a host by
 * default: the Pixel 2's is a device already. Said in the log. */
void usbport_keep(bool on);
/* Whether the port is kept for SSH over USB now */
bool usbport_kept(void);
/* At the launcher's start, before usbport_reset: the hold launch.sh's id
 * has on the port (SSH over USB, kept by a launcher before this one) taken
 * as this launcher's own, so a restart does not make the port a host for a
 * moment. True when there was one. */
bool usbport_keep_found(void);
/* Whether File Transfer over the cable asks Web Portal or Flash Drive, the
 * question MENU's row asks elsewhere (DESIGN.md 11.18), in its way in's
 * place: on a port that is a host by default, where no plug question can and
 * no computer is seen before File Transfer holds the port, with usbdrive in
 * the image (`drive`), over the cable, before anyone came in (`met`: a
 * browser's PIN or SSH, which the drive would cut off), once a computer
 * configured the link (`configured`: the moment ZyperOS knows a computer is
 * there; with none, the drive would wait for one that never comes) */
bool usbport_xfer_ask(bool drive, bool cable, bool met, bool configured);
/* Whether MENU > USB File Transfer asks Web Portal or Flash Drive first
 * (DESIGN.md 11.18): on a port that tells a computer by itself (its plug
 * question offers Flash Drive too; on a port that is a host by default File
 * Transfer asks, usbport_xfer_ask), with usbdrive in the image (`drive`), a computer on
 * the cable (`computer`: not a charger, nothing, or a phone's tethering),
 * and File Transfer not on behind the shelf (`xfer_on`: its row opens it
 * again, as it always did). Otherwise the row opens File Transfer. */
bool usbport_drive_ask(bool drive, bool computer, bool xfer_on);
/* Whether File Transfer goes over the cable: MENU's one row for it and the
 * screen that row opens (main.c's xfer_link_up, xfer_screen.c's xs_open),
 * with the cable a way now (`cable`, plat_cable_way) and Wi-Fi on a network
 * (`wifi_net`). The cable, while it is a way - but on a port that is a host
 * by default and that nothing holds, a free port is only taken for a
 * computer's cable (no computer can be seen there, above), because Wi-Fi
 * used to come only through that port: an adapter in it, or a chip on its
 * lines. Wi-Fi of the board's own beside the port (an RK915 on the sdio, the
 * R36 Ultra's) leaves the port free with Wi-Fi up, and the row said USB File
 * Transfer with the handheld on a network, Wi-Fi File Transfer nowhere. So
 * there a network makes it Wi-Fi's, as on the Brick with no computer seen;
 * with none, the cable's. A port File Transfer holds stays the cable's. */
bool usbport_cable_first(bool cable, bool wifi_net);
/* At the launcher's start: a hold a launcher before this one left (a crash)
 * removed. Whether there was one. */
bool usbport_reset(void);
/* What is on the port, for plat_usb_peer: on a host-by-default port that
 * nothing holds, USB_PEER_UNKNOWN (no question at a plug, and Developer
 * Mode's link left alone); else the port's peer, or USB_PEER_UNKNOWN with
 * none */
usb_peer usbport_peer(void);
/* A held port's far end from the gadget controller's state alone
 * (udcpeer.h), for a port whose PHY reads no ID pin and no B session: a
 * usb_port's peer. Each change of the state or of the answer said in the
 * log with why, with the kernel's clock to read beside its lines. */
usb_peer usbport_udc_peer(void);
/* Whether the port is free for a computer's cable: no USB device on its bus
 * but the controller's own root hub (a Wi-Fi adapter or a DAC on it means
 * the cable cannot be a computer's now) */
bool usbport_free(void);
/* The folders, for a check (NULL keeps one): usbrole's run folder
 * (/run/usbrole), the USB bus's devices (/sys/bus/usb/devices), the role
 * switches (/sys/class/usb_role) and the gadget controllers
 * (/sys/class/udc) */
void usbport_set_dirs(const char *run_dir, const char *bus_dir, const char *role_dir,
                      const char *udc_dir);

#endif
