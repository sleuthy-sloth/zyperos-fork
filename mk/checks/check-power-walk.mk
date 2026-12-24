CHECKS += check-power-walk
#| MENU > System > Power Button in the real launcher (tools/power-walk-check.py), desk mode's dummy
#| window with a stand-in for the power chip's register: as the Pixel 2 (an RK817 come with 500 ms)
#| the start sets the shortest, the row has no value to step, A opens the page, Turn On goes Press
#| and Hold 0.5 s into the chip and Turn Off turns Press and Hold over; as the Brick (an AXP717) Turn
#| On goes round its four times; with no chip to reach the page is Turn Off alone (builds the host launcher)

check-power-walk: native
	@python3 tools/power-walk-check.py
