#!/bin/sh
# check-usbowner's plastron half: on the TrimUI Brick, the Smart Pro, which
# runs the Brick's root, and the Smart Pro S, which runs the Brick's root under
# its own, usbrole is the gadget's link's one owner, and nothing else in their
# images writes the USB controller.
#
# Two writers raced on the one controller there: usbgadget's watch on the
# cable's power wrote soft_connect within a second of each change, and ZyperOS
# bound or unbound the gadget within 0.2 s of the same change; a connect in the
# middle of a bind stopped a Brick (2026-12-05). check-usbowner's C half holds
# the launcher and usbdrive to requests; this holds the images:
# 1. no script of theirs writes a UDC file or soft_connect (usbgadget makes
#    the gadget and binds nothing; no watch on the cable's power);
# 2. usbrole is in each image, started by init with respawn after
#    usbgadget's sysinit line (which makes the gadget and says Developer Mode);
# 3. the image's /etc/default/usbrole makes it the owner: a port whose role
#    it follows from the Type-C state (PIN=cc, the otg manager's otg_role)
#    or a device for good (ROLE=device), never one it stops on for want of a
#    role switch; the cable's power the AXP2202's USB input, which usbdrive
#    reads too, and LINK_GADGET the gadget usbgadget makes and usbdrive and
#    ZyperOS use (the Smart Pro S: usbdrive's facts, its board's usbdrive.h,
#    and the launcher's RK_CHARGER and RK_GADGET, the same);
# 4. ZyperOS (brick.c, and the Smart Pro S's RK_LINK_OWNER) and usbdrive ask
#    it in the folder it owns, and usbrole builds its link job. The Smart Pro
#    S's port says nothing of what is on it (no role switch, no PHY charger
#    detection): with no owner its launcher made the cable File Transfer's
#    way with nothing on it, and bound the gadget before the cable's power
#    (1.1.2-rc.3).
set -u
cd "$(dirname "$0")/.."
B=plastron/buildroot
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
code() { sed -e 's/^[[:space:]]*#.*//' "$1"; }
# A string #define of usbdrive's Brick block (device.h's USBDRIVE_BRICK branch,
# its own #ifdef's inside it passed over)
brickdef() {
	awk -v k="$1" '
		/^#elif defined\(USBDRIVE_BRICK\)/ { on = 1; depth = 0; next }
		!on { next }
		/^#if/ { depth++; next }
		/^#endif/ { if (depth == 0) exit; depth--; next }
		/^#(else|elif)/ { if (depth == 0) exit; next }
		$1 == "#define" && $2 == k { v = $0; sub(/^[^"]*"/, "", v); sub(/".*$/, "", v); print v; exit }
	' $B/package/usbdrive/src/device.h
}

# The same from a board's own facts for usbdrive (board/<id>/usbdrive.h)
factdef() { sed -n "s|^#define $2 *\"\(.*\)\"\$|\1|p" "$B/board/$1/usbdrive.h" | head -n 1; }

# The overlays the two images take, in their order
overlays() { # board
	sed -n 's/^BR2_ROOTFS_OVERLAY="\(.*\)"$/\1/p' $B/configs/$1_defconfig |
		tr ' ' '\n' | sed -n 's|^\$(BR2_EXTERNAL_PX2_PATH)/||p'
}
# The launcher's own for a board on pixel2.c (its device file's #define)
rkdef() { sed -n "s|^#define $2 *\"\(.*\)\"\$|\1|p" "$1" | head -n 1; }
for b in brick smartpro smartpros; do
	case $b in brick) n=Brick ;; smartpro) n="Smart Pro" ;; *) n="Smart Pro S" ;; esac
	o=$(overlays $b)
	[ -n "$o" ] || { bad "the $n's image has no rootfs overlay in configs/${b}_defconfig"; continue; }
	echo "$o" | grep -qx 'board/brick/rootfs-overlay' ||
		bad "the $n's image does not take the Brick's root (board/brick/rootfs-overlay): this check holds the wrong files"

	# 1. No writer of the controller among the overlays' scripts
	w=
	for d in $o; do
		for f in $(find "plastron/buildroot/$d" -type f 2> /dev/null); do
			head -c 2 "$f" | grep -q '^#!' || continue
			code "$f" | grep -Eq '(>|tee)[^#]*(/UDC|soft_connect)|(/UDC|soft_connect)[^#]*<' && w="$w ${f#plastron/buildroot/}"
		done
	done
	[ -z "$w" ] && ok "no script in the $n's image writes a UDC file or soft_connect" ||
		bad "scripts in the $n's image write the controller, beside usbrole:$w"

	# 2. usbrole in the image, and started after usbgadget
	grep -qx 'BR2_PACKAGE_USBROLE=y' $B/configs/${b}_defconfig &&
		ok "usbrole is in the $n's image (configs/${b}_defconfig)" ||
		bad "configs/${b}_defconfig has no BR2_PACKAGE_USBROLE=y: nothing owns the $n's link"
	it=
	for d in $o; do [ -f "$B/$d/etc/inittab" ] && it="$B/$d/etc/inittab"; done
	if [ -z "$it" ]; then
		bad "the $n's image has no inittab in its overlays"
	else
		g=$(grep -n '^::sysinit:/etc/init.d/usbgadget start$' "$it" | cut -d: -f1)
		r=$(grep -n '^::respawn:/usr/sbin/usbrole$' "$it" | cut -d: -f1)
		[ -n "$g" ] && [ -n "$r" ] &&
			ok "the $n's init starts usbrole with respawn, after usbgadget's sysinit line (${it#$B/})" ||
			bad "the $n's inittab (${it#$B/}) does not start usbrole with respawn beside usbgadget's sysinit line"
	fi

	# 3. The defaults that make it the owner, as the image has them
	df=
	for d in $o; do [ -f "$B/$d/etc/default/usbrole" ] && df="$B/$d/etc/default/usbrole"; done
	if [ -z "$df" ]; then
		bad "the $n's image has no /etc/default/usbrole: usbrole would look for a role switch and stop"
		continue
	fi
	key() { sed -n "s/^$1=//p" "$df" | tail -n 1; }
	vbus=$(brickdef DEV_VBUS_IN)
	gad=$(brickdef DEV_GADGET)
	who=usbdrive
	if [ $b = smartpros ]; then
		# its own facts, which are the launcher's too
		vbus=$(factdef $b DEV_VBUS_IN)
		gad=$(factdef $b DEV_GADGET)
		[ -n "$vbus" ] && [ "$vbus" = "$(rkdef src/device/smartpros.c RK_CHARGER)/online" ] &&
			[ -n "$gad" ] && [ "$gad" = "$(rkdef src/device/smartpros.c RK_GADGET)" ] &&
			ok "the $n's usbdrive and launcher read one cable's power and use one gadget (board/$b/usbdrive.h, smartpros.c)" ||
			bad "the $n's usbdrive (board/$b/usbdrive.h: '$vbus', '$gad') and launcher (smartpros.c) name other power or another gadget"
	fi
	ug=$(code $B/board/brick/rootfs-overlay/etc/init.d/usbgadget | sed -n 's/^[[:space:]]*g=\(.*\)$/\1/p' | head -n 1)
	if [ "$(key ROLE)" = device ]; then
		ok "usbrole holds the $n's port a device for good (ROLE=device), with no role to set"
	elif [ -z "$(key ROLE)" ] && [ "$(key PIN)" = cc ]; then
		ok "usbrole follows the $n's port's role from its Type-C state (PIN=cc: the otg manager's otg_role)"
	else
		bad "${df#$B/} has neither ROLE=device nor PIN=cc: on this kernel's port usbrole would look for a role switch and stop"
	fi
	[ -n "$(key SUPPLY)" ] && [ "/sys/class/power_supply/$(key SUPPLY)/online" = "$vbus" ] &&
		ok "usbrole reads the cable's power where $who does ($vbus)" ||
		bad "${df#$B/}'s SUPPLY '$(key SUPPLY)' is not the power $who reads ('$vbus')"
	[ -n "$(key LINK_GADGET)" ] && [ "$(key LINK_GADGET)" = "$gad" ] && [ "$(key LINK_GADGET)" = "$ug" ] &&
		ok "usbrole owns the gadget usbgadget makes and $who uses (LINK_GADGET=$gad)" ||
		bad "${df#$B/}'s LINK_GADGET '$(key LINK_GADGET)' is not usbgadget's '$ug' and $who's '$gad': no link owner"
