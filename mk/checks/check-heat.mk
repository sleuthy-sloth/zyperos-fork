CHECKS += check-heat
#| "Getting hot": the 85 C trip, two readings in a row, the hysteresis under 80 C, five quiet
#| minutes, the poll's clock; MENU > System > Slow Down At's choices (`src/throttle.h`:
#| 85, 90 and 95 C on a tree at 85 C, the handheld's default until one is saved, the steps
#| round), and the warning said at the trip it moves to, again only after the chip cooled 5 C under it
