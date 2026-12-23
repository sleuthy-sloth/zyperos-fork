/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * The rule usbrole follows: when the one USB-C port may be a host.
 *
 * Host means the Pixel 2 puts power out on the port, so it must never happen
 * while anything puts power in (a computer or a charger can damage the
 * board), and it must never feed a computer. The Pixel 2 has no Type-C port
 * controller: the "pin" is the USB PHY's ID input, and a Mac's port that
 * takes the sink side looks exactly like a DAC that wants power. Measured on
 * 2026-11-10 (usbrole's data build, 9 plugs of a Mac): a Mac on its sink
 * side waits 10, 16, 34 seconds and more for power, the ID line shows one
 * edge for it as for a DAC, and the Mac shows itself only once it is fed
 * (as a USB device, "Product: Mac", 1.9 s after host). Waiting cannot tell
 * them apart and feeding is the only test, so the port is never a host on
 * its own: the launcher asks the player (What did you plug in?: USB
 * Accessory, or Computer), and only USB Accessory for this plug lets it be
 * one; or the setting Automatic, after the plug's settle.
 *
 *  - Nothing is known for the first UR_GRACE_MS after usbrole starts:
 *    device.
 *  - Each time the pin goes to "wants power", that is a new plug, with a
 *    number. Nothing about the plug before it carries over: "it had power a
 *    moment ago" says nothing about what is plugged in now (a cable swapped
 *    for an adapter in a second, a wall charger), measured 2026-11-10.
 *  - A plug may be asked about (can_ask) while the pin says so, no power
 *    comes in, no charger detection (SDP, CDP, DCP) is up, every reading was
 *    made, and no computer has shown up on the bus during it. Host only
 *    then, and only on the launcher's answer for that plug (ur_grant), or,
 *    with the setting Power Automatically (ur_state.auto_mode), once it has
 *    held UR_SETTLE_MS.
 *  - Once host, the power reading is the port's own, so it is not asked:
 *    the pin going back, or a computer turning up on the bus, ends it, and a
 *    computer keeps that plug device until it ends.
 *  - A computer seen on the bus also pauses Automatic for the port
 *    (ur_state.paused) until the port has been empty, pin 0 and no power
 *    in, for UR_REST_MS, or the launcher's answer comes for a plug. While
 *    paused, a plug is asked about instead. 2026-11-10, Automatic on the
 *    device: the Mac on its sink side, fed and seen, dropped its port when
 *    the power went, came back half a second later as a new plug, was fed
 *    after its settle, and so on every 4.5 s until it was unplugged.
 *
 * Pure: no files, no clock of its own. tests/rule-check.c replays plugs.
 */
#ifndef USBROLE_RULE_H
#define USBROLE_RULE_H

#define UR_GRACE_MS   3000u
#define UR_SETTLE_MS  2000u     /* Power Automatically: a plug's wait first */
#define UR_REST_MS    3000u     /* empty this long ends a pause (above) */

typedef struct {
	int pin;        /* the PHY's USB-HOST cable: 1 wants power, 0 not, -1 unreadable */
	int vbus;       /* power coming in (rk817-charger online): 1, 0, -1 unreadable */
	int charger;    /* the PHY saw a computer's port or a charger: SDP, CDP or DCP */
	int computer;   /* a computer on the bus as a USB device (only while host) */
} ur_sense;

typedef struct {
	unsigned start;        /* the first decision */
	unsigned plug;         /* the number of the plug that wants power, 0 none yet */
	unsigned granted;      /* the plug the launcher said USB Accessory for, 0 none */
	unsigned since;        /* since when the plug may be asked about, 0 not */
	int      pin_was;      /* the pin at the last decision */
	int      computer;     /* a computer showed up on the bus during this plug */
	int      can_ask;      /* the plug may be asked about now */
	int      host;         /* what it asks for now */
	int      auto_mode;    /* Power Automatically, as the launcher says */
	int      paused;       /* Automatic paused: a computer was seen (above) */
	unsigned empty_since;  /* since when the port is empty, 0 not empty */
	int      started;
} ur_state;

enum { UR_DEVICE = 0, UR_HOST = 1 };

/* The role the port should have now. *again_ms is when to look again with
 * no event from the kernel (the grace or a settle running out), 0 for not. */
int ur_decide(ur_state *s, const ur_sense *in, unsigned now_ms, unsigned *again_ms);

