CHECKS += check-battlog
#| the battery's log on the TrimUI Brick, the Brick Pro and the Smart Pro (plastron's
#| `/usr/lib/zyperos/battlog`, the board's `/etc/default/battlog`) on a stand-in board: the
#| power-off's line with the level, the voltage, the status, the cable, whether it came from a game
#| (the launcher's `.playing` with its "off" line) and the AXP2202's registers; the start's lines at
#| their times with the power-on and power-off status too, a line at a jump of the level and at a
#| change of the charger's status, a step of one point no jump; a line as a game starts and as it
#| ends, with its system's tag and the time it ran, never its name, and none for the record a
#| power-off leaves or for a power-off asked over a game; nothing on a board with no settings
#| file and no line or folder while the card is not mounted; only two hex digits from the board's
#| lists ever reach the register file's reader (from 0x100 on, the AXP2202's `axp_reg` writes the
#| chip), every other word refused and given to nothing; the power-off never waits for the lock: held
#| by another process (a stand-in, and flock's own where the computer has it), its line goes at once
#| without registers; the log trimmed to its last lines by the start, never by the power-off; and
#| the order on the Brick: its start after crashlog's, its power-off line in zyperos.init's stop
#| after Diatom's end and before the card is touched, and that stop before the card's unmount
check-battlog:
	@sh tools/battlog-check.sh
