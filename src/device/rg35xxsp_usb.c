/* SPDX-License-Identifier: GPL-3.0-only */
/* The RG35XX SP's USB-C cable, as the board states it (rg35xxsp_usb.h): the
 * AXP717's VBUS, the link's owner's word on what is on the port (usbrole's
 * /run/usbrole/link), and this device's plat_cable_link and plat_cable_way.
 * No SDL, so check-rg35xxsp-cable links this file and calls the same
 * functions the launcher runs, against a stub sysfs tree and a stub owner's
 * folder. */
#include "rg35xxsp_usb.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CABLE_ADDR     (plat_cable_id()->addr)   /* its own (cableid.h) */
#define CABLE_CARRIER  "/sys/class/net/usb0/carrier"
#define CABLE_ONLINE   "/sys/class/power_supply/axp20x-usb/online"

static const char *carrier_path = CABLE_CARRIER;
static const char *online_path  = CABLE_ONLINE;
static const char *owner_dir    = RG35XXSP_LINK_OWNER;

/* The check's stub tree. NULL leaves the real path; the launcher never asks. */
void rg35xxsp_usb_paths(const char *carrier, const char *online, const char *owner)
{
	if (carrier) carrier_path = carrier;
	if (online) online_path = online;
	if (owner) owner_dir = owner;
}

/* The owner's folder, for the launcher's requests (src/gadget.h's owner) */
const char *rg35xxsp_owner_dir(void)
{
	return owner_dir;
}

/* A small file's first number, -1 without it (a name of its own: pixel2.c's
 * read_int is in the same translation unit when rg35xxsp.c includes this) */
static int usb_read_int(const char *path)
{
	char buf[16];
	ssize_t n;
	int fd;

	if ((fd = open(path, O_RDONLY | O_CLOEXEC)) < 0) return -1;
	n = read(fd, buf, sizeof buf - 1);
	close(fd);
	if (n <= 0) return -1;
	buf[n] = 0;
	return atoi(buf);
}

/* What is on the port, as the link's owner's probe found it at this plug
 * (rg35xxsp_usb_peer): its state line read whole, *st and *have for the
 * caller's log and Developer Mode's link */
usb_peer rg35xxsp_owner_peer(linkowner_state *st, bool *have)
{
	*have = linkowner_read(owner_dir, st);
	return rg35xxsp_usb_peer(*have, st);
}

/* A computer on the cable: usb0's carrier (the gadget bound and the
 * computer's link up) and the AXP717's VBUS. A charger gives the power and
 * never the carrier. */
bool rg35xxsp_cable_attached_now(void)
{
	return rg35xxsp_cable_attached(usb_read_int(carrier_path), usb_read_int(online_path));
}

/* Files over the cable: the unit's own address, as S40usbgadget and
 * cable_netdev_up give it to usb0, the computer's beside it from udhcpd */
bool plat_cable_link(char *addr, size_t n)
{
	if (!rg35xxsp_cable_attached_now()) return false;
	if (addr && n) snprintf(addr, n, "%s", CABLE_ADDR);
	return true;
}

/* The way File Transfer goes (MENU's row and the screen it opens): the
 * computer the owner's probe found on the cable, not its link, as on the
 * Brick. The link is off until something asks for it: after Charge Only, or
 * a question closed, picked by the link, USB File Transfer's Web Portal
 * opened as Wi-Fi File Transfer with a computer on the cable (#257). */
bool plat_cable_way(char *addr, size_t n)
{
	linkowner_state st;
	bool have;

	if (rg35xxsp_owner_peer(&st, &have) != USB_PEER_COMPUTER) return false;
	if (addr && n) snprintf(addr, n, "%s", CABLE_ADDR);
	return true;
}