/* The launcher's USB Accessory for plug `plug`: kept only when it is the
 * plug that may be asked about now; the next ur_decide makes it host. True
 * when kept. */
int ur_grant(ur_state *s, unsigned plug);

/* ROLE=host, ROLE=device, or ROLE=demand, a line of its own in
 * /etc/default/usbrole's text: "host", "device", "demand", or NULL for
 * none (the pin is followed). */
const char *ur_fixed_role(const char *text);

typedef struct {
	int wanted;     /* launcher requested host mode: 1 on, 0 off */
	int seen_dev;   /* a non-modeswitch, non-computer accessory enumerated in host mode */
	int computer;   /* a computer (Mac) showed up on the host bus */
	const char *idle; /* the role at rest, NULL "none" (the G350's cold port); "device"
	                   * for zyusbrole=demand, whose computers meet a device */
	int bat_min;    /* the port's 5 V only over this battery, mV at rest (UR_BAT_MIN_MV), 0 no limit */
	int look;       /* the start looks for an accessory (ur_demand_start) */
	int looking;    /* it does now: */
	unsigned look_until; /* until then, UR_LOOK_MS after the bus was last seen with a device */
} ur_demand;

/* The port's 5 V comes from the battery through the RK817, and a low battery
 * gives more current for the same power. A 2548 restarted by itself four
 * times, each as its Wi-Fi adapter joined a network with the battery at 3.5
 * to 3.6 V at rest (1.1.3-y3506usb.1, 2026-12-22 and 23), and never at 4.1 V.
 * Most likely the system's voltage gave way: the board's 3.3 V needs more
 * than that in, and the RK817 lets no more than a set current out of the
 * battery (3 A as it starts, register 0xec). An estimate, no measurement:
 * 3.45 V under a load of 3 A across UR_BAT_MOHM is 3.8 V at rest, the least
 * the port stays on over; the test card's log sets the real one. A voltage,
 * not the level: the level said 39 % where the voltage said 15 %. */
#define UR_BAT_MIN_MV  3800
/* and turned on only this much over it, so the accessory's own load does not
 * turn it off again */
#define UR_BAT_STEP_MV 50
/* The battery and its path, at the least the logs give (110 to 240 mOhm): the
 * voltage at rest is then never read higher than it is */
#define UR_BAT_MOHM    113

/* How long the start's look waits for an accessory with the port's 5 V on,
 * from its start and from each device seen: a dongle that shows a CD drive
 * first is off the bus a moment before it comes back as itself */
#define UR_LOOK_MS     8000u

typedef struct {
	int vbus;             /* external power in: 1, 0, -1 unreadable */
	int dev_held;         /* /run/usbrole/device held by a live launcher */
	int link_busy;        /* LINK_GADGET bound or bind/unbind job running */
	int accessory;        /* non-root-hub, non-computer, non-modeswitch USB device on bus */
	int bus_any;          /* any non-root-hub USB device on bus (including modeswitch CD-ROM) */
	int computer;         /* Apple Mac on host bus (ur_is_computer) */
	int bat_mv;           /* the battery at rest (ur_bat_rest), -1 unreadable; read only with bat_min */
	unsigned now;         /* the caller's clock, ms */
	const char *role_now; /* current role switch text ("host", "device", "none") */
	const char *udc_state;/* current gadget controller state */
} ur_demand_in;

/* Parse "on"/"1" (*on = 1) or "off"/"0" (*on = 0) from /run/usbrole/host. Returns 1 if valid. */
int ur_demand_parse(const char *text, int *on);

/* Apply a host demand request. Turning off always succeeds; turning on is refused (returns 0)
 * while external power is present/unreadable (vbus != 0), device mode is held (dev_held), or the
 * battery is low (ur_demand_low). */
int ur_demand_set(ur_demand *d, int on, int vbus, int dev_held, int bat_mv);
/* The battery is too low, or unreadable, for the port's 5 V: to stay on while the port is wanted,
 * to turn on otherwise. Never with no limit (bat_min 0). */
int ur_demand_low(const ur_demand *d, int bat_mv);
/* What the launcher may hear of `want` ("host" or at rest), the port's own 5 V being `own5v` (1 on,
 * 0 off, -1 unreadable), so that it never says to charge into a port that still gives power: nothing
 * yet while the port goes to rest with it on; the role; or the role and that the battery is low. */
