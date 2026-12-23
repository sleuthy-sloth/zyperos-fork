#!/bin/sh
# The TrimUI Smart Pro S's part of ZyperOS's card script: sourced by
# launch.sh (sd/zyperos/launch.sh) before anything else, never run.
# mk/payload.sh puts it beside launch.sh as ZyperOS/device.sh.
#
# Its own system (plastron's board/smartpros): Allwinner's 5.15 kernel for
# the A523, its display on DRM, as the GKD Pixel 2's, so the launcher, Diatom
# and your PICO-8 draw through KMS with ARM's Mali driver, which ZyperOS
# Installer puts on the card. Its Wi-Fi and Bluetooth are its own chip, the
# AIC8800, whose drivers come in when each is on, after ZyperOS's first
# frame; Bluetooth's parts are the Brick's (sd/brick/device.sh): the loop that
# keeps a remembered headset connected and tells ZyperOS where the sound can
# go. Ports run as on the Pixel 2, on its DRM display: PortMaster's files,
# portkeys, the loading screen held, and a port's picture turned onto its
# panel.

export USERDATA_PATH=$SDCARD/.userdata/smartpros
export SDL_VIDEODRIVER=kmsdrm SDL_RENDER_DRIVER=opengles2
# .asoundrc named as a top-level ALSA config file, as on the Brick
# (sd/brick/device.sh says why): the .asoundrc in HOME, which launch.sh sets
# to USERDATA_PATH
export ALSA_CONFIG_PATH=/usr/share/alsa/alsa.conf:$USERDATA_PATH/.asoundrc

# A charger plugged in during a power-off: plastron's lastoff, the
# power-off's last step (/etc/default/lastoff names the AXP2202's USB input,
# as on the Brick), restarts it for the charging screen
HAS_OFF_PENDING=1
HAS_ZYHOME=1       # HOME, or MENU+START held: zyhome reads them from src/device/smartpros_input.h
HAS_PORTS=1        # bash and the rest in its image (plastron's board/zyperos/ports.config); its
                   # EGL, OpenGL ES and GBM are ARM's Mali driver's, the card's closed file
HAS_PORTMASTER=1   # its files in this payload (ZyperOS/portmaster, src/device/smartpros_build.c)
HAS_PORTKEYS=1     # portkeys in this payload: its keys, POWER and MENU over a port (tools/pkdev_smartpros.c)
HAS_PORT_STILL=1   # plastron's DRM splash holds the loading screen (--still), as on the Pixel 2
HAS_PORT_TURN=1    # its 720x1280 panel is mounted turned: plastron's SDL2 turns a port's frames onto it
HAS_USBDRIVE=1     # Flash Drive: the image's usbdrive, with its facts (plastron's board/smartpros/usbdrive.h)
# Your PICO-8 (ZyperOS/pico8/PICO-8.sh): its panel off the DRM display, as on
# the Pixel 2, and sppad's pad as SDL knows it (BUS_VIRTUAL, "Smart Pro S
# Gamepad", its CRC-16 9969), the d-pad's four from SDL's button 11
# (src/device/smartpros_input.h)
export ZYPEROS_SDL_PAD="06006999536d6172742050726f205300,Smart Pro S Gamepad," ZYPEROS_SDL_PAD_CRC=9969 \
	ZYPEROS_SDL_PAD_DPAD=11

# The boot partition, which the system keeps read-only at /boot for its
# closed files: what ZyperOS Installer left there for a card's first start
# (launch.sh: your PICO-8), already there
device_boot_mount() { [ -d /boot ] && BOOT_DIR=/boot; }

WIFI_DOWN="the radio did not come up"

# Bluetooth at boot, when it was left on: the system's script brings it up
# (the modules, dbus, the chip attached, bluetoothd, bluealsa), then the
# reconnect loop, as on the Brick. Off needs nothing: the radio is off from
# power-on.
bt_on() {
	/etc/init.d/bluetooth start > /dev/null 2>&1 || {
		echo "bt: Bluetooth did not come up" >> "$LOG"
		return 1
	}
	# The headsets' PCMs again, now that their bonds can be read: they live
	# on plastron's state partition, which Bluetooth's start mounts
	command -v bt_write_asoundrc > /dev/null && bt_write_asoundrc
	sleep 3          # let both profiles register with BlueZ before any connect
	command -v bt_reconnect > /dev/null && bt_reconnect
}

# The headsets' ALSA config and the reconnect loop, bt-alsa.sh's, which
# ZyperOS runs too after a pair or a forget and when Bluetooth is turned on
# from its screen. Tested first: `.` on a missing file ends a
# non-interactive shell. Without it the boot goes on, with game sound on the
# speaker.
[ -f "$ZYPEROS_DIR/bt-alsa.sh" ] && . "$ZYPEROS_DIR/bt-alsa.sh"

# The radios once ZyperOS has drawn its first frame, which is when plastron's
# splash ends, as on the Smart Pro: the chip's drivers and firmware stay out
# of ZyperOS's way to its first frame. Bounded: a splash that never ends (no
# ZyperOS drawing) holds them 20 s at most.
radios_after_splash() {
	i=0
	while [ $i -lt 200 ] && pidof splash > /dev/null; do
		sleep 0.1
		i=$((i + 1))
	done
	[ "$WIFI" = 1 ] && wifi_on &
	[ "$BLUETOOTH" = 1 ] && bt_on &
}

# The headsets' PCMs BEFORE start_resident: alsa-lib caches its config at
# the first PCM open (sd/brick/device.sh says more). Only when bt-alsa.sh was
# there to source.
device_resident() {
	command -v bt_write_asoundrc > /dev/null && bt_write_asoundrc
}
# And the radios at all only when one of them was left on (boot.env)
device_radios() {
	{ [ "$WIFI" = 1 ] || [ "$BLUETOOTH" = 1 ]; } && radios_after_splash
}
