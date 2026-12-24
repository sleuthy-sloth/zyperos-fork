CHECKS += check-pmfix
#| PortMaster's own fix for a port.json that keeps it shut, put into its stable release before it
#| starts (`res/portmaster/pm-fix.py`, launch.sh's pm_fix): that release's info.py ends with KeyError,
#| ValueError or AttributeError on port.json files with no runtime, no attr or a version that is no
#| number, and reads every one once fixed; the fix goes into a PortMaster that has started and into a
#| pylibs.zip not yet unpacked, once, and leaves another release or a changed file alone

check-pmfix:
	@python3 -I tools/pmfix-check.py
