CHECKS += check-handheld-names
#@ handhelds
#| the names people know a handheld by and the words printed on its board (`config/handheld-names`),
#| which the site's Devices page finds a handheld by: every page of `site/handhelds` and every board
#| of the installer is in one line, no board is in two, and a name two lines share has its line that
#| tells them apart

check-handheld-names:
	@python3 mk/handheld_names.py --check
