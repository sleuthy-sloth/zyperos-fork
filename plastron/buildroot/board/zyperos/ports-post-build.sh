#!/bin/sh
# The ports' part of a built system (board/zyperos/ports.config), for each
# board's post-build script that has it, the Pixel 2's and the Brick's:
#
#   sh ports-post-build.sh TARGET_DIR
#
# Each step only where the package it is for was built, so a system without
# ports passes through untouched.
set -eu
TARGET_DIR=${1:?usage: ports-post-build.sh TARGET_DIR}

# The system's shell ends its wait when what started it blocks SIGCHLD, as a
# LOVE port's thread does (patches/busybox): the ash just built, run here, in
# the build container, which is aarch64 as the handhelds are. Elsewhere it
# cannot run, and make check-ashwait looks at the patch alone.
if [ "$(uname -m)" = aarch64 ] && [ -x "$TARGET_DIR/bin/busybox" ]; then
	python3 "${0%/*}/../../../scripts/ash-wait-check.py" "$TARGET_DIR/lib/ld-linux-aarch64.so.1" \
		--library-path "$TARGET_DIR/lib:$TARGET_DIR/usr/lib" "$TARGET_DIR/bin/busybox" sh
fi

# PortMaster's LOVE 11.5 runtime was linked against libtheora 1.1, whose
# decoder is libtheoradec.so.1. Buildroot's libtheora is 1.2.0, which renamed
# it libtheoradec.so.2 because its implementation changed, not its interface:
# every symbol keeps its version name, libtheoradec_1.0, which is what
# liblove-11.5.so asks for. So the old name points at the new library.
if [ -e "$TARGET_DIR/usr/lib/libtheoradec.so.2" ]; then
	ln -sf libtheoradec.so.2 "$TARGET_DIR/usr/lib/libtheoradec.so.1"
fi

# Python's parts nothing here runs (it is on the system for PortMaster,
# board/zyperos/ports.config): ensurepip, pip's installer with its own copy
# of pip (1.8 MB), and the turtle module and its demos, which draw with Tk,
# which the system has none of
for py in "$TARGET_DIR"/usr/lib/python3.*; do
	[ -d "$py" ] || continue
	rm -rf "$py/ensurepip" "$py/turtledemo" "$py/turtle.pyc" "$py/turtle.py"
done

# A font where fontconfig looks for one (/usr/share/fonts, its own fonts.conf):
# the menu's, Lexend, which the image has in its ZyperOS folder, by a link.
# Java draws its text with a system font, and with none it stops: UniCiv, on
# PortMaster's Java, ended at its start with "Error: No fonts found".
SEED=usr/share/zyperos/card/ZyperOS
if [ -e "$TARGET_DIR/usr/lib/libfontconfig.so.1" ] && [ -f "$TARGET_DIR/$SEED/menu.ttf" ]; then
	mkdir -p "$TARGET_DIR/usr/share/fonts/zyperos"
	ln -sfn "../../../../$SEED/menu.ttf" "$TARGET_DIR/usr/share/fonts/zyperos/menu.ttf"
fi

# /roms, the folder every port script and PortMaster itself names
# (/roms/ports/PortMaster, ZyperOS's res/portmaster/control.txt): the card's
# Roms. The card is exFAT, which matches names without regard to case, so
# /roms/ports is the Ports shelf's Roms/Ports. A link in the image, as the
# squashfs root can make nothing at boot. Only on a system with bash, which
# the ports' part brings: a system without ports has no use for it.
if [ -e "$TARGET_DIR/bin/bash" ]; then
	ln -sfn mnt/SDCARD/Roms "$TARGET_DIR/roms"
fi

# The system's name for PortMaster: OS_NAME=ZyperOS in os-release. Our
# control.txt (ZyperOS's res/portmaster/control.txt) sources PortMaster's
# device_info.txt and then says CFW_NAME="ZyperOS", which picks
# libgl_ZyperOS.txt (gl4es with SDL's window) and mod_ZyperOS.txt. But some
# port scripts source device_info.txt again after control.txt (Stardew
# Valley's), and its guess, from os-release, was Buildroot: the port got
# PortMaster's default gl4es settings (its GBM mode), gl4es found no
# extensions, and MonoGame stopped with NoSuitableGraphicsDeviceException.
# device_info.txt reads OS_NAME before NAME, for a system whose NAME is its
# base's (UnofficialOS, JELOS), so with it the guess is ours too.
#
# In double quotes, as ROCKNIX and JELOS write theirs. os-release(5) takes a
# value with no quotes too, but PortMaster's stable release (2026.06.23-0015,
# the one its installers and pm-install.py install) reads only a quoted one:
# its GUI's harbourmaster takes os-release's lines by ^KEY="VALUE"$
# (hardware.py, new_device_info) and its device_info.txt by
# grep '^OS_NAME=".*"' | cut -d'"' -f 2. Unquoted, its GUI named the system
# Unknown and its device_info.txt gave an empty CFW_NAME.
osr="$TARGET_DIR/usr/lib/os-release"
if [ -e "$TARGET_DIR/bin/bash" ] && [ -f "$osr" ]; then
	grep -v '^OS_NAME=' "$osr" > "$osr.new" || true
	echo 'OS_NAME="ZyperOS"' >> "$osr.new"
	mv "$osr.new" "$osr"
fi