#define UR_TELL_NOTHING 0
#define UR_TELL_ROLE    1
#define UR_TELL_LOW     2
int ur_demand_tell(const ur_demand *d, const char *want, int bat_mv, int own5v);

/* Decide role ("host", "device", or "none") for ROLE=demand. At rest, and
 * back from a computer or an accessory unplugged, d->idle ("none" when NULL). */
const char *ur_demand_want(ur_demand *d, const ur_demand_in *in, const char **why);
/* At usbrole's start, with no power coming in (`vbus` 0), a battery for it and
 * no computer on the bus: an accessory already on it (`accessory`: usbrole
 * started again) is kept powered, as if the launcher had asked for host. And
 * with `look` an empty port is a host for a look, as nothing on a device's
 * port can say it is there without power: an accessory that shows up is kept
 * the same, and with none in UR_LOOK_MS the port is at rest again. True when
 * it is a host now. */
int ur_demand_start(ur_demand *d, int vbus, int accessory, int computer, int bat_mv, unsigned now);

/* A power supply's uevent (KEY=VALUE lines) as one line for the kernel's
 * log, into out (n bytes, always ended): "POWER_SUPPLY_" taken off each key,
 * a space between, and the values that move by themselves (voltages,
 * currents, the charge level and counters, the temperature, the times)
 * left out, so the line changes only when a fact does: what comes in, what
 * is online, the charger's type and state. Cut at n - 1. */
void ur_uevent_line(const char *uevent, char *out, unsigned long n);

/* With one role for good (ROLE= in the defaults), the role the port should
 * have now: "device" for ROLE=device; for ROLE=host, "device" while the
 * launcher's request is alive (asked: a screen holds the port for a
 * computer, File Transfer), while power is coming in from the other end or
 * its reading failed (vbus != 0, where the board's defaults set
 * VBUS_YIELD=1 for a single port shared with charging whose supply reads
 * only incoming power and never the port's own 5 V), and after a hold while
 * the port is a device already and a computer's session is still on it (the
 * gadget controller "default", "addressed" or "configured"): back to host
 * then would put the port's 5 V against the computer's on its cable.
 *
 * When VBUS_YIELD=1 (ur_fixed_vbus_want) and incoming power drops to 0 while
 * the controller is in "device" (or "none") with a stale session on the
 * gadget ("default", "addressed", or "configured" — e.g. cable unplugged on
 * a board whose u2phy_otg is disabled so dwc2 overrides B-session valid to 1
 * and stays stuck in High-Speed mode), it returns "none" (USB_ROLE_NONE) so
 * dwc2 clears its B-session override, triggers Session End Detected, and
 * resets the gadget to "not attached" / full-speed pull-up before returning
 * to "device" (if still held) or "host" (if released).
 *
 * Host otherwise: no request, no power coming in, and the session ended (the
 * cable out reads "suspended" or "not attached"). *why, when not NULL, is
 * the reason in words. ur_fixed_want is for boards without VBUS sensing (a
 * port whose charger is separate, or cannot read incoming power). */
const char *ur_fixed_vbus_want(const char *fixed, int asked, int vbus, const char *role_now,
                               const char *udc_state, const char **why);
const char *ur_fixed_want(const char *fixed, int asked, const char *role_now,
                          const char *udc_state, const char **why);

/* 1 when a USB device on the host bus is a computer (an Apple Mac whose port
 * took the device/UFP side: vendor "05ac" and product "Mac", "MacBook Pro",
 * "MacBook Air", "Mac mini", "Mac Studio", "Mac Pro", "iMac", etc.; not an
 * iPhone, iPad, or Apple USB-C audio/video adapter). Trailing whitespace is
 * ignored. */
int ur_is_computer(const char *vendor, const char *product);

/* The launcher's request (/run/usbrole/device): the process id written in
 * it, 0 for an empty or a junk one */
long ur_request_pid(const char *text);
/* Whether the request holds the port: its process id, still alive (a
 * launcher that stopped, a crash or a restart, holds nothing) */
int ur_request_held(const char *text);

/* The power on a USB supply's input from its voltage_avg in microvolts (the
 * RK817's VUSB ADC on the R36S, which charger_online misses while the RK817
 * itself feeds the pin), in words that change only when the fact does:
 * "0 V" under 0.5 V, "some, under 4 V" under 4 V, else "5 V"; "-" for a
 * failed reading (uv < 0). */
const char *ur_vbus_words(long uv);

