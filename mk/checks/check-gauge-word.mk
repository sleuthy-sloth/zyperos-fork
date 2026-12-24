CHECKS += check-gauge-word
#| the AXP2202 gauge's coulomb counter word in the kernel's log on the TrimUI Brick, the Brick Pro
#| and the Smart Pro (plastron's `0074-AXP2202-the-gauge-s-counter-word-in-the-log.patch`), as
#| plastron's `make gauge-word-check` holds it: `axp2202_fg_word` and `axp2202_fg_say` taken out of
#| the patch and run against a power chip of registers; the one write is TrimUI's (0x2e to FG_ADDR)
#| and nothing else is written, every FG register under the driver's lock and the lock let go;
#| 0x0000 and 0xffff in range, any other word ran over, the gauge_word file's word the counter's and
#| not the one the old address held; the level and the voltage with VBAT's top two bits masked; no
#| battery model loaded, or FG_ADDR not reading back, is "not read" with the level and voltage
#| still said
