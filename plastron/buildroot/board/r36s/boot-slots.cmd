# The R36S's boot.scr tail: board/zyperos/boot-slots.cmd, the slots' boot
# every handheld's card shares, with a panel's overlay laid on the device
# tree after it is loaded. Its own copy, so the Pixel 2's boot script stays
# as it is; a change to the shared one is made here too.
load ${devtype} ${devnum}:${distro_bootpart} ${kernel_addr_r} /${slot}/Image
if test -n "${zy_dtb}"; then
	load ${devtype} ${devnum}:${distro_bootpart} ${fdt_addr_r} /${slot}/${zy_dtb}
	setenv zy_fdt ${fdt_addr_r}
else
	setenv zy_fdt ${fdtcontroladdr}
fi
# The R36S's own: a device tree overlay on the boot partition, where its
# prelude names one (zy_overlay, loaded at zy_ovl_addr) and the file is
# there, as ROCKNIX's overlays/mipi-panel.dtbo for the R36S's other panels,
# applied over its device tree
setenv zy_ovl_ok
if test -n "${zy_overlay}"; then
	if load ${devtype} ${devnum}:${distro_bootpart} ${zy_ovl_addr} /${zy_overlay}; then
		setenv zy_ovl_ok 1
	fi
fi
# None there (no zy_panel= in r36s-boot.txt, no overlays/mipi-panel.dtbo):
# the default panel's, zy_panel_default (boot-prelude.cmd says why it is 4)
if test -z "${zy_ovl_ok}"; then
	if test -n "${zy_panel_default}"; then
		if load ${devtype} ${devnum}:${distro_bootpart} ${zy_ovl_addr} /overlays/panel-${zy_panel_default}.dtbo; then
			setenv zy_ovl_ok 1
		fi
	fi
fi
if test -n "${zy_ovl_ok}"; then
	fdt addr ${zy_fdt}
	fdt resize 8192
	fdt apply ${zy_ovl_addr}
fi
# The parts the board the card names always has (zy_own_board, from its
# zy_board_id: boot-prelude.cmd), over the tree and its panel's overlay
if test -n "${zy_own_board}"; then
	if load ${devtype} ${devnum}:${distro_bootpart} ${zy_ovl_addr} /overlays/board-${zy_own_board}.dtbo; then
		fdt addr ${zy_fdt}
		fdt resize 8192
		fdt apply ${zy_ovl_addr}
	fi
fi
# r36s-boot.txt's zy_board=ID: a genuine board's own parts,
# overlays/board-ID.dtbo, over the tree and its panel's overlay
# (boot-prelude.cmd says which boards; never on a clone's tree)
if test -n "${zy_board}"; then
	if load ${devtype} ${devnum}:${distro_bootpart} ${zy_ovl_addr} /overlays/board-${zy_board}.dtbo; then
		fdt addr ${zy_fdt}
		fdt resize 8192
		fdt apply ${zy_ovl_addr}
	fi
fi
# r36s-boot.txt's zy_light=ID: the colour of the light with its line low on
# the player's board, overlays/light-ID.dtbo, over the tree, its panel's
# and its board's overlays (boot-prelude.cmd says which boards; never on a
# clone's tree)
if test -n "${zy_light}"; then
	if load ${devtype} ${devnum}:${distro_bootpart} ${zy_ovl_addr} /overlays/light-${zy_light}.dtbo; then
		fdt addr ${zy_fdt}
		fdt resize 8192
		fdt apply ${zy_ovl_addr}
	fi
fi
# A charger started the handheld while it was off (the Pixel 2's U-Boot sets
# zy_charge=1: board/px2/u-boot/patches/0005): zycharge=1 on the kernel's
# line, a word without a dot like zytheme's, so the splash finds it in init's
# environment and stays plain, and ZyperOS shows its charging screen (its
# DESIGN.md 11.25). Nothing on any other start, nor with a U-Boot that never
# sets it.
setenv zy_charge_arg
if test "${zy_charge}" = "1"; then setenv zy_charge_arg zycharge=1; fi
# r36s-boot.txt's zy_audio=HP or SPK: the sound output jackswitch holds,
# over its /etc/default/jackswitch (board/r36s/rootfs-overlay); JACK, a
# clone board's (boot-prelude.cmd), follows the headphone jack
setenv zy_audio_arg
if test -n "${zy_audio}"; then setenv zy_audio_arg zyaudio=${zy_audio}; fi
# The chip itself reset the handheld, its watchdog or its thermal cut-off,
# and zypmicrst's restart of the RK817 started it again (U-Boot sets
# zy_reset=chip from the RK817's ON_SOURCE): zyreset= on the kernel's line,
# which plastron's crashlog reports, as the shared tail does. And zytest=,
# the watchdog's test from /zytest.txt (bootstate.cmd), which this copy of
# the tail had left off.
setenv zy_reset_arg
if test -n "${zy_reset}"; then setenv zy_reset_arg zyreset=${zy_reset}; fi
# zy_handheld (boot-prelude.cmd): zyperos.handheld=ID for a handheld the
# card names or its panel does (r36splus for zy_panel=plus, rgb20s for
# zy_panel=rgb20s), so the
# launcher wears its profile; nothing on an R36S
setenv zy_handheld_arg
if test -n "${zy_handheld}"; then setenv zy_handheld_arg zyperos.handheld=${zy_handheld}; fi
# zyperos.board= for MENU > About > Report a Bug, which names the board on
# the Board's form: the Installer's board id (zy_board_id), else the clone
# board's, else the panel's (a panel fits several boards). The last set wins.
setenv zy_board_arg
if test -n "${zy_panel}"; then setenv zy_board_arg zyperos.board=panel:${zy_panel}; fi
if test -n "${zy_clone}"; then setenv zy_board_arg zyperos.board=clone:${zy_clone}; fi
if test -n "${zy_board_id}"; then setenv zy_board_arg zyperos.board=${zy_board_id}; fi
setenv bootargs "root=${zy_root}${zy_part} ${zy_args} zyperos.slot=${slot} zyperos.trial=${trial} ${zy_theme} ${zy_charge_arg} ${zy_audio_arg} ${zy_test} ${zy_reset_arg} ${zy_handheld_arg} ${zy_board_arg}"
booti ${kernel_addr_r} - ${zy_fdt}