/* The battery under a USB accessory's load, from the RK817's own registers
 * (the kernel's voltage_avg and current_avg are its reading of the last 8 s,
 * and a battery that gives way under a dongle's radio takes under one): the
 * battery's voltage and current, the system rail's and the port's voltage,
 * each the RK817's average of a second. */
typedef struct {
	int bat_mv, bat_ma; /* the current out of the battery negative */
	int sys_mv, port_mv;
	int cpu_c;          /* the caller's, -1 for unknown */
	/* What a second's average hides, as the RK817 keeps it since the start */
	int low;            /* the system's voltage was under its low limit (cfg0's, 3.2 V) once */
	int limit;          /* the battery's current reached the discharge limit once */
	int plug;           /* now: the RK817 sees a cable's power on the port */
} ur_power;
/* From registers 0x93-0x96 (the calibration), 0x78-0x7b (the battery) and
 * 0x7e-0x81 (USB's and the system's), as rk817_charger.c works them out. 0
 * when there is no calibration to work with */
int ur_power_read(const unsigned char vcal[4], const unsigned char bat[4], const unsigned char rails[4],
                  ur_power *out);
/* The three from registers 0xf0 (status), 0xf8 and 0xfa (what happened, which
 * nobody clears while the kernel has those two masked): bits 6, 7 and 7 */
void ur_power_flags(unsigned char status, unsigned char sts0, unsigned char sts1, ur_power *out);
/* The battery's voltage at rest from its voltage under this load, mV; -1 for
 * a reading that is no battery's (under 2.5 V, over 5 V) */
int ur_bat_rest(const ur_power *p);
/* Whether `now` is worth a line, `ms` after `last` (NULL for none yet): as the
 * role turns or a flag changes; on a host when it moved (20 mV, 100 mA; the
 * rails 100 mV) or after 10 s; on a device after 60 s */
int ur_power_due(const ur_power *last, const ur_power *now, int host_last, int host, unsigned ms);
void ur_power_line(const ur_power *p, int host, char *out, unsigned long n);

/* The DWC2's registers as "NAME = 0x..." lines ("GOTGCTL = 0x000980dc",
 * usbrole's dwc2_line, which reads only the mode's own: a register of the
 * other mode raises the controller's mode mismatch) as one line in words,
 * only what a fact is made of, so it changes only when one does: the
 * mode it is in (GINTSTS's current mode bit alone: the frame numbers and the
 * other bits move), the
 * sessions and the ID it sees and whether the B session is the driver's
 * override (GOTGCTL), whether a device role is forced (GUSBCFG), its pull-up
 * (DCTL), the device side's suspend and speed (DSTS), and the host port's
 * power, connection and enabling, with a device on it its suspend and speed,
 * and an over-current (HPRT0). Registers not found are left out;
 * "-" when none is. Cut at n - 1. Not the D+ D- lines: they move with every
 * packet on the bus, so a line with them changed each second a stick was
 * in, and usbrole wrote its 15-line block each time (ur_dwc2_lines). */
void ur_dwc2_line(const char *regdump, char *out, unsigned long n);

/* The D+ D- lines as the same registers read them at that moment, a
 * sample, not a fact: "device side D+ 1 D- 0" (DSTS), "host port D+ 0 D-
 * 0" (HPRT0), "; " between, "-" for neither. And in host mode the frame
 * timer (HFNUM read twice, as HFNUM and HFNUM2): ", frame timer running"
 * while the port sends start-of-frames, "standing" while it sends none.
 * usbrole says them under its facts, and they never make a block of their
 * own. Cut at n - 1. */
void ur_dwc2_lines(const char *regdump, char *out, unsigned long n);

/* And the USB2 PHY's (ur_usb2phy_line): its line state and its status
 * register whole, "D+ 1 D- 0 (status 0x00080819)", "status unread" when
 * negative. Cut at n - 1. */
void ur_usb2phy_lines(long status, char *out, unsigned long n);

/* The heading of usbrole's block of the port's facts (all its fact lines,
 * `facts`, and the last block's, `last`): the first one's when none was
 * said yet, "changed" when a fact did, NULL when none did: the same facts
 * are never written again, whenever they are looked at. A block each
 * second after a plug said the same lines over and over, and 8 of them in
 * 0.35 s as a stick's uevents came, more than the kernel's 32 KB ring. */
const char *ur_facts_head(int said, const char *facts, const char *last);

