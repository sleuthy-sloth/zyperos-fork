#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Assemble out/g350-sdcard.img: the Pixel 2's RK3326 U-Boot (u-boot-px2.bin),
# BatleXP G350 boot script, device trees, panel overlays (panel-0 ST7703 and
# panel-1 NV3051D), and A/B root slots.
set -eu
BOARD_DIR=$(dirname "$0")

cp "$BOARD_DIR/../px2/bootloader/u-boot-px2.bin" "$BINARIES_DIR/"
# The kernel LZ4-compressed too, as the Pixel 2's and the R36S's
# (board/px2/post-image.sh says why): slot a gets it as a/Image
# (genimage.cfg), the system pack as boot/lz4/Image (g350.flavor's
# SYSTEM_BOOT_LZ4). The bootloader above unpacks it at speed
"$HOST_DIR/bin/lz4" -9 -f -q --no-frame-crc "$BINARIES_DIR/Image" "$BINARIES_DIR/Image.lz4"
cp "$BOARD_DIR/g350-boot.txt" "$BINARIES_DIR/"
cp "$BOARD_DIR"/overlays/panel-*.dtbo "$BINARIES_DIR/"
# USB Wi-Fi on AIC8800D80 adapters (package/aic8800): the root has the
# driver for the chip's aliases, its firmware with each file's sum and the
# eject configs for the USB drive they show first, or the image is not made
python3 -I "$BR2_EXTERNAL_PX2_PATH/../scripts/aic8800-check.py" --target "$TARGET_DIR"
sh "$BR2_EXTERNAL_PX2_PATH/board/zyperos/post-image-slots.sh" "$BOARD_DIR" "$BOARD_DIR/boot-slots.cmd"
