# The TrimUI Smart Pro S's load and boot, after board/zyperos/bootstate.cmd
# chose ${slot} (a or b) and ${zy_part} (root A's partition 2 or root B's 4),
# as the Brick's (board/brick/boot-slot.cmd says each step's reason): the
# kernel LZ4-compressed, unpacked straight to where it runs (under 32 MB,
# unlz4's bound here), the initramfs rootswitch (/rdinit), which mounts
# ${zy_part} as the root, and the board's device tree. If anything here
# fails, U-Boot's own boot command boots slot a's uncompressed Image.
#
# The kernel's line: its console on UART0 (ttyAS0, the BSP's name) at
# loglevel 1; cma=128M, clk_ignore_unused and pd_ignore_unused as TrimUI's
# own line has them (its U-Boot environment, setargs_mmc, firmware 1.0.1),
# for the display's and the GPU's buffers and for the clocks and power
# domains the BSP's drivers take over as they probe. No earlycon, no
# initcall_debug and no slub_debug, which TrimUI's line has and a start
# pays for. U-Boot's own times (CONFIG_BOOTSTAGE_FDT) ride in the tree's
# /bootstage, which the system's start copies into /tmp/boot-times.
# The packed kernel, else the plain one: as board/brick/boot-slot.cmd says
setenv zy_kernel
if load ${devtype} ${devnum}:${distro_bootpart} ${kernel_comp_addr_r} /${slot}/Image.lz4 &&
   unlz4 ${kernel_comp_addr_r} ${kernel_addr_r} 0x2000000; then
	setenv zy_kernel 1
else
	if load ${devtype} ${devnum}:${distro_bootpart} ${kernel_addr_r} /${slot}/Image; then setenv zy_kernel 1; fi
fi
if test -n "${zy_kernel}" &&
   load ${devtype} ${devnum}:${distro_bootpart} ${ramdisk_addr_r} /${slot}/initramfs.cpio.gz && setenv rdsize ${filesize} &&
   load ${devtype} ${devnum}:${distro_bootpart} ${fdt_addr_r} /${slot}/smartpros.dtb; then
	fdt addr ${fdt_addr_r}
	fdt resize 4096
	# A new root waiting on the card, a developer's (rootswitch writes it to
	# root A, then removes this marker): taken when slot a boots, only
	setenv rootupdate
	if test "${slot}" = "a" && size ${devtype} ${devnum}:${distro_bootpart} root-update; then
		setenv rootupdate " rootupdate=1"
	fi
	setenv bootargs "console=ttyAS0,115200 loglevel=1 rdinit=/rdinit cma=128M clk_ignore_unused pd_ignore_unused bootscr=1${rootupdate} zyperos.root=/dev/mmcblk0p${zy_part} zyperos.slot=${slot} zyperos.trial=${trial} ${zy_theme}"
	booti ${kernel_addr_r} ${ramdisk_addr_r}:${rdsize} ${fdt_addr_r}
fi