/* A KEY=value line's value in /etc/default/usbrole's text, its quotes (" or
 * ') taken off, into out (n bytes, always ended): 1 when the key is there
 * with a value, else 0 and out "". A board names its diagnostics this way
 * (FACTS_REGULATORS, FACTS_PX30_USB2PHY: its rootfs-overlay's file). */
int ur_default(const char *text, const char *key, char *out, unsigned long n);

/* A regulator's sysfs facts as words, into out: "enabled, 5000000 uV,
 * 1 user"; each part left out when its file was not read (NULL), "-" when
 * none was. Cut at n - 1. */
void ur_regulator_line(const char *state, const char *microvolts, const char *users,
                       char *out, unsigned long n);

/*
 * A ZyperOS handheld fed by another one's port (2026-12-03). The fed
 * one's PHY sees a computer's port there (BC1.2: SDP) and its charger takes
 * 1.5 A, which the other one's boost draws from its battery on top of its own
 * game: the host restarted on its RK817's undervoltage reset. A computer's
 * port must keep giving 1.5 A, and only a bound gadget lets the two ends
 * tell each other apart, so:
 *
 *  - the fed one binds its gadget each time power comes in from a data port
 *    (SDP or CDP; not a charger, DCP), where its board names the gadget
 *    (FED_GADGET in /etc/default/usbrole): ur_fed_power;
 *  - its gadget offers two configurations, the same network in both: a
 *    computer takes the first, and the handheld that feeds it UR_FED_CONFIG,
 *    "Fed by a handheld" (board/px2's S40usbgadget), which its kernel sets
 *    at the first SET_CONFIGURATION for a ZyperOS handheld directly on its
 *    port (9-px2-usbfed-3-host-configuration.patch, built into the Pixel 2's
 *    and the R36S's kernels), so the fed one never sees the first in between;
 *  - the fed one, its gadget now in that configuration, caps its charger's
 *    input (FED_INPUT_UA, the stock 450 mA) until the cable comes out, when
 *    the kernel lets the cap go (9-px2-usbfed-2-rk817-input-cap.patch):
 *    ur_fed_cap. It learns the configuration from the gadget's own
 *    "configuration" (9-px2-usbfed-1-gadget-configuration.patch), read when
 *    the UDC's state changes;
 *  - and it tells the launcher, whose Computer Connected waits for a
 *    configuration and is never asked on UR_FED_CONFIG: fed= in its state
 *    line, ur_fed_word.
 */
#define UR_FED_CONFIG 2

typedef struct {
	int data_was;   /* the last reading: power in from a data port */
	int capped;     /* this cable's input capped already */
} ur_fed;

/* A reading of the port: power in (vbus: 1, 0, -1 unreadable) and whether
 * the PHY saw a data port (SDP or CDP). 1 when the gadget should be bound
 * now: power has just come in from a data port, the first reading included
 * (a start with the cable in). An unreadable power changes nothing; power
 * gone ends the cable (its cap is the kernel's to let go). */
int ur_fed_power(ur_fed *f, int vbus, int data);

/* The gadget's configuration as the host set it (0 none, -1 unreadable),
 * with power in (vbus): 1 when the cable's input should be capped now, the
 * host having picked UR_FED_CONFIG; once a cable, whatever the write does
 * (a kernel that refuses it says so once, not at every look). */
int ur_fed_cap(ur_fed *f, int vbus, int configuration);

/* fed= for the launcher (src/usbpower.h): "-" where the board binds no
 * gadget or its configuration cannot be followed (told 0); "no" without
 * power in from a data port (data, ur_fed's data_was); "wait" with it, the
 * gadget not configured yet (0) or unreadable (-1, not bound yet); then
 * "handheld" on UR_FED_CONFIG and "computer" on any other. */
const char *ur_fed_word(int told, int data, int configuration);

/* The RK3326's (PX30's) USB2 PHY's OTG port from its two GRF registers, as
 * the kernel's phy-rockchip-inno-usb2 reads them (rk3328_phy_cfgs, the
 * PX30's): status at +0x120 (line state bits 5:4, D+ the low one, which
 * ur_usb2phy_lines says; the ID pin bit 6, 1 high (a B device), 0 grounded
 * (an A device); B-valid bit 9; A-valid bit 10; the port's UTMI host
 * disconnect bit 7, 0 while a high-speed device's terminations are on the
 * lines and 1 with none, where the RK3568's second PHY, the same register's
 * layout, has its OTG port's utmi_hstdet in Rockchip's driver, and the host
 * port's is bit 19 in both) and control at +0x100 (bits
 * 15:0, phy_sus: 0 the controller's own UTMI, 0x1d1 suspended by the PHY's
 * driver). Negative for a register not read. Into out, cut at n - 1. */
