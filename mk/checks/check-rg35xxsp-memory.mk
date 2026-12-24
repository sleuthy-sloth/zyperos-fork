CHECKS += check-rg35xxsp-memory
#| the RG35XX SP's two memories (`tools/rg35xxsp-memory-check.sh`): the boot loader's choice between
#| LPDDR4 at 1.1 V and LPDDR3 at 1.2 V (`u-boot/patches/0003`) built for this computer and run on
#| made-up pins, 1.2 V only for ten reads of an LPDDR3 board; and U-Boot's tree and Linux's, for both
#| panels, leaving the memory's supply at either voltage

check-rg35xxsp-memory:
	@sh tools/rg35xxsp-memory-check.sh
