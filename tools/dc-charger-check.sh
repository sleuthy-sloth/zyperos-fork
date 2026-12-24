#!/bin/sh
# The R36S's charger: its DC port's line in ZyperOS's device tree, as its
# stock tree has it (the BSP charger's dc_det_gpio, gpio0 PB3, active high),
# the kernel driver for it, and the readers that take that supply's online
# for the cable: the launcher (src/device/r36s.c over pixel2.c) and the last
# step of a power-off (plastron's lastoff). Nothing on this Mac can plug a
# charger into an R36S, so each line is read from the files as they are
# (docs/devices/r36s.md, "Charging").
set -u
cd "$(dirname "$0")/.."
B=plastron/buildroot/board/r36s
Z=$B/dts/rk3326-gameconsole-r36s-zyperos.dts
R=$B/dts/rk3326-gameconsole-r3xs.dtsi
ONLINE=/sys/class/power_supply/dc-charger/online
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }

# Lines that are not comments: no // lines, no /* */ blocks
code() { sed -e 's#//.*##' "$1" | awk '/\/\*/ { c = 1 } !c { print } /\*\// { c = 0 }'; }

# The dc-charger node's body in ZyperOS's tree, from its line to its "};"
node() { code "$Z" | awk '/dc-charger \{/ { on = 1; next } on && /^\t};/ { exit } on'; }
N=$(node)

# 1. The node: a gpio-charger, a Mains supply, on gpio0 PB3 active high (the
# stock tree's dc_det_gpio = <&gpio0 11 0>: the BSP driver counts a charger in
# at level 1 for a flag that is not ACTIVE_LOW), its pin a plain GPIO with no
# pull (ROCKNIX's dc_det, the stock tree's pmic_int pins)
[ -n "$N" ] && ok "ZyperOS's tree has a dc-charger node" || bad "ZyperOS's tree has no dc-charger node"
echo "$N" | grep -q 'compatible = "gpio-charger";' &&
	ok "dc-charger is a gpio-charger" || bad "dc-charger is not compatible = \"gpio-charger\""
echo "$N" | grep -q 'charger-type = "mains";' &&
	ok "dc-charger is a Mains supply, as the BSP's \"ac\"" || bad "dc-charger has no charger-type = \"mains\""
echo "$N" | grep -q 'gpios = <&gpio0 RK_PB3 GPIO_ACTIVE_HIGH>;' &&
	ok "dc-charger reads gpio0 PB3, active high" ||
	bad "dc-charger does not read <&gpio0 RK_PB3 GPIO_ACTIVE_HIGH>"
echo "$N" | grep -q 'pinctrl-0 = <&dc_det>;' &&
	ok "dc-charger's pin is ROCKNIX's dc_det" || bad "dc-charger does not set its pin with <&dc_det>"
code "$R" | grep -q 'dc_det: dc-det {' &&
	code "$R" | grep -q '<0 RK_PB3 RK_FUNC_GPIO &pcfg_pull_none>' &&
	ok "ROCKNIX's dc_det is gpio0 PB3 as a GPIO with no pull" ||
	bad "ROCKNIX's tree has no dc_det on gpio0 PB3 with no pull"
# Nothing else in ZyperOS's tree on the line
[ "$(code "$Z" | grep -c '&gpio0 RK_PB3')" = 1 ] &&
	ok "nothing else in ZyperOS's tree uses gpio0 PB3" ||
	bad "gpio0 PB3 is used more than once in ZyperOS's tree"

# 2. Its driver in the R36S's kernel (the Pixel 2's config leaves it out)
grep -qx 'CONFIG_CHARGER_GPIO=y' $B/linux-r36s.fragment &&
	ok "the R36S's kernel has gpio-charger (CONFIG_CHARGER_GPIO=y)" ||
	bad "board/r36s/linux-r36s.fragment has no CONFIG_CHARGER_GPIO=y"

