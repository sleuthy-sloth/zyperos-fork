CHECKS += check-rg35xxsp-boot
#| the RG35XX SP's slot boot (`board/rg35xxsp/boot-slot.cmd`) run the way U-Boot runs it, the few
#| commands it uses stubbed over a made-up card: a whole slot loads and boots, with the device tree of
#| the panel that `rg35xxsp-boot.txt` names (`check-refused-start` has the slot that does not start)
