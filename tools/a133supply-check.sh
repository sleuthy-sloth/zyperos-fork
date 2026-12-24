#!/bin/sh
# The TrimUI Brick's, Brick Pro's and Smart Pro's system and GPU supply (the
# AXP2202's DCDC2), read from the files the builds use, no build and no device:
#  1. the kernel's driver for it (patch 0072), built for this computer and
#     probed on made-up chips: TrimUI's boot0's voltage for each
#     (tools/a133supply-check.c);
#  2. the PMIC's driver takes the PWM mode for DCDC1 to DCDC3, each its bit;
#  3. each handheld's device tree, compiled: the supply's node names DCDC2,
#     and DCDC2 is always PWM; no other supply's mode is touched.
set -u
cd "$(dirname "$0")/.."
B=plastron/buildroot/board
P=$(ls "$PWD/$B/brick/linux/patches/"0072-*.patch)
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT

# 1. The driver, out of its patch, with empty headers for the kernel's
mkdir -p "$T/linux/regulator"
for h in err init io kernel of platform_device regulator/consumer; do : > "$T/linux/$h.h"; done
(cd "$T" && git apply --include='drivers/regulator/sun50iw10-sys-voltage.c' "$P") &&
	mv "$T/drivers/regulator/sun50iw10-sys-voltage.c" "$T/" || bad "patch 0072 has no driver to take out"
if ${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -I "$T" -o "$T/check" tools/a133supply-check.c; then
	"$T/check" || fails=$((fails + 1))
else
	bad "the driver does not build"
fi

# 2. The PMIC's mode: DCDC1 to DCDC3 are bits 2 to 4 of 0x81
if sed -n '/^+	case AXP2202_ID:/,/^+		break;/p' "$P" | sed 's/^+//' | tr -d '\n\t ' |
	grep -qF 'if(id>AXP2202_DCDC3)return-EINVAL;reg=AXP2202_DCDC_CFG1;mask=BIT(id+2);workmode=workmode?mask:0;break;'; then
	ok "the PMIC's driver sets one supply's PWM bit and leaves the others'"
else
	bad "the PMIC's driver has no PWM mode for the AXP2202"
fi

# 3. The device trees
for t in brick/dts/sun50iw10p1-trimui-brick brick/dts/sun50iw10p1-trimui-brickpro smartpro/dts/sun50iw10p1-trimui-smartpro; do
	n=${t##*-}
	(cd "$B/${t%/*}" && dtc -q -I dts -O dtb -o "$T/t.dtb" "${t##*/}.dts") || { bad "the $n's tree does not compile"; continue; }
	node=$(fdtget "$T/t.dtb" /sys-voltage compatible 2>/dev/null)
	ref=$(fdtget -t x "$T/t.dtb" /sys-voltage sys-supply 2>/dev/null)
	dtc -q -I dtb -O dts "$T/t.dtb" > "$T/t.dts"
	# The regulator the supply names, and who has a mode
	at=$(awk -v want="0x$ref" '/regulator-name = /{name=$3} $1=="phandle" && $3==("<" want ">;"){print name}' "$T/t.dts")
	modes=$(awk '/regulator-name = /{name=$3} /x-powers,dcdc-workmode = <0x01>;/{print name}' "$T/t.dts" | tr -d '\n')
	[ "$node" = "trimui,a133-sys-voltage" ] && [ "$at" = '"axp2202-dcdc2";' ] && [ "$modes" = '"axp2202-dcdc2";' ] &&
		ok "the $n's tree: the supply is DCDC2, always PWM" ||
		bad "the $n's tree: node '$node', supply $at, PWM on $modes"
done

if [ $fails -ne 0 ]; then echo "a133supply: $fails failed"; exit 1; fi
echo "a133supply: the A133's system and GPU supply as TrimUI's boot loader sets it"