# 3. The launcher reads that supply's online for the cable: the status bar's
# charging, the charging screen and a power-off onto it (pixel2.c's
# charger_online, RK_DC_ONLINE, the R36S's in r36s.c)
grep -q "^#define RK_DC_ONLINE[[:space:]]*\"$ONLINE\"" src/device/r36s.c &&
	ok "the R36S's launcher reads $ONLINE (RK_DC_ONLINE)" ||
	bad "src/device/r36s.c does not set RK_DC_ONLINE to \"$ONLINE\""
P=src/device/pixel2.c
# A function's body, from its definition's line to its closing brace: a
# declaration ahead of it (a line ending in ';') is not its start
fn() { awk -v f="$1" 'index($0, f) == 1 && !/;[[:space:]]*$/ { on = 1 } on { print } on && /^}/ { exit }' "$P"; }
fn 'static int charger_online(void)' | grep -q 'read_int(dc)' &&
	ok "pixel2.c's charger_online reads RK_DC_ONLINE" ||
	bad "pixel2.c's charger_online does not read RK_DC_ONLINE"
fn 'bool plat_charge_read(' | grep -q 'r->online = charger_online() == 1;' &&
	ok "plat_charge_read's cable is charger_online" ||
	bad "plat_charge_read does not take the cable from charger_online"
fn 'bool plat_battery(' | grep -q 'v = charger_online();' &&
	ok "plat_battery's charging is charger_online" ||
	bad "plat_battery does not take the cable from charger_online"
grep -q 'RK_DC_CHARGING' src/device/pixel2.c src/device/r36s.c &&
	bad "RK_DC_CHARGING is still there: the battery's \"Charging\" never says so with the RK817's input out"

# 4. The last step of a power-off reads it too: a charger in by the end
# restarts the R36S onto the charging screen
grep -qx "ONLINE=$ONLINE" $B/rootfs-overlay/etc/default/lastoff &&
	ok "lastoff reads the DC port ($B/rootfs-overlay/etc/default/lastoff)" ||
	bad "board/r36s's etc/default/lastoff does not say ONLINE=$ONLINE"

