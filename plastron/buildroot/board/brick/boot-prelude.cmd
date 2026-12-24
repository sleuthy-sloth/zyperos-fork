# The TrimUI Brick's part of boot.scr, before board/zyperos/bootstate.cmd
# (which slot boots) and board/brick/boot-slot.cmd (the slot's kernel, initramfs
# and device tree): what board/brick/post-image.sh puts in front of them.
#
# The PLLs boot0 starts, at TrimUI's running values (Allwinner's 4.9 kernel
# can't start them itself)
mw.l 0x03001128 0xd1303333; mw.l 0x03001160 0xc0014396; mw.l 0x03001178 0xc001eb85
mw.l 0x03001028 0xa9003100; mw.l 0x03001030 0xa8007403; mw.l 0x03001040 0xa8001803
mw.l 0x03001048 0xa8006203; mw.l 0x03001050 0xa8003701; mw.l 0x03001058 0xa8002301
mw.l 0x03001060 0xa9002401; mw.l 0x03001068 0xa8003101; mw.l 0x03001078 0xa9042701

# The CPU's PLL as the boot loader left it, for Linux to read in
# /proc/device-tree/chosen/brick,pll-cpux
setexpr.l pllcpux *0x03001000

# Where bootstate.cmd reads and writes: the card's boot partition. The Brick's
# U-Boot has no distro boot (u-boot patch 0006), which would set these.
setenv devtype mmc
setenv devnum 0
setenv distro_bootpart 1
# When neither slot starts (board/zyperos/start-refused.cmd): off
setenv zy_off poweroff
# A handheld the card names: zy_handheld=ID in brick-boot.txt on the boot
# partition, the line ZyperOS Installer writes for a handheld this image
# carries beside the Brick (config/handhelds: "ID brick"), the Brick's chip on
# a board of its own. boot-slot.cmd boots that handheld's device tree when the
# slot's system has it, and names the handheld on the kernel's line. Only
# that one line is taken from the file, and the variable is emptied first,
# so only the card names a handheld. Loaded where the kernel goes later, as
# nothing is there yet.
setenv zy_handheld
if load ${devtype} ${devnum}:${distro_bootpart} ${kernel_addr_r} /brick-boot.txt; then
	env import -t ${kernel_addr_r} ${filesize} zy_handheld
fi
# A start a charger alone made, the cable plugged into a Brick or a Smart
# Pro that was off: ZyperOS's charging screen (zycharge=1 on the kernel's
# line, boot-slot.cmd), as on the Pixel 2. SPL leaves the PMIC's power-on
# reason (REG 20: bit 2 the cable, bit 0 the power key) in the RTC's general
# purpose register 5 at every start, under 0x5a43 (u-boot patch 0012,
# TRIMUI_CHARGER_STARTS in both boards' defconfigs); the cable without the
# key is a charger's start. A boot loader without it (one from before patch
# 0012, or the Smart Pro's before 1.1.1) leaves no mark there and powers the
# handheld off again on a charger (patch 0009), so with it no start is a
# charger's. "&" quoted: hush takes a bare one for a syntax error.
setenv zy_charge 0
setexpr.l zy_src *0x07000114
setexpr zy_src ${zy_src} "&" 0xffff0005
if itest ${zy_src} == 5a430004; then setenv zy_charge 1; fi
