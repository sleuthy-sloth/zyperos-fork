CHECKS += check-stickcal
#@ handhelds
#| The sticks' calibration (`src/stickcal.h`) through the R36S's stick reader
#| (`src/device/rocknix_sticks.c`): a reach measured at gain 100 turned into the joypad driver's
#| gain that meets full scale at 98% of it, only the directions the database keeps written into
#| their sysfs files at start, a kept value no gain meets left out, and 100 in all eight for the
#| measure (each case from before the readers had a file each, as it was); the unit the reaches are
#| kept in, `mV` for a joypad on an ADC (its node's `io-channels`), whose driver reads millivolts
#| since plastron's 9-px2-joypad-stick-millivolts: reaches kept with no unit, the ADC's count, converted
#| once at the start, deleted only where they cannot be, left alone without `io-channels` (brick-pad); a reader whose
#| sticks take no gains given, read and measured nothing; a learning reader's scale; and the shared files
#| (`src/stickcal.c`, `.h`, the screen, the tutorial step) naming no handheld, no reader and no
#| device path, `src/stickcal.c` reaching the handheld through `plat_stick_gains` alone, each
#| sticks file a build names there and each one there named (`tools/stickcal-modular-check.py`)
