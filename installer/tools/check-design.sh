#!/bin/sh
# Whether the installer's page still wears ZyperOS's design, as the rest of
# this repository has it: ui/style.css's color block against the one
# design/tools/designdef.py writes into res/web/app.css (make design), and
# every file the page takes from design/, res/web and site/ there to take
# (tools/design-files.py, which copies them into ui/ before each build).
set -eu
cd "$(dirname "$0")/.."
RES=../res
fail=0
block() { sed -n '/\/\* generated:tokens \*\//,/\/\* \/generated:tokens \*\//p' "$1"; }
A=$(mktemp)
B=$(mktemp)
trap 'rm -f "$A" "$B"' EXIT
block "$RES/web/app.css" > "$A"
block ui/style.css > "$B"
if [ ! -s "$A" ]; then
	echo "check-design: $RES/web/app.css has no generated token block" >&2
	fail=1
elif ! cmp -s "$A" "$B"; then
	echo "check-design: ui/style.css's colors differ from $RES/web/app.css:" >&2
	diff "$A" "$B" >&2 || true
	echo "check-design: copy the block between /* generated:tokens */ and /* /generated:tokens */ over" >&2
	fail=1
fi
[ $fail = 0 ] && echo "check-design: the installer has ZyperOS's colors"
# The fonts, Zyper and the lettering, and the site's 3D handhelds (the
# renderer, the models, their posters and screens, and the list): each one
# where design-files.py takes it from
python3 tools/design-files.py --check || fail=1
exit $fail
