CHECKS += check-dc-charger
#@ handhelds
#| the R36S's DC port is read as its stock tree has it: ZyperOS's device tree has `dc-charger`, a
#| `gpio-charger` of type Mains on gpio0 PB3 active high (the stock `dc_det_gpio`), the R36S's
#| kernel fragment builds that driver, and the launcher (`RK_DC_ONLINE` in `src/device/r36s.c`,
#| pixel2.c's `charger_online` in `plat_charge_read` and `plat_battery`) and lastoff read its
#| online for the cable; lastoff itself, run with stand-ins, restarts with the charger in, turns off
#| with it out, and turns off with it in when the charge is over (`/tmp/zyperos_stay_off`); and no Charge Limit on each handheld the R36S's image runs (the R36S and
#| the R36S Plus, `config/handhelds`: their profiles' `no_charge_limit`, through main.c's
#| `charge_limit_offered`), as that charger cannot be stopped, and on no other

check-dc-charger:
	@sh tools/dc-charger-check.sh