done

# 4. The askers ask in usbrole's folder, and usbrole builds its link job
run=$(sed -n 's|^#define RUN_DIR *"\(.*\)"$|\1|p' $B/package/usbrole/src/usbrole.c)
own=$(sed -n 's|^#define CABLE_OWNER "\(.*\)"$|\1|p' src/device/brick.c)
dro=$(brickdef DEV_LINK_OWNER)
spo=$(rkdef src/device/smartpros.c RK_LINK_OWNER)
spd=$(factdef smartpros DEV_LINK_OWNER)
[ -n "$run" ] && [ "$own" = "$run" ] && [ "$dro" = "$run" ] && [ "$spo" = "$run" ] &&
	[ "$spd" = "$run" ] &&
	ok "ZyperOS's brick.c (CABLE_OWNER), the Smart Pro S's smartpros.c (RK_LINK_OWNER) and usbdrive (DEV_LINK_OWNER) ask in usbrole's own folder ($run)" ||
	bad "brick.c's CABLE_OWNER '$own', smartpros.c's RK_LINK_OWNER '$spo' and usbdrive's DEV_LINK_OWNER '$dro' (the Smart Pro S's '$spd') are not usbrole's RUN_DIR '$run'"
grep -q 'link\.c' $B/package/usbrole/usbrole.mk && grep -q 'linkio\.c' $B/package/usbrole/usbrole.mk &&
	ok "usbrole builds its link job (usbrole.mk: link.c, linkio.c)" ||
	bad "usbrole.mk does not build link.c and linkio.c: the image's usbrole has no link job"

