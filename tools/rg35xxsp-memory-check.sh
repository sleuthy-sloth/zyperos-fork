#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The RG35XX SP's two memories, LPDDR4 at 1.1 V and LPDDR3 at 1.2 V, read from
# the files the builds use, no build and no device:
#  1. the boot loader's choice (u-boot/patches/0003), built for this computer
#     and run on made-up pins (tools/rg35xxsp-memory-check.c), and the build
#     asks for it;
#  2. U-Boot's own tree and Linux's, for both panels, leave the memory's supply
#     at either voltage: a tree with one of them alone would set it.
set -u
cd "$(dirname "$0")/.."
B=plastron/buildroot/board/rg35xxsp
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT

# 1. From the LPDDR3 settings to the end of sunxi_dram_strap, as the patch adds them
sed -n '/^+#define LPDDR3_MVOLT/,/^+}$/p' "$B/u-boot/patches/0003-h700-lpddr3-by-strap.patch" | sed 's/^+//' > "$T/strap.h"
if ${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -I "$T" -o "$T/check" tools/rg35xxsp-memory-check.c; then
	"$T/check" || fails=$((fails + 1))
else
	bad "the boot loader's choice does not build"
fi
if grep -qx 'CONFIG_SUNXI_DRAM_H700_STRAP=y' "$B/u-boot/u-boot-rg35xxsp.fragment" &&
	grep -q 'CONFIG_SUNXI_DRAM_H700_STRAP=y' plastron/scripts/build-rg35xxsp-bootloader.sh; then
	ok "the boot loader's build has the choice on, and stops without it"
else
	bad "the boot loader's build does not ask for CONFIG_SUNXI_DRAM_H700_STRAP"
fi

# 2. U-Boot's tree is upstream's, 1.1 V alone, with patch 0005; Linux's is ours
if [ "$(sed -n '/^@@/,$p' "$B/u-boot/patches/0005-h700-memory-supply-range.patch" | sed -n 's/^[+ ].*regulator-\(m..\)-microvolt = <\([0-9]*\)>;/\1 \2/p' | tr '\n' ' ')" = "min 1100000 max 1200000 " ]; then
	ok "U-Boot leaves the memory's supply between 1.1 V and 1.2 V"
else
	bad "U-Boot's tree (patch 0005) does not have the memory's supply from 1.1 V to 1.2 V"
fi
if [ "$(sed -n '/^&reg_dcdc3 {/,/^};/s/.*regulator-\(m..\)-microvolt = <\([0-9]*\)>;/\1 \2/p' "$B/dts/sun50i-h700-anbernic-rg35xxsp-zyperos.dts" | tr '\n' ' ')" = "min 1100000 max 1200000 " ] &&
	grep -q '^#include "sun50i-h700-anbernic-rg35xxsp-zyperos.dts"' "$B/dts/sun50i-h700-anbernic-rg35xxsp-v2panel-zyperos.dts" &&
	! grep -q 'reg_dcdc3' "$B/dts/sun50i-h700-anbernic-rg35xxsp-v2panel-zyperos.dts"; then
	ok "Linux leaves it there too, with either panel"
else
	bad "Linux's tree does not have the memory's supply from 1.1 V to 1.2 V with both panels"
fi

if [ $fails -ne 0 ]; then echo "rg35xxsp-memory: $fails failed"; exit 1; fi
echo "rg35xxsp-memory: one boot loader for LPDDR4 and LPDDR3"
