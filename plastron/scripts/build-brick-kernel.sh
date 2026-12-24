#!/bin/sh
# The TrimUI Brick's kernel: Allwinner's Linux 4.9.191 for the A133, as
# Creality published it, plus board/brick/linux/patches (carapace's commits),
# and the modules the Brick loads: brick-pad, and Imagination's GPU driver
# (pvrsrvkm, dc_sunxi) from the DDK 1.19@6345021 kernel source below. Runs in
# plastron-brick-kernel (docker/brick-kernel), for its GCC 10. Output in
# /work/brick-kernel/images: Image, the device trees (brick.dtb, and
# brickpro.dtb for the TrimUI Brick Pro the image carries, from
# board/brick/dts) and the modules stripped of debug info.
#
# Or another board on the A133's kernel (its argument, brick when none): one
# whose flavor says SOC=a133 (buildroot/board/<board>/*.flavor,
# scripts/flavor.sh). The TrimUI Smart Pro's is the Brick's patches, then
# board/smartpro/linux/patches (its smartpro_defconfig and panels), its
# device tree (smartpro.dtb, from board/smartpro/dts), in
# /work/smartpro-kernel.
#
#   sh build-brick-kernel.sh [board]
set -eu
DEV=${1:-brick}
. /src/scripts/flavor.sh
soc=
for f in "$PLASTRON_BOARDS/$DEV"/*.flavor; do
	[ -f "$f" ] && soc=$(flavor_get "$f" SOC)
done
if [ "$soc" != a133 ]; then
	echo "build-brick-kernel: no board $DEV on the A133's kernel (no buildroot/board/$DEV/*.flavor with SOC=a133)" >&2
	exit 2
fi

# The base: the kernel tree as Creality published it (CrealityTech/
# sonic_pad_os 7f37a7f, lichee/linux-4.9), less 11 closed binaries the Brick
# never builds (Allwinner's camera and HDMI libraries, prebuilt test tools)
LINUX_BASE=linux-4.9.191-a133
LINUX_SHA256=93710f3a1f1a54678641fe15b7898fd64bc151b63377ac698c5eced8806fa743
LINUX_URL=https://github.com/ericreinsmidt/plastron/releases/download/brick-linux-4.9.191-base/$LINUX_BASE.tar.xz

# The GPU's kernel driver: Imagination's PowerVR DDK 1.19@6345021 kernel
# half, the version of the closed userspace TrimUI ships and the image's
# closed files are (package/pvr-ge8300), which must match it exactly. The
# tree above carries only DDK 1.11's (modules/gpu/img-rgx), which is never
# built now. PocketForge's gpu-km-tsp: the DDK 1.19@6345021 kernel source as
# a vendor kernel publishes it (StarFive's JH7110 tree, via
# DC-DeepComputing's fml13v01-linux), with Allwinner's A133 system layer and
# dc_sunxi from the 1.11 tree brought over, its display class bridge laid
# out as TrimUI's userspace calls it, and its build options TrimUI's
# (0x10, mask 0xfffb, as TrimUI's own pvrsrvkm.ko checks them). Dual
# MIT/GPLv2 (Imagination's files), GPL-2.0 (Allwinner's sunxi_platform.c).
# Built as an outside module against this kernel, for PVR_SYSTEM=sunxi_a133,
# which picks dc_sunxi on a 4.9 kernel with CONFIG_FB.
GPU_KM_COMMIT=e38d3c724058c4b554dfa403323e6733d3ef6271
GPU_KM_BASE=gpu-km-tsp-$GPU_KM_COMMIT
GPU_KM_SHA256=a63df490b2e7e6e8894fa77a1200777d2873bdc3e82558d3a42f7c4ab55fbbe9
GPU_KM_URL=https://codeload.github.com/pocketforge-os/gpu-km-tsp/tar.gz/$GPU_KM_COMMIT

# Where it builds, and what it says about itself, fixed so the same sources
# always build the same bytes. All can be set, to compare with an older build;
# KERNEL_DIR moves all four (the tree, the build, the GPU driver's and the
# images) to a folder of their own, for a branch's kernel beside the one the
# images take.
KDIR=${KERNEL_DIR:-/work/$DEV-kernel}
SRC=${KERNEL_SRC:-$KDIR/linux}
OUT=${KERNEL_OUT:-$KDIR/out}
GPU=${KERNEL_GPU:-$KDIR/gpu}
# What it states about apps (board/$DEV/linux/apps-level), as a word of its
# version text: "#1 zyapps=1 SMP ...". Not in the release, which the modules
# carry; no file, no word
APPS_LEVEL=
f=/src/buildroot/board/$DEV/linux/apps-level
if [ -f "$f" ]; then
	APPS_LEVEL=$(sed '/^#/d' "$f")
	echo "$APPS_LEVEL" | grep -qxE '[1-9][0-9]{0,3}' || { echo "$(basename "$0"): $f has no number from 1 to 9999" >&2; exit 1; }
fi
export KBUILD_BUILD_VERSION="${KBUILD_BUILD_VERSION:-1}${APPS_LEVEL:+ zyapps=$APPS_LEVEL}"
export KBUILD_BUILD_TIMESTAMP=${KBUILD_BUILD_TIMESTAMP:-Wed Oct 14 00:00:00 UTC 2026}
export KBUILD_BUILD_USER=${KBUILD_BUILD_USER:-plastron}
export KBUILD_BUILD_HOST=${KBUILD_BUILD_HOST:-plastron}
# The same moment for __DATE__ and __TIME__, which XRadio's Wi-Fi driver
# stamps into xr829_core.ko
export SOURCE_DATE_EPOCH=${SOURCE_DATE_EPOCH:-1791936000}
# 4.9.191+, as carapace's git checkout made it: the modules carry it
LOCALVERSION=+

BOARD=/src/buildroot/board/brick/linux
IMAGES=$KDIR/images
# One kernel build in a folder at a time (scripts/lock.sh)
. /src/scripts/lock.sh
plastron_lock "$KDIR"
mkdir -p /work/dl "$IMAGES"

f=/work/dl/$LINUX_BASE.tar.xz
[ -f "$f" ] || wget -q -O "$f" "$LINUX_URL"
echo "$LINUX_SHA256  $f" | sha256sum -c - >/dev/null
g=/work/dl/$GPU_KM_BASE.tar.gz
[ -f "$g" ] || wget -q -O "$g" "$GPU_KM_URL"
echo "$GPU_KM_SHA256  $g" | sha256sum -c - >/dev/null

rm -rf "$SRC" "$OUT" "$GPU"
mkdir -p "$SRC" "$OUT" "$GPU"
tar -C "$SRC" --strip-components=1 -xJf "$f"
cd "$SRC"
for p in "$BOARD"/patches/*.patch; do patch -p1 -F0 -s --batch < "$p"; done
if [ "$DEV" != brick ]; then
	for p in /src/buildroot/board/$DEV/linux/patches/*.patch; do patch -p1 -F0 -s --batch < "$p"; done
fi

# The same compiler name on any computer, Arm or x86 (docker/brick-kernel)
CROSS_COMPILE=aarch64-linux-gnu-
# And the same bytes: the cross compiler keeps its own headers in
# /usr/lib/gcc-cross, the native one in /usr/lib/gcc, and the debug info names
# that folder, which the modules' build IDs and the kernel's are taken over.
# Recorded as the native one's, which on Arm changes nothing. The GPU driver's
# build goes through the kernel's, so it gets this too.
export KCFLAGS=-fdebug-prefix-map=/usr/lib/gcc-cross/=/usr/lib/gcc/
k() { make -s -C "$SRC" O="$OUT" ARCH=arm64 CROSS_COMPILE=$CROSS_COMPILE LOCALVERSION="$LOCALVERSION" -j"$(nproc)" "$@"; }
k ${DEV}_defconfig
# All the modules, not each by name: the Wi-Fi driver's three need cfg80211's
# symbols, and only a full modules pass resolves them between modules
k Image modules

# The GPU driver (GPU_KM_* above), built in its own folder: an outside
# module's build writes beside its sources, with board/brick/linux/
# gpu-patches on it. The same compiler and flags as the kernel's; release,
# the sunxi_a133 system layer and dc_sunxi, as its build-sunxi-a133.sh picks
# them for a 4.9 kernel with CONFIG_FB
G=$GPU/km
mkdir -p "$G"
tar -C "$G" --strip-components=1 -xzf "$g"
for p in "$BOARD"/gpu-patches/*.patch; do (cd "$G" && patch -p1 -F0 -s --batch < "$p"); done
k M="$G" CONFIG_DRM_IMG_ROGUE=m PVR_SYSTEM=sunxi_a133 modules > "$GPU/build.log" 2>&1 ||
	{ tail -20 "$GPU/build.log"; exit 1; }
cp "$OUT/arch/arm64/boot/Image" "$IMAGES/"
# The gamepad, the GPU's driver, the XR829's Wi-Fi driver (its own 802.11
# layer, xr829_mac, takes mac80211's place) and its Bluetooth: the core, the
# UART transport, XRadio's two helpers, and RFCOMM, which a headset's
# hands-free profile runs on (bluealsa's hfp-ag)
W=$OUT/drivers/net/wireless/xr829
for m in "$OUT/drivers/input/joystick/brick-pad.ko" "$G/pvrsrvkm.ko" "$G/dc_sunxi.ko" \
	"$OUT/net/wireless/cfg80211.ko" "$W/umac/xr829_mac.ko" "$W/wlan/xr829_core.ko" \
	"$W/wlan/xr829_wlan.ko" "$OUT/net/bluetooth/bluetooth.ko" \
	"$OUT/net/bluetooth/rfcomm/rfcomm.ko" \
	"$OUT/drivers/bluetooth/hci_uart.ko" "$OUT/drivers/bluetooth/xradio_btlpm.ko" \
	"$OUT/drivers/bluetooth/xradio_btfdi.ko"; do
	${CROSS_COMPILE}strip --strip-debug -o "$IMAGES/$(basename "$m")" "$m"
done
# Its device tree, and the tree of each handheld its image carries beside it
# (config/handhelds: "ID brick"), whose board differs: sun50iw10p1-trimui-ID.dts
# in the same folder, ID.dtb beside it (the Brick Pro's includes the Brick's)
for dts in /src/buildroot/board/$DEV/dts/sun50iw10p1-trimui-*.dts; do
	id=${dts##*/sun50iw10p1-trimui-}
	dtc -q -I dts -O dtb -o "$IMAGES/${id%.dts}.dtb" "$dts"
done
[ -f "$IMAGES/$DEV.dtb" ] || { echo "build-brick-kernel: no $DEV.dtb (board/$DEV/dts/sun50iw10p1-trimui-$DEV.dts)" >&2; exit 1; }
[ -z "$APPS_LEVEL" ] || strings "$IMAGES/Image" | grep "^Linux version" | grep -q " zyapps=$APPS_LEVEL " ||
	{ echo "$(basename "$0"): the kernel does not state zyapps=$APPS_LEVEL" >&2; exit 1; }
strings "$IMAGES/Image" | grep -m1 "^Linux version"
