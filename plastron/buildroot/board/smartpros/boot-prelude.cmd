# The TrimUI Smart Pro S's part of boot.scr, before board/zyperos/bootstate.cmd
# (which slot boots) and board/smartpros/boot-slot.cmd (the slot's kernel,
# initramfs and device tree): what board/brick/post-image.sh puts in front of
# them for this board.
#
# Where bootstate.cmd reads and writes: the card's boot partition. Its U-Boot
# has no distro boot (CONFIG_DISTRO_DEFAULTS off), which would set these.
setenv devtype mmc
setenv devnum 0
setenv distro_bootpart 1
# When neither slot starts (board/zyperos/start-refused.cmd): off
setenv zy_off poweroff
