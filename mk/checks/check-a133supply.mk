CHECKS += check-a133supply
#| the TrimUI Brick's, Brick Pro's and Smart Pro's system and GPU supply (the AXP2202's DCDC2) as
#| TrimUI's own boot loader sets it: the kernel's driver (patch 0072) built for this computer and
#| probed on made-up chips, the voltage TrimUI's boot0 picks for each version, grade and bin, and none
#| for a chip whose grade is not read or a supply not there yet; the PMIC's PWM mode, one supply's bit
#| alone; and each handheld's device tree, compiled, naming DCDC2 for it, always PWM, and no other

check-a133supply:
	@sh tools/a133supply-check.sh