void ur_usb2phy_line(long status, long control, char *out, unsigned long n);

/*
 * A port whose role is Allwinner's otg manager's (the TrimUI Brick's and the
 * Smart Pro's A133, its 4.9 kernel: no role switch and no extcon). Its
 * otg_role reads "usb_host", "usb_device" or "null" and takes the first two;
 * the board's device tree leaves the manager's own scan off (usb_port_type
 * 0), so the role changes only when usbrole writes it. What is on the other
 * end is the PMIC's Type-C logic's: the USB supply's scope (the kernel's
 * AXP2202 patch 0060), "System" when this end took the source, a sink there
 * (an OTG adapter, a USB-C accessory, another handheld waiting for power),
 * "Device" when this end took the sink, a source there (a charger, a
 * computer), "Unknown" for nothing or no Type-C logic (the Smart Pro's is
 * off). The same rule as the Pixel 2's pin decides (ur_decide), and:
 *
 *  - the pin is a sink on CC ("System");
 *  - power comes in when the supply says so (online), and also as soon as
 *    a source is on CC ("Device"), before its 5 V is up: the port's own 5 V
 *    must never meet a charger's or a computer's, and the CC says it first;
 *  - an unreadable scope is an unreadable pin, an unreadable online with no
 *    source on CC an unreadable power: never host on either;
 *  - the role is written only to change it, and never "usb_device" over
 *    "null": the manager makes the port a device by itself at its start, and
 *    a write then would take the device down and up again under a
 *    computer's cable.
 */

/* The supply's scope text (its line end left out; NULL for unreadable) and
 * its online (1, 0, -1 unreadable) as the pin and the power the rule takes;
 * the charger and computer fields are left as they are */
void ur_otg_sense(const char *scope, int online, ur_sense *in);

/* otg_role's text as the rule's role: "host" for usb_host, "device" for
 * usb_device, "none" for null or anything else (no role yet) */
const char *ur_otg_role(const char *otg_role);

/* What to write to otg_role to have the role `want` ("host" or "device")
 * when it reads `otg_role`: "usb_host", "usb_device", or NULL for nothing
 * (the role is so already, or it is the manager's own start's to make) */
const char *ur_otg_write(const char *otg_role, const char *want);

/* usb_modeswitch for a device that starts in a mode of no use here (a Wi-Fi
 * adapter that shows a CD drive with its Windows driver first, 0bda:1a2b),
 * as usb_modeswitch_data's udev rule has it run: for a whole USB device whose
 * id the dispatcher has a config for.
 *
 * The kernel's event for a whole device bound, msg its len bytes as recv()
 * gave them ("bind@<devpath>" and its 0-ended KEY=value fields): 1 for
 * SUBSYSTEM=usb and DEVTYPE=usb_device with a PRODUCT, its name (the
 * devpath's last part, "1-1") into name and its id from PRODUCT
 * ("bda/1a2b/200") as "0bda:1a2b" into id; else 0. The bind and not the add:
 * the kernel sends it once the device's interfaces are made, which the
 * dispatcher reads first (the class of the first one). */
int ur_switch_event(const char *msg, unsigned long len, char *name, unsigned long name_n,
                    char *id, unsigned long id_n);

/* 1 when one of dirs (NULL-ended) has a config for id ("0bda:1a2b"): a file
 * whose name starts with it, a plain one ("0bda:1a2b") or one with an
 * attribute to match ("05c6:1000:uMa=Option"), as usb_modeswitch_dispatcher
 * looks them up (ConfigGet, "<id>*" in /etc/usb_modeswitch.d and then
 * /usr/share/usb_modeswitch). */
int ur_switch_config(const char *const *dirs, const char *id);

/* 1 for a device alias usbrole loads a driver for, as udev would: a USB
 * device's ("usb:v0BDAp8179..."), and an SDIO card's ("sdio:c00v0296d5347"),
 * a Wi-Fi chip soldered on the board's sdio slot (Rockchip's RK915 on the
 * R36S clones that carry one) whose driver is a module too. Nothing else. */
int ur_module_alias(const char *alias);

#endif
