#!/usr/bin/env python3
"""The R36S's DDR rate, offline (make check-r36s-dmc).

The DDR init blob leaves an RK3326's DDR at 333 MHz, and the Pixel 2's U-Boot,
which the R36S boots, trains no other rate on a plain RK3326 (its FSP_INIT,
u-boot/patches/0004, is for the PX30S alone). So the DDR only leaves 333 MHz
when the kernel's DMC driver asks BL31 to move it, and rk3326.dtsi keeps the
DMC off until a board turns it on. ZyperOS's R36S tree left it off, and the
DDR ran at 333 MHz where the R36S's own firmware runs it at 528 (2026-11-29).

What holds now: the tree the card boots (rk3326-gameconsole-r36s-zyperos.dts,
boot-prelude.cmd's zy_dtb) turns the DMC on, on vdd_logic, with the stock
tree's steps: rk3326-rg351mp-linux.dtb's dmc-opp-table, where 528 MHz at
0.975 V is the one step on (666 and 786 are there with status "disabled"),
and its perfmax asks for 528 in every mode. One step, so the DDR switches
once a boot, 333 to 528 when init's datapart sets performance, and never
after. vdd_logic's range has the step's voltage. The kernel builds the driver
and the DFI it reads, and the R36S's fragment does not turn them off.

The R36S's DDR is DDR3 (its setuplog: OS_REG2 0x6281, type 3), and the
kernel's DFI refused DDR3 since its LPDDR5 commit (v6.18): "unsupported
memory type 0x3", so the DMC's probe failed with -95 and the DDR stayed at 333
on test.8 (2026-11-30). 2-rk3326-039 lists DDR3 as Rockchip's 4.4 kernel
does: no type bit in DDRMON_CTRL, burst length 8.
"""
import os
import re
import sys

PLASTRON = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
BOARD = os.path.join(PLASTRON, "buildroot", "board")
R36S_DTS = os.path.join(BOARD, "r36s", "dts", "rk3326-gameconsole-r36s-zyperos.dts")
R3XS = os.path.join(BOARD, "r36s", "dts", "rk3326-gameconsole-r3xs.dtsi")
RK3326 = os.path.join(BOARD, "px2", "dts", "rk3326.dtsi")
PRELUDE = os.path.join(BOARD, "r36s", "boot-prelude.cmd")
FSP = os.path.join(BOARD, "px2", "u-boot", "patches", "0004-px2-px30s-dmc-fsp.patch")
BOOTLOADER = os.path.join(PLASTRON, "scripts", "build-bootloader.sh")
CONFIG = os.path.join(BOARD, "px2", "linux.config")
FRAGMENT = os.path.join(BOARD, "r36s", "linux-r36s.fragment")
DEFCONFIG = os.path.join(PLASTRON, "buildroot", "configs", "r36s_defconfig")
DATAPART = os.path.join(BOARD, "px2", "rootfs-overlay", "etc", "init.d", "datapart")
DFI_DDR3 = os.path.join(BOARD, "px2", "patches", "linux", "2-rk3326-039-rockchip-dfi-ddr3.patch")

# The stock R36S card's DMC steps that are on, (Hz, uV): its
# rk3326-rg351mp-linux.dtb ("R36S for linux based on Rockchip rk3326"),
# dmc-opp-table, opp-528000000 at opp-microvolt 975000; opp-666000000 and
# opp-786000000 are status = "disabled" there
STOCK_STEPS = [(528000000, 975000)]
LOADER_HZ = 333000000

failed = []


def check(ok, what):
    print(("ok   " if ok else "FAIL ") + what)
    if not ok:
        failed.append(what)


def read(path):
    with open(path) as f:
        return f.read()


def block(text, head):
    """The body of the first node that starts with head, to its closing brace."""
    i = text.find(head)
    if i < 0:
        return ""
    i = text.find("{", i)
    depth, j = 0, i
    while j < len(text):
        if text[j] == "{":
            depth += 1
        elif text[j] == "}":
            depth -= 1
            if not depth:
                return text[i + 1:j]
        j += 1
    return ""


def steps(table):
    out = []
    for body in re.findall(r"opp-\d+ \{(.*?)\};", table, re.S):
        if 'status = "disabled"' in body:
            continue
        hz = re.search(r"opp-hz = /bits/ 64 <(\d+)>;", body)
        uv = re.search(r"opp-microvolt = <(\d+)>;", body)
        out.append((int(hz.group(1)) if hz else 0, int(uv.group(1)) if uv else 0))
    return out


