#!/bin/sh
# The TrimUI Brick's and Smart Pro's USB-C port: a USB host as well as the
# gadget it always was (the Link Cable over one cable, accessories), and the
# gadget's path as it was. Read from the files the builds use, no build and
# no device:
#  1. their kernels (brick_defconfig and smartpro_defconfig as their patch
#     series leave them, as scripts/build-brick-kernel.sh applies them): EHCI
#     and OHCI on the first port, Allwinner's USB manager (otg_role) and
#     usbnet's CDC NCM; the Brick's, whose port powers a phone, with the
#     drivers for a phone's USB tethering (src/phonelink.c's: RNDIS and CDC
#     ECM) built in; and the gadget's own options, every one still there;
#  2. the AXP2202's drivers as the series leaves them: drivevbus and vmid
#     registered (the boost onto the port), as Allwinner's BSP does, and the
#     USB supply's Type-C state (its scope);
#  3. their device trees: ehci0 and ohci0 as TrimUI's tree has them, their
#     5 V the AXP2202's drivevbus (drvvbus-supply), drivevbus fed by vmid and
#     the PMIC's drive-vbus-en; the manager's port type 0, its own scan off,
#     so the role is usbrole's alone; and the gadget's controller (udc) and
#     the manager's other properties as they were; the Brick Pro's tree,
#     which includes the Brick's, leaving that port as it is, its Type-C
#     logic on, the Smart Pro's off;
#  4. usbrole in both images, started by init, its defaults the AXP2202's
#     supply and its Type-C state; and the gadget's link, usbrole's too,
#     told the port is a host before the role goes to host and a device
#     after it is one again, so the port's own 5 V is never a plug that
#     binds the gadget.
set -u
cd "$(dirname "$0")/.."
B=plastron/buildroot
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT

# 1 and 2. The kernels: the files the series leaves, from an empty folder
patched() { # the folder, then the boards whose patches it takes, in order
	o=$T/$1
	shift
	mkdir -p "$o"
	for d in "$@"; do
		for p in "$PWD/$B/board/$d/linux/patches/"*.patch; do
			(cd "$o" && git apply --include='arch/arm64/configs/*' "$p") || return 1
		done
	done
}
host_cfg="USB_EHCI_HCD USB_OHCI_HCD USB_SUNXI_HCD USB_SUNXI_HCI USB_SUNXI_EHCI0 USB_SUNXI_OHCI0 USB_SUNXI_USB_MANAGER USB_USBNET"
gadget_cfg="USB USB_GADGET USB_SUNXI_UDC0 USB_CONFIGFS USB_CONFIGFS_NCM USB_CONFIGFS_MASS_STORAGE USB_CONFIGFS_F_FS USB_SUNXI_USB"
for b in brick smartpro; do
	case $b in brick) n=Brick ;; *) n="Smart Pro" ;; esac
	if [ $b = brick ]; then patched brick brick; else patched smartpro brick smartpro; fi ||
		{ bad "the $n's kernel patches do not apply"; continue; }
	f=$T/$b/arch/arm64/configs/${b}_defconfig
	missing=
	for c in $host_cfg; do grep -qx "CONFIG_$c=y" "$f" || missing="$missing $c"; done
	# CDC NCM is on by default with usbnet: only its absence or a "not set" would take it out
	grep -q -e '^# CONFIG_USB_NET_CDC_NCM is not set' -e '^CONFIG_USB_NET_CDC_NCM=n' -e '^# CONFIG_USB_NET_DRIVERS is not set' "$f" &&
		missing="$missing USB_NET_CDC_NCM"
	# A phone's tethering, on the one whose port is ever a host (the Smart Pro's Type-C logic is off): RNDIS, and ECM,
	# which RNDIS selects and usbnet has on by default
	if [ $b = brick ]; then
		grep -qx CONFIG_USB_NET_RNDIS_HOST=y "$f" || missing="$missing USB_NET_RNDIS_HOST"
		grep -q '^# CONFIG_USB_NET_CDCETHER is not set' "$f" && missing="$missing USB_NET_CDCETHER"
	fi
	[ -z "$missing" ] && ok "the $n's kernel has the USB host: EHCI and OHCI on the first port, the USB manager, CDC NCM" ||
		bad "the $n's kernel (${b}_defconfig after its patches) lacks:$missing"
	missing=
	for c in $gadget_cfg; do grep -qx "CONFIG_$c=y" "$f" || missing="$missing $c"; done
	[ -z "$missing" ] && ok "the $n's kernel keeps the gadget: the controller, configfs with NCM, mass storage and FunctionFS" ||
		bad "the $n's kernel lost the gadget's:$missing"
