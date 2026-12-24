CHECKS += check-portruntimes
#| the runtimes a port needs and does not have (`res/portmaster/port-runtimes.sh` and `.py`,
#| `port-env.sh`, `port-patch.sh`), run in bash with a card in a scratch folder and a server with
#| made-up ones: `port-env.sh`, which bash reads before each script a port starts, changes nothing
#| for any but its patch script; two missing, one, or half of one come before the patch script
#| runs, whole and compared; with no network, a cut download, no room or a wrong MD5 the script
#| does not run, no half file stays, and PortMaster's patch window names every one still missing; a
#| patch script that failed, in each of the ways the ports' do ("Patching process failed." with a
#| period, 63 of them), is said to have failed, where the window said it was complete; and a
#| runtime a start script mounts comes first, or a box says why and the port ends. Skipped with no
#| bash 5

check-portruntimes:
	@python3 -I tools/portruntimes-check.py
