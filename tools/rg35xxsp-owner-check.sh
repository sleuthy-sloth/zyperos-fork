#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# check-usbowner's part for the Anbernic RG35XX SP: usbrole is the gadget's
# link's one owner there, and nothing else in its image writes the USB
# controller.
#
# Its kernel has no role switch (no driver in it registers one, no Allwinner
# otg manager): the PHY follows the ID pin itself. With only its power named
# in its usbrole defaults, usbrole found nothing to do and was started again
# every 10 s. Its board now holds the port a device for good in usbrole's eyes
# (ROLE=device) and names the gadget (LINK_GADGET), so usbrole runs the link
# alone (package/usbrole/src/link.h, ul_start, which its link-check holds);
# this holds the image and the launcher to that:
# 1. the board's defaults: ROLE=device, LINK_GADGET, the cable's power the
#    AXP717's USB input the launcher reads too, LINK_GADGET the gadget the
#    image's start script makes and the launcher names;
# 2. usbrole in the image (its defconfig), respawned by init (the inittab
#    the image takes), and building its link job;
# 3. no other writer: the start script binds nothing at boot where the board
#    names LINK_GADGET (Developer Mode told to usbrole instead), and Flash
#    Drive's usbdrive asks usbrole too: the board's own usbdrive facts name
#    usbrole's folder as the link's owner and the cable's power the launcher
#    reads;
# 4. the launcher (src/device/rg35xxsp.c) asks usbrole in its own folder and
#    gives its link an owner, so it never writes the gadget's UDC file;
# 5. the cable's network the launcher brings up is the one the image is set up
#    for: the unit's own address (src/cableid.h) and the udhcpd file the start
#    script writes. It gave usb0 the old fixed 10.42.0.1 and started udhcpd on
#    /etc/udhcpd.conf, which no image has had since each handheld has its own
#    address, so no computer got one and File Transfer's page never opened
#    over the cable. Up only on the player's answer, down when it is let go.
set -u
cd "$(dirname "$0")/.."
B=plastron/buildroot
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
code() { sed -e 's/^[[:space:]]*#.*//' "$1"; }
cdef() { sed -n "s|^#define $2 *\"\(.*\)\"\$|\1|p" "$1" | head -n 1; }

echo "the RG35XX SP's USB link's owner:"
# The overlays the image takes, in their order; a file from the last that has it
o=$(sed -n 's/^BR2_ROOTFS_OVERLAY="\(.*\)"$/\1/p' $B/board/rg35xxsp/rg35xxsp.config |
	tr ' ' '\n' | sed -n 's|^\$(BR2_EXTERNAL_PX2_PATH)/||p')
[ -n "$o" ] || bad "board/rg35xxsp/rg35xxsp.config names no rootfs overlay"
last() { # file under etc/: the image's copy, from the last overlay that has it
	f=
	for d in $o; do [ -f "$B/$d/$1" ] && f=$B/$d/$1; done
	echo "$f"
}

# 1. The defaults
df=$(last etc/default/usbrole)
[ "$df" = "$B/board/rg35xxsp/rootfs-overlay/etc/default/usbrole" ] &&
	ok "the image's /etc/default/usbrole is the SP's own (${df#$B/})" ||
	bad "the image's /etc/default/usbrole is '${df#$B/}', not board/rg35xxsp's"
key() { sed -n "s/^$1=//p" "$df" | tail -n 1; }
[ "$(key ROLE)" = device ] && [ -n "$(key LINK_GADGET)" ] &&
	ok "ROLE=device and LINK_GADGET: with no role switch, usbrole runs the link alone (ul_start), never a stop" ||
	bad "${df#$B/} lacks ROLE=device or LINK_GADGET: on this kernel, with no role switch, usbrole stops and is started again every 10 s"
online=$(cdef src/device/rg35xxsp_usb.c CABLE_ONLINE)
[ -n "$(key SUPPLY)" ] && [ "/sys/class/power_supply/$(key SUPPLY)/online" = "$online" ] &&
	ok "usbrole reads the cable's power where the launcher does ($online)" ||
	bad "${df#$B/}'s SUPPLY '$(key SUPPLY)' is not the power the launcher reads ('$online')"
sg=$(last etc/init.d/S40usbgadget)
made=$(sed -n 's/^GADGET=\(.*\)$/\1/p' "$sg" | head -n 1)
udc=$(cdef src/device/rg35xxsp.c GADGET_UDC)
[ -n "$made" ] && [ "$(key LINK_GADGET)" = "$made" ] && [ "$udc" = "$made/UDC" ] &&
	ok "usbrole owns the gadget the start script makes and the launcher names (LINK_GADGET=$made)" ||
	bad "LINK_GADGET '$(key LINK_GADGET)', the start script's '$made' (${sg#$B/}) and the launcher's '$udc' are not one gadget"
# None of the Pixel 2's FED_ keys, which cap an RK817 this board does not have
grep -q '^FED_' "$df" && bad "${df#$B/} has the Pixel 2's FED_ keys" ||
	ok "none of the Pixel 2's FED_ keys"

# 2. usbrole in the image, respawned, with its link job
grep -qx 'BR2_PACKAGE_USBROLE=y' $B/configs/rg35xxsp_defconfig &&
	ok "usbrole is in the image (configs/rg35xxsp_defconfig)" ||
	bad "configs/rg35xxsp_defconfig does not build usbrole"
it=$(last etc/inittab)
code "$it" | grep -qx '::respawn:/usr/sbin/usbrole' &&
	ok "init starts usbrole with respawn (${it#$B/})" ||
	bad "${it#$B/} does not respawn usbrole"
