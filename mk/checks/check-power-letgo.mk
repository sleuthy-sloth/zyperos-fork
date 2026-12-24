CHECKS += check-power-letgo
#| POWER let go after a flush, on the real launcher in desk mode's dummy window: a start a charger
#| made (the charging screen, POWER held, the hand off it on the home) turns off at the next press,
#| and in Hold mode POWER let go before its second under MENU as it opens turns nothing off, and held
#| after it does. An opening screen and a start throw the buttons' queue away and forget what was
#| held; POWER's let-go still reaches the state the turn-off reads (`plat_flushed_up`,
#| `src/inengine.c`). Every wait is for an event, never a time
#
# An R36S started from its charging screen did nothing at the first POWER on
# the home, and turned off at the second (2026-12-23)
check-power-letgo: native
	@python3 tools/power-letgo-check.py