done

# The driver files the series leaves: the new side of every hunk for them
newside() { # every patch's added and context lines for one file, in order
	for p in $B/board/brick/linux/patches/*.patch; do
		awk -v f="$1" '/^\+\+\+ /{on = ($2 == "b/" f)} on && /^[+ ]/ && !/^\+\+\+ /' "$p"
	done
}
R=$(newside drivers/regulator/axp2101-regulator.c)
echo "$R" | grep -q 'axp2202_drivevbus_regulator = {' && echo "$R" | grep -q 'axp2202_c_drivevbus_regulator = {' &&
	echo "$R" | grep -q 'AXP2202_VBUS_TYPE' && echo "$R" | grep -q '"x-powers,drive-vbus-en"' &&
	[ "$(echo "$R" | grep -c '"drivevbusin"')" -ge 2 ] &&
	ok "the AXP2202's regulators: drivevbus and vmid, both versions of the chip, drivevbusin its supply's name" ||
	bad "the AXP2202's regulator driver registers no drivevbus as Allwinner's BSP does (patch 0059)"
C=$(newside drivers/power/supply/axp2202_charger.c)
echo "$C" | grep -q 'POWER_SUPPLY_PROP_SCOPE' && echo "$C" | grep -q 'AXP2202_CC_STAT0' &&
	echo "$C" | grep -q '"type-c_insert"' && echo "$C" | grep -q '"type-c_remove"' &&
	ok "the AXP2202's USB supply says its Type-C state (scope), and a Type-C attach or detach sends its uevent" ||
	bad "the AXP2202's USB supply says no Type-C state (patch 0060)"

# 3. The device trees. A node's lines, by its label
node() { awk -v l="$2" '!p && $0 ~ ("^\t+" l ": .*\\{$") {p = 1} p {print} p && /^\t+\};$/ {exit}' "$1"; }
prop() { node "$1" "$2" | grep -qx "[[:space:]]*$3;"; }
for b in brick smartpro; do
	case $b in brick) n=Brick ;; *) n="Smart Pro" ;; esac
	d=$B/board/$b/dts/sun50iw10p1-trimui-$b.dts
	for h in ehci0 ohci0; do
		prop "$d" $h "compatible = \"allwinner,sunxi-$h\"" && prop "$d" $h 'status = "okay"' &&
			prop "$d" $h 'drvvbus-supply = <&reg_drivevbus>' && prop "$d" $h 'hci_ctrl_no = <0x00>' &&
			ok "the $n's $h: on, its 5 V the AXP2202's drivevbus" ||
			bad "the $n's device tree has no $h on the first port with drvvbus-supply = <&reg_drivevbus>"
	done
	prop "$d" reg_drivevbus 'regulator-name = "axp2202-drivevbus"' && prop "$d" reg_drivevbus 'drivevbusin-supply = <&reg_vmid>' &&
		prop "$d" reg_vmid 'regulator-name = "axp2202-vmid"' &&
		node "$d" pmu0 | awk '/\{$/ && NR > 1 {exit} {print}' | grep -qx '[[:space:]]*x-powers,drive-vbus-en;' &&
		ok "the $n's drivevbus fed by vmid, the PMIC's drive-vbus-en" ||
		bad "the $n's device tree lacks drivevbus, vmid or the PMIC's x-powers,drive-vbus-en"
	prop "$d" usbc0 'usb_port_type = <0x00>' &&
		ok "the $n's USB manager makes the port a device and scans nothing (usb_port_type 0): the role is usbrole's" ||
		bad "the $n's USB manager is not a device port (usb_port_type 0): its own scan would set the role"
	# The rest as it was: the manager's ID line and power, the gadget's controller
	prop "$d" usbc0 'usb_detect_type = <0x01>' && prop "$d" usbc0 'usb_det_vbus_gpio = "axp_ctrl"' &&
		prop "$d" usbc0 'usb_id_gpio = <0x45 0x07 0x08 0x00 0x00 0xffffffff 0xffffffff>' &&
		prop "$d" usbc0 'det_vbus_supply = <&usb_power_supply>' && prop "$d" usbc0 'usbc-supply = <&reg_cldo3>' &&
		[ "$(node "$d" udc | tr -d '\t' | tr '\n' '|')" = 'udc: udc-controller@0x05100000 {|compatible = "allwinner,sunxi-udc";|reg = <0x00 0x5100000 0x00 0x1000 0x00 0x00 0x00 0x100 0x00 0x5200000 0x00 0x1000>;|interrupts = <0x00 0x20 0x04>;|clocks = <&clk_usbphy0 &clk_usbotg &clk_usbehci1 &clk_usbphy1>;|status = "okay";|det_vbus_supply = <&usb_power_supply>;|udc-supply = <&reg_cldo3>;|phandle = <0x177>;|};|' ] &&
		ok "the $n's gadget controller (udc) and the manager's ID line and power as they were" ||
		bad "the $n's gadget controller or the manager's other properties changed"
done
# The Brick Pro's tree, on the Brick's image: the Brick's, which it includes,
# with its USB-C port's nodes left as they are (TrimUI's own Brick Pro tree
# has the same: ehci0 and ohci0 on drivevbus, the AXP2202's Type-C logic on,
# the same OTG port), so its port hosts as the Brick's; and its Type-C logic
# on in the Brick's tree, where the Smart Pro's is off
bp=$B/board/brick/dts/sun50iw10p1-trimui-brickpro.dts
grep -qx '/include/ "sun50iw10p1-trimui-brick.dts"' "$bp" 2>/dev/null &&
	! grep -Eq '^&(usbc0|ehci0|ohci0|udc|reg_drivevbus|reg_vmid|usb_power_supply|pmu0)[[:space:]]*\{' "$bp" &&
	! grep -Eq '(usbc0|ehci0|ohci0|drivevbus|vmid|usb_power_supply|pmu_usb_typec_used|usb_port_type)' "$bp" &&
	node $B/board/brick/dts/sun50iw10p1-trimui-brick.dts usb_power_supply | grep -qx '[[:space:]]*pmu_usb_typec_used = <0x01>;' &&
	node $B/board/smartpro/dts/sun50iw10p1-trimui-smartpro.dts usb_power_supply | grep -qx '[[:space:]]*pmu_usb_typec_used = <0x00>;' &&
	ok "the Brick Pro's tree keeps the Brick's USB-C port, its Type-C logic on (the Smart Pro's off)" ||
	bad "the Brick Pro's tree changes the Brick's USB-C port, or the Brick's Type-C logic is not on and the Smart Pro's off"

# 4. usbrole: in both images, started by init, the AXP2202's supply and CC
for b in brick smartpro; do
	grep -qx 'BR2_PACKAGE_USBROLE=y' $B/configs/${b}_defconfig && ok "usbrole in the $b image" ||
		bad "no usbrole in configs/${b}_defconfig: nothing makes the port a host"
done
grep -qx '::respawn:/usr/sbin/usbrole' $B/board/brick/rootfs-overlay/etc/inittab &&
	ok "init starts usbrole (the Brick's root, the Smart Pro's too)" || bad "init does not start usbrole on the Brick's root"
u=$B/board/brick/rootfs-overlay/etc/default/usbrole
grep -qx 'SUPPLY=axp2202-usb' "$u" 2>/dev/null && grep -qx 'PIN=cc' "$u" && ! grep -q '^ROLE=' "$u" &&
	ok "usbrole's defaults: the AXP2202's USB supply, its Type-C state the pin, no role for good" ||
	bad "usbrole's defaults on the Brick's root are not SUPPLY=axp2202-usb, PIN=cc with no ROLE="
# The link beside the role: told before the port's own 5 V goes out, and after
# it is a device again (usbrole.c's follow_pin, linkio.h's ul_io_host)
awk '/^static unsigned follow_pin\(void\)/ { on = 1 } on { print } on && /^}/ { exit }' \
	$B/package/usbrole/src/usbrole.c > "$T/follow_pin"
h=$(grep -n 'ul_io_host(&gadget_link, 1)' "$T/follow_pin" | head -n 1 | cut -d: -f1)
w=$(grep -n 'ur_otg_write(role, want)' "$T/follow_pin" | head -n 1 | cut -d: -f1)
d=$(grep -n 'ul_io_host(&gadget_link, 0)' "$T/follow_pin" | head -n 1 | cut -d: -f1)
[ -n "$h" ] && [ -n "$w" ] && [ -n "$d" ] && [ "$h" -lt "$w" ] && [ "$w" -lt "$d" ] &&
	grep -q '^LINK_GADGET=' "$u" &&
	ok "the gadget's link stands aside before the port is a host and follows the cable again once it is a device" ||
	bad "usbrole's follow_pin does not tell the gadget's link (LINK_GADGET) the port is a host before the role write and a device after: the port's own 5 V would be a plug"

echo "a133host: $fails failed"
[ "$fails" = 0 ]
