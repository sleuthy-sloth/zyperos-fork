# The TrimUI Brick's load and boot, after board/zyperos/bootstate.cmd chose
# ${slot} (a or b) and ${zy_part} (root A's partition 2 or root B's 4). The
# kernel LZ4-compressed (Image.lz4, 4.1 MB for 8.8), unpacked straight to
# where it runs: U-Boot reads the card at about 17 MB/s, and the smaller file
# saves 194 ms of reading for 33 ms of unpacking (with U-Boot's patch 0010).
# The initramfs is rootswitch (/rdinit), which mounts ${zy_part} as the root.
# The device tree: the image's own (brick.dtb), or the one of the handheld
# the card names (boot-prelude.cmd's zy_handheld), <ID>.dtb beside it in the
# slot, when the slot's system carries that handheld. The kernel's line then
# names it (zyperos.handheld=ID), and ZyperOS's launcher wears its profile
# (src/profile.c). A slot whose system does not carry it boots as the Brick
# and names none.
setenv zy_dtb brick.dtb
setenv zy_handheld_arg
if test -n "${zy_handheld}" && size ${devtype} ${devnum}:${distro_bootpart} /${slot}/${zy_handheld}.dtb; then
	setenv zy_dtb ${zy_handheld}.dtb
	setenv zy_handheld_arg " zyperos.handheld=${zy_handheld}"
fi
# The kernel as it is packed, else the plain Image beside it, which U-Boot's
# own boot command starts from slot a: start-refused.cmd, after this, tries the
# other slot and then turns off, so that command (u-boot patch 0011) is left
# for a card whose boot.scr does not load.
setenv zy_kernel
if load ${devtype} ${devnum}:${distro_bootpart} ${kernel_comp_addr_r} /${slot}/Image.lz4 &&
   unlz4 ${kernel_comp_addr_r} ${kernel_addr_r} 0x2000000; then
	setenv zy_kernel 1
else
	if load ${devtype} ${devnum}:${distro_bootpart} ${kernel_addr_r} /${slot}/Image; then setenv zy_kernel 1; fi
fi
if test -n "${zy_kernel}" &&
   load ${devtype} ${devnum}:${distro_bootpart} ${ramdisk_addr_r} /${slot}/initramfs.cpio.gz && setenv rdsize ${filesize} &&
   load ${devtype} ${devnum}:${distro_bootpart} ${fdt_addr_r} /${slot}/${zy_dtb}; then
	fdt addr ${fdt_addr_r}
	fdt resize 4096
	fdt rsvmem add 0x40000000 0x40000
	# The Brick's own storage (the eMMC, sdc2 at 04022000) is never touched:
	# brick.dtb has no node for it at all, so Linux never sees it. Keep it out
	# of the device tree.
	fdt set /chosen brick,pll-cpux "${pllcpux}"
	# A new root waiting on the card, a developer's (rootswitch writes it to
	# root A, then removes this marker): taken when slot a boots, only
	setenv rootupdate
	if test "${slot}" = "a" && size ${devtype} ${devnum}:${distro_bootpart} root-update; then
		setenv rootupdate " rootupdate=1"
	fi
	# A charger's start (boot-prelude.cmd's zy_charge): zycharge=1, a word
	# without a dot, which the splash finds in init's environment and
	# ZyperOS on /proc/cmdline for its charging screen (src/powerscreens.c,
	# charge_boot), as board/zyperos/boot-slots.cmd gives the Pixel 2's
	setenv zy_charge_arg
	if test "${zy_charge}" = "1"; then setenv zy_charge_arg " zycharge=1"; fi
	setenv bootargs "console=ttyS0,115200 loglevel=1 rdinit=/rdinit cma=64M bootscr=1${rootupdate} zyperos.root=/dev/mmcblk0p${zy_part} zyperos.slot=${slot} zyperos.trial=${trial} ${zy_theme}${zy_charge_arg}${zy_handheld_arg}"
	booti ${kernel_addr_r} ${ramdisk_addr_r}:${rdsize} ${fdt_addr_r}
fi
