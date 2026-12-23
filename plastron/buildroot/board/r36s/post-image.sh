#!/bin/sh
# Assemble out/r36s-sdcard.img: the Pixel 2's way (board/px2/post-image.sh),
# with the R36S's boot script, device trees and boot partition. Its
# bootloader is the Pixel 2's, made by make bootloader: the same RK3326
# U-Boot ROCKNIX builds for its RK3326 handhelds (the ODROID-GO2 board, with
# the K36 clones'), whose PX30S-only part (its patch 0004) does nothing on a
# plain RK3326. Whether it starts an R36S is the first thing a test card
# tells (docs/devices/r36s.md, "The bootloader").
set -eu
BOARD_DIR=$(dirname "$0")

cp "$BOARD_DIR/../px2/bootloader/u-boot-px2.bin" "$BINARIES_DIR/"
cp "$BOARD_DIR/r36s-boot.txt" "$BINARIES_DIR/"
# The kernel LZ4-compressed too, as the Pixel 2's (board/px2/post-image.sh
# says why): slot a gets it as a/Image (genimage.cfg), the system pack as
# boot/lz4/Image (r36s.flavor's SYSTEM_BOOT_LZ4). The bootloader above
# unpacks it at speed (its U-Boot's patches/0007)
"$HOST_DIR/bin/lz4" -9 -f -q --no-frame-crc "$BINARIES_DIR/Image" "$BINARIES_DIR/Image.lz4"
# The known panels' overlays (overlays/*.dts says where each comes from),
# which r36s-boot.txt's zy_panel= picks from, the clone boards', which
# its zy_clone= picks from, the genuine boards' own, which its zy_board=
# picks from, and their lights' colours, which its zy_light= picks from
cp "$BOARD_DIR"/overlays/panel-*.dtbo "$BOARD_DIR"/overlays/clone-*.dtbo "$BOARD_DIR"/overlays/board-*.dtbo \
	"$BOARD_DIR"/overlays/light-*.dtbo "$BINARIES_DIR/"
# Each clone board's overlay laid on the tree this build made that it goes
# on (the clone tree, or the Y3506 tree for a Y3506 board), with the
# kernel's own fdtoverlay (libfdt's fdt_overlay_apply, as U-Boot's fdt
# apply) and dtc, and the tree that comes out checked line by line
# (scripts/r36s-clone-check.py): a card never carries one that does not apply
set -- "$BUILD_DIR"/linux-*/scripts/dtc
python3 -I "$BR2_EXTERNAL_PX2_PATH/../scripts/r36s-clone-check.py" \
	--base "$BINARIES_DIR/rk3326-gameconsole-r36s-clone-zyperos.dtb" \
	--y3506 "$BINARIES_DIR/rk3326-gameconsole-r36s-y3506-zyperos.dtb" --fdtoverlay "$1/fdtoverlay" --dtc "$1/dtc"
# Built-in Wi-Fi on the clones with Rockchip's RK915 (package/rk915): the
# root has its driver for the card's SDIO alias and both firmware files,
# each with its sum, or the image is not made
python3 -I "$BR2_EXTERNAL_PX2_PATH/../scripts/r36s-rk915-check.py" --target "$TARGET_DIR"
# USB Wi-Fi on AIC8800D80 adapters (package/aic8800): the root has the
# driver for the chip's aliases, its firmware with each file's sum and the
# eject configs for the USB drive they show first, or the image is not made
python3 -I "$BR2_EXTERNAL_PX2_PATH/../scripts/aic8800-check.py" --target "$TARGET_DIR"
# Each genuine board's overlay laid on the R36S's tree this build made,
# after each panel's, as the boot script lays them (scripts/r36s-board-check.py)
python3 -I "$BR2_EXTERNAL_PX2_PATH/../scripts/r36s-board-check.py" \
	--base "$BINARIES_DIR/rk3326-gameconsole-r36s-zyperos.dtb" --fdtoverlay "$1/fdtoverlay" --dtc "$1/dtc"
# boot.scr (with the R36S's own tail, board/r36s/boot-slots.cmd),
# bootstate.txt, genimage, and root B as partition 4
sh "$BR2_EXTERNAL_PX2_PATH/board/zyperos/post-image-slots.sh" "$BOARD_DIR" "$BOARD_DIR/boot-slots.cmd"
