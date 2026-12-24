CHECKS += check-stickcal
#@ handhelds
#| The sticks' calibration (`src/stickcal.h`) through the R36S's stick reader
#| (`src/device/rocknix_sticks.c`): a reach measured at gain 100 turned into the joypad driver's
#| gain that meets full scale at 98% of it, only the directions the database keeps written into
#| their sysfs files at start, a kept value no gain meets left out, and 100 in all eight for the
#| measure (each case from before the readers had a file each, as it was); the unit the reaches are
#| kept in: a driver that says it reads millivolts (`abs_unit`, plastron's
#| 9-px2-joypad-stick-millivolts) keeps them as `stick.mv.*`, converted once from the ADC's count,
#| whose own stay for an older version, and again for a stick that version calibrated or reset
#| after a Roll Back, as the newer calibration counts; none converted without `abs_unit` (an older system on the
#| same device tree, brick-pad), after a Roll Back either; a reader whose
#| sticks take no gains given, read and measured nothing; a learning reader's scale; and the shared files
#| (`src/stickcal.c`, `.h`, the screen, the tutorial step) naming no handheld, no reader and no
#| device path, `src/stickcal.c` reaching the handheld through `plat_stick_gains` alone, each
#| sticks file a build names there and each one there named (`tools/stickcal-modular-check.py`)
