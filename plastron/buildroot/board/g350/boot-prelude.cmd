# SPDX-License-Identifier: GPL-3.0-or-later
# The BatleXP G350's part of boot.scr; board/g350/boot-slots.cmd follows.
setenv kernel_addr_r 0x02200000
setenv zy_root /dev/mmcblk0p
# When neither slot starts (board/zyperos/start-refused.cmd): off, as
# board/px2/boot-prelude.cmd says
setenv zy_off 'mw.l ff18001c 7f; mw.l ff180000 9; echo boot: off; mw.l ff180100 21f440; mw.l ff180000 1; mw.l ff180010 3; md.l ff18001c 1; md.l ff18001c 1; md.l ff18001c 1; mw.l ff180000 11'
setenv zy_dtb rk3326-batlexp-g350-zyperos.dtb
# Custom panel overlay drop-in (overlays/mipi-panel.dtbo) or zy_panel=0|1
setenv zy_overlay overlays/mipi-panel.dtbo
setenv zy_ovl_addr 0x0a200000
setenv zy_args "rootfstype=squashfs ro rootwait console=ttyS2,1500000 console=tty1 panic=10 loglevel=7 watchdog.open_timeout=60"
# User/tester settings on G350BOOT (zy_panel=, zy_audio=, zy_dtb=, zy_args=, zy_pmicrst=)
if load ${devtype} ${devnum}:${distro_bootpart} ${kernel_addr_r} /g350-boot.txt; then
	env import -t ${kernel_addr_r} ${filesize}
fi
# Arm PMIC reset on watchdog/thermal reset (stock G350 wires soc_slppin_rst
# on GPIO0_A4 fn 2 + rk817_slppin_rst identically to Pixel 2 and R36S).
if test "${zy_pmicrst}" != "0"; then
	zypmicrst
fi
# zy_panel=0 (ST7703) or zy_panel=1 (NV3051D) selects overlays/panel-N.dtbo
if test -n "${zy_panel}"; then
	setenv zy_overlay overlays/panel-${zy_panel}.dtbo
fi
# Default panel is 0 (ST7703, from stock rk3326-batlexp-linux.dtb). If a unit
# stays black, set zy_panel=1 in g350-boot.txt for the NV3051D rev 1 panel
# (from stock rk3326-batlexp-linux1.dtb).
setenv zy_panel_default 0