grep -q 'link\.c' $B/package/usbrole/usbrole.mk && grep -q 'linkio\.c' $B/package/usbrole/usbrole.mk &&
	ok "usbrole builds its link job (usbrole.mk: link.c, linkio.c)" ||
	bad "usbrole.mk does not build link.c and linkio.c"

# 3. No other writer of the controller
code "$sg" | grep -q 'link_owner=1' && code "$sg" | grep -q '"$link_owner" = 0' &&
	ok "the start script binds nothing at boot where the board names LINK_GADGET, and tells usbrole Developer Mode" ||
	bad "${sg#$B/} binds the gadget at boot whatever the board's LINK_GADGET: two writers of the controller"
uf=$B/board/rg35xxsp/usbdrive.h
if grep -Eq '^HAS_USBDRIVE=0([[:space:]]|$)' sd/rg35xxsp/device.sh; then
	ok "the card script runs no usbdrive (HAS_USBDRIVE=0)"
elif [ -f "$uf" ]; then
	run=$(cdef $B/package/usbrole/src/usbrole.c RUN_DIR)
	[ -n "$run" ] && [ "$(cdef "$uf" DEV_LINK_OWNER)" = "$run" ] &&
		ok "Flash Drive's usbdrive asks usbrole for the gadget's binds (DEV_LINK_OWNER=$run): no second writer" ||
		bad "${uf#$B/}'s DEV_LINK_OWNER is not usbrole's RUN_DIR '$run': usbdrive would write the gadget beside usbrole"
	[ "$(cdef "$uf" DEV_VBUS_IN)" = "$online" ] &&
		ok "usbdrive reads the cable's power where usbrole and the launcher do ($online)" ||
		bad "${uf#$B/}'s DEV_VBUS_IN '$(cdef "$uf" DEV_VBUS_IN)' is not the launcher's '$online'"
	[ "$(cdef "$uf" DEV_GADGET)" = "$made" ] &&
		ok "usbdrive's gadget is the one usbrole owns ($made)" ||
		bad "${uf#$B/}'s DEV_GADGET '$(cdef "$uf" DEV_GADGET)' is not LINK_GADGET '$made'"
else
	bad "sd/rg35xxsp/device.sh runs usbdrive, but board/rg35xxsp/usbdrive.h is missing: it would take the Pixel 2's facts and write the gadget with no owner"
fi

# 4. The launcher asks usbrole, in usbrole's folder
run=$(cdef $B/package/usbrole/src/usbrole.c RUN_DIR)
own=$(cdef src/device/rg35xxsp_usb.h RG35XXSP_LINK_OWNER)
[ -n "$run" ] && [ "$own" = "$run" ] &&
	ok "the launcher asks the owner in usbrole's own folder ($run)" ||
	bad "rg35xxsp_usb.h's RG35XXSP_LINK_OWNER '$own' is not usbrole's RUN_DIR '$run'"
grep -q 'after_bind, plat_now_ms, rg35xxsp_owner_dir() });' src/device/rg35xxsp.c &&
	ok "the launcher's link has its owner (gadget_cfg.owner): it never writes the gadget's UDC file" ||
	bad "src/device/rg35xxsp.c's gadget_init gives its link no owner: the launcher would write the controller beside usbrole"

# 5. The cable's network
S=src/device/rg35xxsp.c
sfn() { awk -v f="$1" 'index($0, f) == 1 { on = 1 } on { print } on && /^}/ { exit }' $S; }
conf=$(cdef src/cableid.h CABLEID_UDHCPD_CONF)
grep -q '^#define CABLE_ADDR  *(plat_cable_id()->addr)' src/device/rg35xxsp_usb.c &&
	grep -q '^#define CABLE_PEER (plat_cable_id()->peer)$' $S &&
	sfn 'static void cable_netdev_up(void)' | grep -q 'snprintf(cidr, sizeof cidr, "%s/" CABLEID_PREFIX, CABLE_ADDR);' &&
	! grep -q '10\.42\.0\.[12]' $S src/device/rg35xxsp_usb.c &&
	ok "usb0 gets the unit's own address (plat_cable_id), the one File Transfer shows" ||
	bad "the launcher gives usb0 or shows an address that is not the unit's own (src/cableid.h)"
[ -n "$conf" ] && grep -q '^#define CABLE_DHCPD_CONF CABLEID_UDHCPD_CONF$' $S &&
	[ "$(grep -c '"/usr/sbin/udhcpd", CABLE_DHCPD_CONF, NULL' $S)" = 2 ] &&
	! grep -q '/etc/udhcpd\.conf' $S && code "$sg" | grep -q "^CABLE_CONF=$conf\$" &&
	ok "the computer's address comes from the file the start script writes ($conf)" ||
	bad "the launcher starts udhcpd on a file the image has not ('$conf' is the start script's): the computer gets no address"
sfn 'static void after_bind(void)' | grep -q 'if (link_on) net_ask(NET_UP);' &&
	sfn 'bool plat_cable_sense(link_sense *o)' | grep -q 'if (o->configured && link_on &&' &&
	sfn 'bool plat_cable_sense(link_sense *o)' | grep -q 'if (!o->address && link_on &&' &&
	sfn 'bool plat_usb_link(int op)' | grep -q 'if (op == 0) net_ask(NET_DOWN);' &&
	sfn 'static void cable_netdev_down(void)' | grep -q '"/sbin/ip", "link", "set", "usb0", "down"' &&
	sfn 'static void cable_netdev_down(void)' | grep -q 'if ((pid = cable_dhcpd_pid()) > 0 && kill(pid, SIGTERM) == 0)' &&
	ok "usb0 comes up only on the link the player asked for, and goes down with its udhcpd when it is let go" ||
	bad "usb0 comes up on the probe's bind, or stays up with udhcpd answering after the link is let go"

echo "rg35xxsp-owner: $fails failed"
[ "$fails" = 0 ]