# 5. On src/device/pixel2.c's handhelds, the gadget the launcher binds (where
# it binds it itself, with no link owner) or names to its owner (RK_GADGET:
# pixel2.c's own, or the device file's) is the one its image's start script makes
# (S40usbgadget's GADGET=, usbgadget's g=), from the last overlay that has
# one. The Smart Pro S runs the Brick's usbgadget, which makes "brick",
# while the launcher bound the Pixel 2's "px2": File Transfer and SSH over
# the cable bound nothing at every plug (a Smart Pro S's log, 2026-12-15).
gadget_of_image() { # board
	s=
	for d in $(overlays $1); do
		for f in "$B/$d/etc/init.d/S40usbgadget" "$B/$d/etc/init.d/usbgadget"; do
			[ -f "$f" ] && s=$f
		done
	done
	[ -n "$s" ] || return
	code "$s" | sed -E -n 's,^[[:space:]]*(GADGET|g)=(/sys/kernel/config/usb_gadget/[^[:space:]]*)$,\2,p' | head -n 1
}
rk_gadget() { # device file
	v=$(sed -n 's|^#define RK_GADGET *"\(.*\)"$|\1|p' "$1" | head -n 1)
	[ -n "$v" ] || v=$(sed -n 's|^#define RK_GADGET *"\(.*\)"$|\1|p' src/device/pixel2.c | head -n 1)
	echo "$v"
}
for b in px2 r36s g350 smartpros; do
	case $b in px2) f=src/device/pixel2.c ;; *) f=src/device/$b.c ;; esac
	[ "$f" = src/device/pixel2.c ] || grep -q '^#include "pixel2.c"' "$f" ||
		{ bad "$f no longer builds on pixel2.c: this check holds the wrong file"; continue; }
	img=$(gadget_of_image $b)
	want=$(rk_gadget "$f")
	[ -n "$img" ] && [ "$img" = "$want" ] &&
		ok "$b: the launcher binds the gadget its image makes ($img)" ||
		bad "$b: the launcher binds '$want' (RK_GADGET, $f), the image's start script makes '$img'"
done

# 6. Every handheld on src/device/pixel2.c that names its link's owner
# (RK_LINK_OWNER: the Smart Pro S, a port that says nothing; the BatleXP
# G350, its port's role on demand) asks in usbrole's own folder, and its
# board's usbrole defaults own the gadget the launcher names (LINK_GADGET is
# RK_GADGET): one owner, one mechanism, the facts in the board's files
for f in src/device/*.c; do
	grep -q '^#include "pixel2.c"$' "$f" || continue
	o=$(rkdef "$f" RK_LINK_OWNER)
	[ -n "$o" ] || continue
	id=$(rkdef "$f" RK_ID)
	df=$B/board/$id/rootfs-overlay/etc/default/usbrole
	lg=$(sed -n 's/^LINK_GADGET=//p' "$df" 2> /dev/null | tail -n 1)
	want=$(rk_gadget "$f")
	[ "$o" = "$run" ] && [ -n "$lg" ] && [ "$lg" = "$want" ] &&
		ok "$id: the launcher asks usbrole in its folder ($run), and the board's usbrole owns its gadget (LINK_GADGET=$lg)" ||
		bad "$id: RK_LINK_OWNER '$o' ($f) is not usbrole's '$run', or ${df#$B/}'s LINK_GADGET '$lg' is not its RK_GADGET '$want'"
done

echo "usbowner-board: $fails failed"
[ "$fails" = 0 ]
