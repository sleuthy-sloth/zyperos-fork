CHECKS += check-a133host
#| the TrimUI Brick's and Smart Pro's USB-C port a USB host as well as its gadget, read from the
#| files the builds use: their kernels (`brick_defconfig`, `smartpro_defconfig` after their patch
#| series) with EHCI and OHCI on the first port, Allwinner's USB manager and CDC NCM, the Brick's
#| with RNDIS and CDC ECM too, for a phone's USB tethering, and every gadget option still there; the AXP2202's drivevbus and vmid (the boost onto the port, as
#| Allwinner's BSP registers them) and its USB supply's Type-C state; their device trees' ehci0 and
#| ohci0 as TrimUI's, their 5 V drivevbus, the manager a device port that scans nothing
#| (`usb_port_type` 0, the role usbrole's alone), the gadget's controller and the manager's ID line
#| and power as they were, the Brick Pro's tree (the Brick's included) leaving that port as it is, its
#| Type-C logic on and the Smart Pro's off; and usbrole in both images, started by init, its defaults the AXP2202's
#| supply and Type-C state, and the gadget's link it owns told the port is a host before the role
#| goes to host and a device after, so the port's own 5 V is never a plug

check-a133host:
	@sh tools/a133host-check.sh