dts = read(R36S_DTS)
dmc = block(dts, "&dmc {")
check('status = "okay";' in dmc, "the R36S's tree turns the DMC on")
check("center-supply = <&vdd_logic>;" in dmc, "its DMC asks vdd_logic for its voltage")
ref = re.search(r"operating-points-v2 = <&(\w+)>;", dmc)
label = ref.group(1) if ref else ""
check(bool(label), "its DMC has a table of its own: %s" % (label or "none"))
table = block(dts, "%s:" % label) if label else ""
have = steps(table)
check(have == STOCK_STEPS,
      "its DMC steps are the stock tree's: %s (stock %s)" % (have, STOCK_STEPS))

prelude = read(PRELUDE)
check(re.search(r"^setenv zy_dtb rk3326-gameconsole-r36s-zyperos\.dtb$", prelude, re.M) is not None,
      "the card boots that tree (boot-prelude.cmd's zy_dtb)")

shared = read(RK3326)
node = block(shared, "dmc: dmc {")
check('compatible = "rockchip,px30-dmc";' in node and "devfreq-events = <&dfi>;" in node,
      "rk3326.dtsi's dmc is the PX30 DMC driver's, on the DFI")

r3xs = read(R3XS)
logic = block(r3xs, "vdd_logic: DCDC_REG1 {")
lo = re.search(r"regulator-min-microvolt = <(\d+)>;", logic)
hi = re.search(r"regulator-max-microvolt = <(\d+)>;", logic)
if lo and hi:
    check(all(int(lo.group(1)) <= uv <= int(hi.group(1)) for _, uv in have),
          "vdd_logic's range (%s to %s uV) has every step's voltage" % (lo.group(1), hi.group(1)))
else:
    check(False, "vdd_logic has a voltage range in the R36S's tree")

# The rate the DMC starts from: the blob's, as FSP_INIT stops on a plain RK3326
check("rk3326_ddr_333MHz_" in read(BOOTLOADER), "the DDR init blob is rkbin's 333 MHz one")
fsp = read(FSP)
check(re.search(r"if \(\(\(readl\(DDR_GRF_CON1\) >> 14\) & 3\) != 3\)\s*\n\+\s*return 0;", fsp) is not None,
      "U-Boot's FSP_INIT does nothing on a plain RK3326, so the DDR starts at 333 MHz")
check(all(hz != LOADER_HZ for hz, _ in have) and len(have) == 1,
      "one step, not the loader's: the probe holds 333 MHz (userspace) and nothing switches after "
      "datapart's one move")

with open(DATAPART) as f:
    check("echo performance > ${DMC:=/sys/class/devfreq/dmc}/governor" in f.read(),
          "datapart sets performance, which moves the DDR to the step")
check('board/px2/rootfs-overlay"' in read(DEFCONFIG), "the R36S's root has the Pixel 2's datapart")

# The DFI must take DDR3, the R36S's memory type, or the DMC's probe fails
# (rockchip_dfi_enable: "unsupported memory type 0x3", -EOPNOTSUPP)
dfi = read(DFI_DDR3)
ctrl = re.search(r"\+\tcase ROCKCHIP_DDRTYPE_DDR3:\n(?:\+.*\n)*?\+\t\tbreak;", dfi)
check(ctrl is not None and all("FIELD_PREP_WM16(DDRMON_CTRL_%s, 0)" % b in ctrl.group(0)
                               for b in ("LPDDR23", "LPDDR4", "DDR4", "LPDDR5")),
      "2-rk3326-039: the DFI takes DDR3 with no memory type bit, as the 4.4 BSP")
check(re.search(r"\+\tcase ROCKCHIP_DDRTYPE_DDR3:\n \tcase ROCKCHIP_DDRTYPE_LPDDR2:\n"
                r" \tcase ROCKCHIP_DDRTYPE_LPDDR3:\n \t\tdfi->burst_len = 8;", dfi) is not None,
      "2-rk3326-039: DDR3's burst length is 8, as LPDDR2/3's")
check(sorted(os.listdir(os.path.dirname(DFI_DDR3))).index(os.path.basename(DFI_DDR3))
      > sorted(os.listdir(os.path.dirname(DFI_DDR3))).index("2-rk3326-036-px30-dmc-devfreq.patch"),
      "2-rk3326-039 applies after 036, which gives the PX30 the DFI")

config, fragment = read(CONFIG), read(FRAGMENT)
for opt in ("CONFIG_ARM_PX30_DMC_DEVFREQ", "CONFIG_DEVFREQ_EVENT_ROCKCHIP_DFI",
            "CONFIG_DEVFREQ_GOV_PERFORMANCE", "CONFIG_DEVFREQ_GOV_USERSPACE"):
    check(re.search(r"^%s=y$" % opt, config, re.M) is not None
          and re.search(r"^(# )?%s(=| is not set)" % opt, fragment, re.M) is None,
          "%s=y, and linux-r36s.fragment leaves it" % opt)

if failed:
    print("r36s-dmc-check: %d failed" % len(failed))
    sys.exit(1)
print("r36s-dmc-check: all passed")