# The whole last step, run with its own words and stand-ins for what it
# calls: the cable in restarts the handheld, out turns it off, and a charge
# that is over (the launcher's CHG_STAY_OFF) turns it off with the cable in
L=plastron/buildroot/package/zyperos/zyperos-lastoff
STAY=$(sed -n 's/^#define CHG_STAY_OFF[[:space:]]*"\(.*\)"/\1/p' src/powerscreens.c)
T=$(mktemp -d "${TMPDIR:-/tmp}/lastoff.XXXXXX")
mkdir -p "$T/bin" "$T/tmp" "$T/etc/default" "$T$(dirname "$ONLINE")"
cp $B/rootfs-overlay/etc/default/lastoff "$T/etc/default/lastoff"
for c in umount reboot poweroff; do printf '#!/bin/sh\necho %s >> "%s/did"\n' $c "$T" > "$T/bin/$c"; chmod +x "$T/bin/$c"; done
sed "s#/tmp/#$T/tmp/#g; s#/sys/#$T/sys/#g; s#/etc/#$T/etc/#g" $L > "$T/lastoff"
sed -i.bak "s#/sys/#$T/sys/#g" "$T/etc/default/lastoff"
last() { # ONLINE FILE...: what the last step ends in
	echo "$1" > "$T$ONLINE"; shift
	rm -f "$T/did" "$T"/tmp/*
	for f in "$@"; do : > "$T$f"; done
	PATH="$T/bin:$PATH" sh "$T/lastoff" 2>/dev/null
	sed -n 2p "$T/did"
}
is() { [ "$1" = "$2" ] && ok "the last step: $3" || bad "the last step: $3: it did \"$1\", not \"$2\""; }
is "$(last 1 /tmp/zyperos_poweroff)" reboot "a charger in by the end restarts the handheld onto the charging screen"
is "$(last 0 /tmp/zyperos_poweroff)" poweroff "no charger: off"
[ -n "$STAY" ] || bad "src/powerscreens.c has no CHG_STAY_OFF"
is "$(last 1 /tmp/zyperos_poweroff "$STAY")" poweroff "the charge over: off, the charger still in"
is "$(last 1 /tmp/zyperos_reboot "$STAY")" "" "a restart asked for is init's own, whatever else is there"
rm -rf "$T"
grep -q "^#define LASTOFF[[:space:]]*\"/usr/lib/zyperos/lastoff\"" src/powerscreens.c &&
	grep -q 'zyperos-lastoff $(TARGET_DIR)/usr/lib/zyperos/lastoff' plastron/buildroot/package/zyperos/zyperos.mk &&
	ok "the launcher asks the last step the image installs" ||
	bad "src/powerscreens.c's LASTOFF is not where zyperos.mk installs zyperos-lastoff"

# A charge that is over turns the handheld off on both, whose DC charger
# cannot end one while it is on: the rule is pixel2.c's, for a board that
# says so; the charging screen and the home dark on the cable both ask it
for d in r36s g350; do
	grep -q '^#define RK_DC_ENDS_OFF[[:space:]]*1$' src/device/$d.c &&
		ok "the $d says its DC charger cannot end a charge (RK_DC_ENDS_OFF)" ||
		bad "src/device/$d.c does not set RK_DC_ENDS_OFF to 1"
done
fn 'bool plat_charge_over(' | grep -q 'RK_DC_ENDS_OFF && read_int(RK817_ONLINE) != 1' &&
	ok "plat_charge_over is that charger's alone, never the RK817's" ||
	bad "pixel2.c's plat_charge_over does not ask RK_DC_ENDS_OFF and the RK817's own input"
awk '/case CHARGE_GO_DARK:/ { on = 1 } on { print } /case CHARGE_WAKE:/ { exit }' src/main.c > "${TMPDIR:-/tmp}/dark.$$"
grep -q 'charge_dark_began();' "${TMPDIR:-/tmp}/dark.$$" &&
	grep -q 'charge_dark_over(&a, long_task_busy() ||' "${TMPDIR:-/tmp}/dark.$$" &&
	ok "the home dark on the cable asks it, and not under a job" ||
	bad "main.c's dark home does not ask charge_dark_over"
rm -f "${TMPDIR:-/tmp}/dark.$$"

# 5. No Charge Limit: both the R36S's DC port and the BatleXP G350's single
# USB-C port feed a standalone charger IC beside the RK817 (proven on real
# hardware for both: dc-charger/online=1 while rk817-charger/online=0 and
# in=0 V), so their profiles hide Charge Limit and the launcher sets no limit.
# That charger is its image's device tree's, so every handheld the image runs
# has it (config/handhelds: the R36S Plus on the R36S's, whose stock tree has
# the same dc_det_gpio, gpio0 PB3). Verify the G350's dc-charger chain matches
# the R36S's, and every other handheld keeps the default.
G=plastron/buildroot/board/g350
GZ=$G/dts/rk3326-batlexp-g350-zyperos.dts
code "$GZ" | grep -q 'compatible = "gpio-charger";' &&
	code "$GZ" | grep -q 'gpios = <&gpio0 RK_PB3 GPIO_ACTIVE_HIGH>;' &&
	code "$GZ" | grep -q 'pinctrl-0 = <&dc_det>;' &&
	ok "the G350's tree has dc-charger (gpio-charger on gpio0 PB3, dc_det)" ||
	bad "the G350's tree lacks dc-charger on gpio0 PB3 with dc_det"
grep -qx 'CONFIG_CHARGER_GPIO=y' $G/linux-g350.fragment &&
	ok "the G350's kernel has gpio-charger (CONFIG_CHARGER_GPIO=y)" ||
	bad "board/g350/linux-g350.fragment has no CONFIG_CHARGER_GPIO=y"
grep -q "^#define RK_DC_ONLINE[[:space:]]*\"$ONLINE\"" src/device/g350.c &&
	ok "the G350's launcher reads $ONLINE (RK_DC_ONLINE)" ||
	bad "src/device/g350.c does not set RK_DC_ONLINE to \"$ONLINE\""
grep -qx "ONLINE=$ONLINE" $G/rootfs-overlay/etc/default/lastoff &&
	ok "the G350's lastoff reads dc-charger ($G/rootfs-overlay/etc/default/lastoff)" ||
	bad "board/g350's etc/default/lastoff does not say ONLINE=$ONLINE"
grep -q "^#define DEV_VBUS_IN[[:space:]]*\"$ONLINE\"" $G/usbdrive.h &&
	ok "the G350's usbdrive reads dc-charger ($G/usbdrive.h)" ||
	bad "board/g350/usbdrive.h does not set DEV_VBUS_IN to \"$ONLINE\""
[ ! -e "$G/rootfs-overlay/etc/default/gauge" ] &&
	ok "the G350 ships no etc/default/gauge (no side lights; gauge parks idle)" ||
	bad "board/g350 ships etc/default/gauge even though g350_profile.c sets side_lights = 0"
for f in src/device/*_profile.c; do
	d=$(basename "$f" _profile.c)
	[ "$d" = desktop ] && continue
	img=$(python3 tools/handhelds.py image "$d") || { bad "$f is not a handheld in config/handhelds"; continue; }
	case $img in
	r36s|g350)
		grep -q '^	\.no_charge_limit = true,' "$f" &&
			ok "$d, on the $img's image, offers no Charge Limit (no_charge_limit)" ||
			bad "$f does not set .no_charge_limit = true: it runs on the $img's image, with its DC charger" ;;
	*)
		grep -q 'no_charge_limit' "$f" &&
			bad "$f sets no_charge_limit: only the R36S and G350 images' DC chargers have no limit" ;;
	esac
done
M=src/main.c
mfn() { awk -v f="$1" 'index($0, f) == 1 && !/;[[:space:]]*$/ { on = 1 } on { print } on && /^}/ { exit }' "$M"; }
mfn 'bool charge_limit_offered(void)' | grep -q 'return !plat_profile()->no_charge_limit && plat_charge_limit_supported();' &&
	ok "charge_limit_offered takes the profile's fact and the driver's file" ||
	bad "main.c's charge_limit_offered does not read no_charge_limit and plat_charge_limit_supported"
mfn 'static int charge_limit_load(void)' | grep -q 'if (!charge_limit_offered()) return 0;' &&
	ok "a limit saved where none is offered loads as Off" ||
	bad "charge_limit_load does not return 0 where no limit is offered"
mfn 'void charge_limit_apply(void)' | grep -q 'if (charge_limit_offered()) plat_charge_limit_set' &&
	ok "charge_limit_apply sets the driver's limit only where it is offered" ||
	bad "charge_limit_apply does not go through charge_limit_offered"

# MENU's rows (sys_menu_zyperos_rows) are laid out from a sys_ui of what the
# device has, and src/sysmenu_screen.c builds one wherever it needs them: the
# build, the keys, a jump to a row. Each must hide Charge Limit as
# charge_limit_offered says, or the R36S shows a limit it cannot keep, or a
# key lands one row off the one drawn. How many places there are is the
# file's to choose, so each is found and read: a sys_ui's braces
# ("sys_ui v = {", "(sys_ui){") with the v.x = lines after them in that
# function. A place is MENU's when it sets no_screen_colors, a fact only
# MENU's rows read (a console's rows are built without it).
S=src/sysmenu_screen.c
# C lines with the comments and the strings' insides blanked (a "/*" in a
# string is no comment, a "{" in one no brace); a line stays one line, so a
# line number is the file's
ccode() {
	awk '{
		o = ""; n = length($0)
		for (i = 1; i <= n; i++) {
			ch = substr($0, i, 1)
			if (c) { if (substr($0, i, 2) == "*/") { c = 0; i++ } continue }
			if (q != "") {
				if (ch == "\\") i++
				else if (ch == q) { o = o ch; q = "" }
				continue
			}
			if (substr($0, i, 2) == "/*") { c = 1; i++; o = o " "; continue }
			if (substr($0, i, 2) == "//") break
			if (ch == "\"" || ch == "\047") q = ch
			o = o ch
		}
		q = ""
		print o
	}' "$1"
}
# One line per place: its line, its function, whether it sets
# no_screen_colors, whether it sets no_charge_limit = !charge_limit_offered().
# A sys_ui copied from a call (sys_ui v = menu_dev();) is no place: its facts
# are the call's.
places() {
	ccode "$1" | awk '
	function braces(s,   t) { t = s; return gsub(/\{/, "", t) - gsub(/\}/, "", s) }
	function flush(v) {
		if (!(v in at)) return
		print at[v] "\t" fn[v] "\t" (txt[v] ~ /no_screen_colors[ \t]*=[^=]/) "\t" \
		      (txt[v] ~ /no_charge_limit[ \t]*=[ \t]*![ \t]*charge_limit_offered\(\)/)
		delete at[v]; delete txt[v]; delete fn[v]
	}
	{
		line = $0
		if (d == 0 && line ~ /^[A-Za-z_]/ && match(line, /[A-Za-z_][A-Za-z0-9_]*[ \t]*\(/)) {
			f = substr(line, RSTART, RLENGTH); sub(/[ \t]*\($/, "", f)
		}
		if (open != "") {
			txt[open] = txt[open] "\n" line
			od += braces(line)
			if (od <= 0) { if (open ~ /^\(/) flush(open); open = "" }
		} else if (match(line, /\(sys_ui\)[ \t]*\{/)) {
			k = "(sys_ui)" NR; at[k] = NR; fn[k] = f
			txt[k] = substr(line, RSTART); od = braces(txt[k])
			if (od > 0) open = k; else flush(k)
		} else if (match(line, /(^|[^A-Za-z0-9_])sys_ui[ \t]+[A-Za-z_][A-Za-z0-9_]*[ \t]*[=;]/)) {
			rest = substr(line, RSTART + RLENGTH - 1)
			v = substr(line, RSTART, RLENGTH - 1)
			sub(/^.*sys_ui[ \t]+/, "", v); sub(/[ \t]+$/, "", v)
			flush(v)
			if (rest ~ /^=[ \t]*\{/ || rest ~ /^;/) {
				at[v] = NR; fn[v] = f; txt[v] = rest; od = braces(rest)
				if (od > 0) open = v
			}
		} else {
			for (v in at)
				if (v !~ /^\(/ && line ~ ("(^|[^A-Za-z0-9_.>])" v "\\.[A-Za-z_][A-Za-z0-9_]*[ \t]*=([^=]|$)"))
					txt[v] = txt[v] "\n" line
		}
		d += braces(line)
		if (d == 0) {
			nk = 0
			for (v in at) ks[++nk] = v
			for (i = 1; i <= nk; i++) flush(ks[i])
		}
	}'
}
PL=$(places "$S")
menu=$(printf '%s\n' "$PL" | awk -F'\t' '$3 == 1 { printf "%s%s", s, $2; s = ", " }')
miss=$(printf '%s\n' "$PL" | awk -F'\t' '$3 == 1 && $4 == 0 { printf "%s%s (line %s)", s, $2, $1; s = ", " }')
if [ -z "$menu" ]; then
	bad "$S builds no sys_ui that sets no_screen_colors: no place MENU's rows are laid out from"
elif [ -n "$miss" ]; then
	bad "$S builds MENU's rows from a sys_ui with no no_charge_limit = !charge_limit_offered(): $miss"
else
	ok "MENU's Charge Limit row follows charge_limit_offered in each sys_ui its rows are laid out from ($menu)"
fi
other=$(ccode "$S" | grep -n 'no_charge_limit[[:space:]]*=[^=]' |
	grep -v 'no_charge_limit[[:space:]]*=[[:space:]]*![[:space:]]*charge_limit_offered()[[:space:]]*[,;]')
[ -z "$other" ] && ! ccode "$S" | grep -q 'plat_charge_limit_supported' &&
	ok "nothing in $S hides the row past charge_limit_offered (no plat_charge_limit_supported)" ||
	bad "$S sets no_charge_limit from something else or asks plat_charge_limit_supported${other:+ (line ${other%%:*})}"

if [ "$fails" -gt 0 ]; then
	echo "dc-charger-check: $fails failed"
	exit 1
fi
echo "dc-charger-check: all passed"
