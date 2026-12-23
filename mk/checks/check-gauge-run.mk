CHECKS += check-gauge-run
#| plastron's gauge built as it runs on the R36S, against stand-in files: the R36S's own board file
#| with each path moved under the run's folder, its light a plain file for `red:status`'s
#| brightness (what gpio-leds puts on gpio2 PB5: `1` high, red; `0` low, green, as the stock
#| scripts write gpio 77) beside a stand-in of the LED's device-tree node; green with no setting,
#| red at once on `one=red` and SIGHUP (MENU > LED Lights' Color), green while it charges and red
#| when full, green again without the word, red from the start when the card says so, a part from
#| the FIFO (files moving) in green on the red, and the colour at rest left on the light at a
#| shutdown's TERM; on a clone's node, which names no colours, dark at rest whatever the card says,
#| lit while it charges; on the R36 Ultra's, red and blue each an LED of its own, the blue lit
#| whenever the red is not; and dark at rest where the node names one colour only; Linux only
