/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_RG35XXSP_USB_H
#define ZYPEROS_RG35XXSP_USB_H

/* The Anbernic RG35XX SP's USB-C cable, told apart the way the Brick's and the
 * Smart Pro S's are: by the link's one owner, plastron's usbrole (its board's
 * /etc/default/usbrole: ROLE=device, SUPPLY=axp20x-usb, LINK_GADGET).
 *
 * - The AXP717's VBUS (`axp20x-usb/online`, 1 while the port has power) says
 *   a cable is in, a charger or a computer. Its kernel has no role switch:
 *   the PHY follows the ID pin itself.
 * - The only tell of a computer is that it resets and configures a device.
 *   usbrole binds the gadget at each power-in and reads the controller's
 *   state: a host's reset, address or configuration within its probe's 3 s
 *   (UL_PROBE_MS) is a computer, kept bound for the player's answer; none is
 *   a charger, and it lets go. Its state line in /run/usbrole/link says
 *   which (src/linkowner.h, peer=).
 * - The launcher never writes the gadget's UDC file or soft_connect: every
 *   bind, unbind and fresh link is a request to usbrole (src/gadget.h, with
 *   an owner). Two writers on one controller met inside each other's
 *   writes on the Brick (2026-12-05).
 *
 * The bound gadget makes `usb0`'s carrier appear when a computer enumerates,
 * so the cable link below is VBUS and carrier: a wall charger gives VBUS
 * without carrier, a computer gives both.
 *
 * `rg35xxsp_usb_peer` maps the owner's word to the platform's, pure, so the
 * device check can walk it; `rg35xxsp_owner_peer` reads it from the owner's
 * folder. No SDL. */
#include <stdbool.h>
#include <stddef.h>

#include "../cableid.h"
#include "../linkowner.h"
#include "../usbpeer.h"

/* The link's owner's folder: plastron's usbrole's RUN_DIR */
#define RG35XXSP_LINK_OWNER "/run/usbrole"

/* What is on the port, as the owner's probe found it at this plug: a computer
 * configured the gadget it bound at the power-in, a charger never did; no
 * state line (usbrole not started yet) is nothing on the port */
static inline usb_peer rg35xxsp_usb_peer(bool have, const linkowner_state *st)
{
	if (!have) return USB_PEER_NONE;
	return st->peer == LINKOWNER_COMPUTER ? USB_PEER_COMPUTER
	     : st->peer == LINKOWNER_CHARGER ? USB_PEER_CHARGER : USB_PEER_NONE;
}

/* A computer on the cable, from the two facts the board gives: usb0's
 * carrier (the NCM gadget bound and the computer's link up) and the AXP717's
 * VBUS. The readings as read: 1 is 1, 0 is 0, -1 no file. */
static inline bool rg35xxsp_cable_attached(int carrier, int online)
{
	return carrier == 1 && online == 1;
}

/* The board's real files, and this device's plat_cable_link and
 * plat_cable_way: in src/device/rg35xxsp_usb.c, so the check links the code
 * the launcher runs rather than a copy. `rg35xxsp_usb_paths` is the check's
 * stub tree (NULL leaves a path as it is); the launcher never calls it. */
void rg35xxsp_usb_paths(const char *carrier, const char *online, const char *owner);
usb_peer rg35xxsp_owner_peer(linkowner_state *st, bool *have);
const char *rg35xxsp_owner_dir(void);
bool rg35xxsp_cable_attached_now(void);
const cable_id *plat_cable_id(void);   /* shared: platform.c */
bool plat_cable_link(char *addr, size_t n);
bool plat_cable_way(char *addr, size_t n);

#endif
