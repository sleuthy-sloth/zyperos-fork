/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * usbrole: the USB port is a host while something that wants power is
 * plugged into it, and a device otherwise.
 *
 * The Pixel 2's one USB-C port is both: a device to a computer (charging, and
 * the networking development runs over) and a host to a USB-C DAC. The USB
 * PHY tells them apart by the ID pin and reports it as its extcon's USB-HOST
 * cable, but nothing in the kernel acts on it: the dwc2 controller takes its
 * role from the role switch. This sets the role from the pin, once at startup
 * and then on every change, as ROCKNIX does on this device. It sleeps on the
 * kernel's uevents in between.
 *
 * It asks for host only while USB-HOST reads 1, so the port never supplies
 * power while a computer or a charger is powering it, which ROCKNIX warns can
 * damage the board. And the pin is not enough on its own: plugged into a
 * computer by a USB-C cable, it read 1 for a moment as the plug settled, and
 * the port went host for 4 to 10 seconds with the computer powering it, the
 * computer seeing nothing meanwhile (2026-11-05). And on 2026-11-10 it went
 * host with a Mac on the cable whose port had taken the sink side, and fed
 * it: such a Mac looks exactly like a DAC. When the port may be a host is
 * rule.c's. A plug that wants power and gives none is asked about by the
 * launcher (What did you plug in?: USB Accessory, or Computer), and only USB
 * Accessory for that plug makes it one, with every safety rule still
 * holding; or, with MENU > USB Accessories on Automatic, the plug having
 * waited UR_SETTLE_MS under the same rules (a computer that shows up on the
 * bus then ends it at once).
 *
 * The launcher and usbrole meet in /run/usbrole, root's alone (0700, made
 * and checked here): usbrole writes "state" (the plug's number, whether it
 * may be asked about, the readings, whether a computer showed up during the
 * plug, the role and the setting), and the launcher writes "host" with the
 * plug's number for USB Accessory, which usbrole reads once and deletes, and
 * "mode" ("auto" or "ask") for the setting. usbrole stays the only writer of
 * the role.
 *
 * And when a DAC's sound card appears, it turns the DAC's own playback volume
 * to full: the volume the player moves is a software one in front of it
 * (asound.conf's pcm.usb), the same for every DAC.
 *
 * Or one role for good, where the port has no pin to follow: ROLE=device or
 * ROLE=host in /etc/default/usbrole (a board's rootfs-overlay, which says
 * why). Nothing is asked about then, and the rest below works as ever. A
 * port that is a host for good yields to the launcher while it holds the
 * port for a computer (DEVICE_FILE, its process id: the launcher's
 * src/usbport.h), yields while incoming power is present when the board sets
 * VBUS_YIELD=1 (with SUPPLY= naming an external charger supply that reads 0
 * while the port sources its own 5 V), and stays a device after a hold while
 * a computer's session is on the cable (rule.c, ur_fixed_vbus_want).
 *
 * And a ZyperOS handheld fed by another one's port (rule.h, ur_fed_*): where
 * the board's DEFAULTS name its gadget (FED_GADGET) and the cap (FED_INPUT_UA),
 * it binds the gadget each time power comes in from a data port, and caps
 * its charger's input once the handheld that feeds it has picked the
 * gadget's configuration for that (UR_FED_CONFIG), read from the gadget's
 * "configuration" whenever the UDC's state changes, and says in its state
 * line which it is (fed=), so the launcher's Computer Connected waits for
 * the configuration and is not asked for a handheld. (The handheld that
 * feeds it sets that configuration in its kernel, at the first
 * SET_CONFIGURATION: 9-px2-usbfed-3-host-configuration.patch.) The bind,
 * which can wait on the USB stack, is a child's, never waited for, so the
 * role is never held up behind it.
 *
 * And it loads the driver for anything plugged in that has one as a module,
 * by the alias the kernel gives the device, as udev would: a USB Wi-Fi
 * adapter's, whose driver and wireless stack are modules so a boot without
 * one starts none of it, and a Wi-Fi chip's on the board's SDIO slot (the
 * RK915 on the R36S clones that carry one), which the kernel finds at boot.
 * Everything else here is built in, and modprobe finds nothing to load for
 * it.
 *
 * And the gadget's link, where the board's DEFAULTS name the gadget
 * (LINK_GADGET, and SUPPLY for the cable's power: the TrimUI Brick's and the
 * Smart Pro's): usbrole is then the one writer of its UDC file and of the
 * controller's soft_connect, following the cable and taking ZyperOS's and
 * usbdrive's requests (link.h says why, linkio.h how). Their role is the
 * otg manager's (below); while the port is a host, the link stands aside:
 * the power on the cable is then the port's own, and no plug. A port with
 * no role to set (ROLE=device, or a kernel without the otg manager) has the
 * role's part above off, and the link is all it follows.
 *
 * And it runs usb_modeswitch for a device that starts in a mode of no use
 * here, as usb_modeswitch_data's udev rule (40-usb_modeswitch.rules) has udev
 * do it: a Wi-Fi adapter that shows a CD drive with its Windows driver first
 * (0bda:1a2b, an RTL8821CU's), which the dispatcher ejects so that it comes
 * back as the Wi-Fi device, whose driver the alias above then loads. The
 * same program the rule runs (/lib/udev/usb_modeswitch), for a device whose
 * id the dispatcher has a config for, in the dispatcher's own folders.
 *
 * Or a port whose role is Allwinner's otg manager's (otg_role, the TrimUI
 * Brick's and the Smart Pro's 4.9 kernel: no role switch, no extcon), whose
 * other end the PMIC's Type-C logic tells (PIN=cc: the board's USB supply's
 * scope, SUPPLY= in DEFAULTS): the same rule, a sink on CC its pin and a
 * source on CC power coming in (rule.h, ur_otg_*).
 */
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/i2c.h>
#include <linux/i2c-dev.h>
#include <linux/netlink.h>
#include <poll.h>
#include <signal.h>
#include <sound/asound.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/inotify.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "linkio.h"
#include "rule.h"

/* Room for a directory name of the most a name can be, 255 */
static char host_state[320];   /* the USB-HOST cable's state file */
static char ext_state[320];    /* its extcon's every cable: SDP=1, CDP=0, ... */
static char role_file[320];    /* the role switch */
#define RUN_DIR    "/run/usbrole"
#define STATE_FILE RUN_DIR "/state"
#define HOST_FILE  RUN_DIR "/host"
#define DEVICE_FILE RUN_DIR "/device"  /* the launcher holds the port for a computer */
#define MODE_FILE  RUN_DIR "/mode"
static int run_ok;             /* RUN_DIR is root's own directory */
static const char *fixed_role; /* "host", "device", or "demand", or NULL */
static int demand_mode;        /* ROLE=demand: cold device default, sticky host on request */
static ur_demand demand;
static int vbus_yield;         /* VBUS_YIELD=1: ROLE=host yields to device while SUPPLY is online */
#define DEFAULTS   "/etc/default/usbrole"
/* Power coming in from the other end: a computer or a charger. The supply is
 * the board's (SUPPLY= in DEFAULTS, the AXP2202's "axp2202-usb" on the TrimUI
 * Brick and Smart Pro), the RK817's charger where it names none. */
#define SUPPLY_DEFAULT "rk817-charger"
static char vbus_in[320];      /* its "online" */
/* Its input current limit, which a write caps for the cable in (the
 * kernel's 9-px2-usbfed-2-rk817-input-cap.patch) */
static char input_limit[320];
/* The role is Allwinner's otg manager's (its otg_role), and the pin the
 * PMIC's Type-C state (the supply's scope, PIN=cc in DEFAULTS): rule.h's
 * ur_otg_* */
static int otg;
static char scope_file[320];
/* The gadget's link, usbrole's alone where the board names the gadget
 * (LINK_GADGET= in DEFAULTS): link.h says why, linkio.h how */
static char link_gadget[200];
static ul_io gadget_link;
static int link_on;
/* A port with no role to set where the board names the gadget's link: a
 * device for good (ROLE=device) with no role switch, or the otg manager's
 * port (PIN=cc) on a kernel without the manager. No role, no pin and no
 * facts to follow, only the link */
static int role_off;

static void log_to_kernel(const char *text)
{
	int fd = open("/dev/kmsg", O_WRONLY | O_CLOEXEC);

	if (fd >= 0) {
		if (write(fd, text, strlen(text)) < 0) { /* nowhere to say so */ }
		close(fd);
	}
}

static int read_line(const char *path, char *out, size_t n)
{
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	ssize_t got;

	if (fd < 0)
		return -1;
	got = read(fd, out, n - 1);
	close(fd);
	if (got < 0)
		return -1;
	out[got] = '\0';
	out[strcspn(out, "\n")] = '\0';
	return 0;
}

/* Allwinner's otg manager (drivers/usb/sunxi_usb/manager), its platform
 * driver's folder: its device has otg_role */
#define OTG_DRIVER "/sys/bus/platform/drivers/otg manager"

/* The USB-HOST cable, among every extcon's cables, and the role switch */
static int find_files(void)
{
	DIR *d;
	struct dirent *e;

	if ((d = opendir("/sys/class/extcon"))) {
		while ((e = readdir(d)) && !host_state[0]) {
			for (int i = 0; i < 16; i++) {
				char path[320], name[32];

				snprintf(path, sizeof path, "/sys/class/extcon/%s/cable.%d/name",
				         e->d_name, i);
				if (read_line(path, name, sizeof name) < 0)
					break;
				if (strcmp(name, "USB-HOST"))
					continue;
				snprintf(host_state, sizeof host_state,
				         "/sys/class/extcon/%s/cable.%d/state", e->d_name, i);
				snprintf(ext_state, sizeof ext_state,
				         "/sys/class/extcon/%s/state", e->d_name);
				break;
			}
		}
		closedir(d);
	}
	if ((d = opendir("/sys/class/usb_role"))) {
		while ((e = readdir(d)) && !role_file[0]) {
			if (e->d_name[0] == '.')
				continue;
			snprintf(role_file, sizeof role_file, "/sys/class/usb_role/%s/role",
			         e->d_name);
		}
		closedir(d);
	}
	/* No role switch: Allwinner's otg manager, by its driver's name, and
	 * its otg_role */
	if (!role_file[0] && (d = opendir(OTG_DRIVER))) {
		while ((e = readdir(d)) && !role_file[0]) {
			char path[320];

			if (e->d_name[0] == '.')
				continue;
			snprintf(path, sizeof path, OTG_DRIVER "/%s/otg_role", e->d_name);
			if (access(path, W_OK) == 0) {
				snprintf(role_file, sizeof role_file, "%s", path);
				otg = 1;
			}
		}
		closedir(d);
	}
	return (host_state[0] || scope_file[0] || fixed_role) && role_file[0] ? 0 : -1;
}

/* DEFAULTS' text, kept for the board's diagnostics (log_facts) */
static char defaults[4096];

/* zyusbrole= on the kernel's line, a word of its own, for a board the
 * R36S's image runs whose port is not the genuine R36S's (its ROLE=host:
 * a DC port of its own, the port's ID pin grounded for good):
 *
 *  - zyusbrole=pin: the port follows its pin whatever DEFAULTS' ROLE= says;
 *  - zyusbrole=demand: ROLE=demand (follow_demand), its rest a device
 *    rather than "none", so a computer on its cable is met as before. A
 *    board printed Y3506 boots with this (board/r36s/boot-prelude.cmd): its
 *    ID pin stays high with an OTG adapter in, so following it powered no
 *    accessory at all (a Y3506_V05_20251215 2601 on 1.1.2, an RTL8188FU on
 *    an A-to-C adapter: pin=0 with it in, the port a device at 5.46 s, the
 *    dongle gone), and its OTG 5 V is the RK817's boost, which stops the
 *    charge while it is on, so the port is not a host for good either.
 *
 * Its word, 'p' or 'd', or 0 for none */
static int cmdline_role(void)
{
	static const struct { const char *w; int r; } words[] = { { "zyusbrole=pin", 'p' },
	                                                          { "zyusbrole=demand", 'd' } };
	char line[2048];
	ssize_t got;
	unsigned i;
	int fd = open("/proc/cmdline", O_RDONLY | O_CLOEXEC);

	if (fd < 0)
		return 0;
	got = read(fd, line, sizeof line - 1);
	close(fd);
	line[got > 0 ? got : 0] = '\0';
	for (i = 0; i < sizeof words / sizeof words[0]; i++) {
		size_t n = strlen(words[i].w);
		const char *p = line;

		while ((p = strstr(p, words[i].w))) {
			if ((p == line || isspace((unsigned char)p[-1])) && (!p[n] || isspace((unsigned char)p[n])))
				return words[i].r;
			p += n;
		}
	}
	return 0;
}

/* ROLE=host, ROLE=device or ROLE=demand in DEFAULTS, a line of its own
 * (rule.c), unless the kernel's line says otherwise (cmdline_role) */
static const char *read_fixed(void)
{
	ssize_t got;
	int fd = open(DEFAULTS, O_RDONLY | O_CLOEXEC);

	if (fd < 0)
		return NULL;
	got = read(fd, defaults, sizeof defaults - 1);
	close(fd);
	defaults[got > 0 ? got : 0] = '\0';
	switch (cmdline_role()) {
	case 'p':
		log_to_kernel("usbrole: zyusbrole=pin: the port follows its pin, not ROLE=\n");
		return NULL;
	case 'd':
		log_to_kernel("usbrole: zyusbrole=demand: a device until USB Accessories asks for "
		              "host, not ROLE=\n");
		demand.idle = "device";
		demand.look = 1;
		demand.bat_min = UR_BAT_MIN_MV;
		return "demand";
	}
	return ur_fixed_role(defaults);
}

static unsigned now_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (unsigned)(t.tv_sec * 1000u + t.tv_nsec / 1000000);
}

/* A computer on the bus as a USB device: a Mac whose port took the device
 * side ("Product: Mac", "MacBook Pro", "MacBook Air", "iMac", etc. by Apple,
 * 05ac; ur_is_computer). Only there while host. */
static int computer_on_bus(void)
{
	DIR *d = opendir("/sys/bus/usb/devices");
	struct dirent *e;
	int found = 0;

	if (!d)
		return 0;
	while (!found && (e = readdir(d))) {
		char path[320], v[16], p[64];

		if (e->d_name[0] == '.' || !strncmp(e->d_name, "usb", 3) || strchr(e->d_name, ':'))
			continue;
		snprintf(path, sizeof path, "/sys/bus/usb/devices/%s/idVendor", e->d_name);
		if (read_line(path, v, sizeof v) < 0)
			continue;
		snprintf(path, sizeof path, "/sys/bus/usb/devices/%s/product", e->d_name);
		found = read_line(path, p, sizeof p) == 0 && ur_is_computer(v, p);
	}
	closedir(d);
	return found;
}

static ur_state rule;
static void read_mode(void);
/* fed= in the state line (rule.h, ur_fed_word): fed_look keeps it */
static const char *fed_word = "-";

/* RUN_DIR made, or found, and checked to be root's own directory and no
 * link: else nothing is written or read there, and no plug can be powered */
static void run_dir(void)
{
	struct stat st;

	if (mkdir(RUN_DIR, 0700) < 0 && errno != EEXIST)
		return;
	if (lstat(RUN_DIR, &st) < 0 || !S_ISDIR(st.st_mode) || st.st_uid != 0 ||
	    (st.st_mode & 0077)) {
		log_to_kernel("usbrole: " RUN_DIR " is not root's own: no plug can be powered\n");
		return;
	}
	unlink(HOST_FILE);             /* a request from before this start */
	/* Not the launcher's hold (DEVICE_FILE): init restarting usbrole while
	 * File Transfer holds the port must leave it held. A hold whose launcher
	 * is gone holds nothing (device_asked), and the next launcher drops
	 * what the last one left at its start (src/usbport.h, usbport_reset). */
	run_ok = 1;
	read_mode();                   /* the setting the launcher left, if any */
}

/* ROLE=demand: the battery too low for the port's 5 V, and that off
 * (ur_demand_tell) */
static int batt_low;
/* The state for the launcher, when it changed: written beside and renamed,
 * so it is read whole */
static void write_state(const ur_sense *in, const char *role)
{
	static char last[128];
	char line[128];
	int fd, n;

	if (!run_ok)
		return;
	n = snprintf(line, sizeof line, "plug=%u ask=%d pin=%d vbus=%d computer=%d role=%s auto=%d paused=%d fed=%s%s\n",
	             rule.plug, rule.can_ask, in->pin, in->vbus, rule.computer, role, rule.auto_mode, rule.paused,
	             fed_word, batt_low ? " batt=low" : "");
	if (n <= 0 || !strcmp(line, last))
		return;
	fd = open(STATE_FILE ".new", O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0600);
	if (fd < 0)
		return;
	if (write(fd, line, (size_t)n) == n && rename(STATE_FILE ".new", STATE_FILE) == 0)
		snprintf(last, sizeof last, "%s", line);
	close(fd);
}

/* The setting, as the launcher keeps it (MENU > USB Accessories): "auto" in
 * MODE_FILE is Automatic, anything else (or none) is Ask. Read whenever it is
 * written; a regular file of root's, a few bytes, as the request is. */
static void read_mode(void)
{
	char text[16] = "";
	struct stat st;
	ssize_t got;
	int fd, was = rule.auto_mode;

	if (!run_ok)
		return;
	fd = open(MODE_FILE, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
	if (fd < 0) { rule.auto_mode = 0; return; }
	if (fstat(fd, &st) < 0 || !S_ISREG(st.st_mode) || st.st_uid != 0 ||
	    st.st_size >= (off_t)sizeof text) {
		close(fd);
		rule.auto_mode = 0;
		return;
	}
	got = read(fd, text, sizeof text - 1);
	close(fd);
	if (got < 0) got = 0;
	text[got] = '\0';
	rule.auto_mode = !strncmp(text, "auto", 4);
	if (rule.auto_mode != was)
		log_to_kernel(rule.auto_mode ? "usbrole: accessories powered automatically\n"
		                             : "usbrole: accessories asked about\n");
}

/* usb_modeswitch_dispatcher's configs: its override folder, then the data's
 * (usb_modeswitch_dispatcher.tcl's setup(dbdir_etc) and setup(dbdir)) */
static const char *const switch_dirs[] = { "/etc/usb_modeswitch.d", "/usr/share/usb_modeswitch", NULL };

/* Scan the USB host bus (ROLE=demand): any non-root-hub device, any Apple Mac
 * (ur_is_computer), and any non-modeswitch accessory. */
static void usb_bus_scan(int *accessory, int *bus_any, int *computer)
{
	DIR *d = opendir("/sys/bus/usb/devices");
	struct dirent *e;

	*accessory = *bus_any = *computer = 0;
	if (!d)
		return;
	while ((e = readdir(d))) {
		char path[320], v[16], pid[16], p[64], id[24];

		if (e->d_name[0] == '.' || !strncmp(e->d_name, "usb", 3) || strchr(e->d_name, ':'))
			continue;
		*bus_any = 1;
		snprintf(path, sizeof path, "/sys/bus/usb/devices/%s/idVendor", e->d_name);
		if (read_line(path, v, sizeof v) < 0)
			continue;
		snprintf(path, sizeof path, "/sys/bus/usb/devices/%s/idProduct", e->d_name);
		if (read_line(path, pid, sizeof pid) < 0)
			continue;
		snprintf(path, sizeof path, "/sys/bus/usb/devices/%s/product", e->d_name);
		if (read_line(path, p, sizeof p) == 0 && ur_is_computer(v, p)) {
			*computer = 1;
			continue;
		}
		snprintf(id, sizeof id, "%.4s:%.4s", v, pid);
		if (!ur_switch_config(switch_dirs, id))
			*accessory = 1;
	}
	closedir(d);
}

static int device_asked(void);
static int battery_mv(void);
static int own_5v(void);

/* The launcher's USB Accessory (or host demand on/off): read once and deleted */
static void read_request(void)
{
	char text[32];
	struct stat st;
	ssize_t got;
	unsigned plug;
	int fd;

	if (!run_ok)
		return;
	fd = open(HOST_FILE, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
	if (fd < 0)
		return;
	if (fstat(fd, &st) < 0 || !S_ISREG(st.st_mode) || st.st_uid != 0 ||
	    st.st_size >= (off_t)sizeof text) {
		close(fd);
		unlink(HOST_FILE);
		return;
	}
	got = read(fd, text, sizeof text - 1);
	close(fd);
	unlink(HOST_FILE);
	if (got <= 0)
		return;
	text[got] = '\0';
	if (demand_mode) {
		int on = 0;
		char vbus_s[8];
		int vbus;

		if (!ur_demand_parse(text, &on)) {
			log_to_kernel("usbrole: invalid host demand request\n");
			return;
		}
		vbus = read_line(vbus_in, vbus_s, sizeof vbus_s) < 0 ? -1 : !strcmp(vbus_s, "1");
		if (ur_demand_set(&demand, on, vbus, device_asked(), battery_mv()))
			log_to_kernel(on ? "usbrole: host mode requested\n" : "usbrole: host mode off\n");
		else if (ur_demand_low(&demand, battery_mv()))
			log_to_kernel("usbrole: host mode refused: the battery is too low for the port's 5 V\n");
		else
			log_to_kernel("usbrole: host mode refused (external power or device hold)\n");
		return;
	}
	plug = (unsigned)strtoul(text, NULL, 10);
	log_to_kernel(ur_grant(&rule, plug) ? "usbrole: power it, as the player said\n"
	                                    : "usbrole: a request for a plug that cannot have power now\n");
}

/* With one role for good (the R36S's, whose port has no pin to follow),
 * what the port's other readings say, into the kernel's log at the start and
 * whenever one changes (looked at on each USB or power event, and every
 * FACTS_MS): every power supply's online and uevent (its moving values left
 * out, rule.c), the role switch, each extcon's cables, the USB controller's
 * own registers (FACTS_DWC2, dwc2_line), each gadget controller's state (a
 * computer's session: "configured"), and the USB devices on the bus. What a
 * rule for that port can be built from: whether a computer's power reaches
 * anything the system can read (my R36S, 2026-11-28). Nothing written
 * to any of them. Looked at each second since test.3, whose logs had none
 * of it from the session the cable went in, and said only when a fact
 * changed: the card's log now follows the kernel's (launch.sh's follow,
 * src/kfollow.h), with the kernel's time on each line. A USB supply's
 * voltage_avg in words too (the RK817's VUSB ADC: 5.0 V in test.3 with
 * online 0, the RK817 feeding the pin itself), and the controller's
 * registers in words (rule.c, ur_dwc2_line). */
#define FACTS_MS 1000u
/* A sysfs file's text, its line ends as spaces, or "-" */
static void read_flat(const char *path, char *out, size_t n)
{
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	ssize_t got = fd >= 0 ? read(fd, out, n - 1) : -1;

	if (fd >= 0) close(fd);
	if (got <= 0) { snprintf(out, n, "-"); return; }
	out[got] = '\0';
	while (got > 0 && (out[got - 1] == '\n' || out[got - 1] == ' ')) out[--got] = '\0';
	for (char *c = out; *c; c++) if (*c == '\n') *c = ' ';
}

/* One page of registers at the base a board's DEFAULTS key names, mapped
 * through /dev/mem read-only; NULL when the key is not there, or with why
 * said (base_out, when given, the base) */
static const volatile unsigned *map_named_page(const char *key, unsigned long *base_out,
                                               char *why, size_t n)
{
	char v[32];
	unsigned long base;
	long page = sysconf(_SC_PAGESIZE);
	void *m;
	int fd;

	if (!ur_default(defaults, key, v, sizeof v) || page <= 0)
		return NULL;
	base = strtoul(v, NULL, 0);
	if (base_out) *base_out = base;
	if (!base || (base & ((unsigned long)page - 1))) {
		snprintf(why, n, "unread (%.32s is not a page's start)", v);
		return NULL;
	}
	if ((fd = open("/dev/mem", O_RDONLY | O_SYNC | O_CLOEXEC)) < 0) {
		snprintf(why, n, "unread (/dev/mem: %s)", strerror(errno));
		return NULL;
	}
	m = mmap(NULL, (size_t)page, PROT_READ, MAP_SHARED, fd, (off_t)base);
	close(fd);
	if (m == MAP_FAILED) {
		snprintf(why, n, "unread (its mapping: %s)", strerror(errno));
		return NULL;
	}
	return m;
}

/* The DWC2 controller's registers in words (rule.c, ur_dwc2_line), read
 * through /dev/mem at its DEFAULTS' FACTS_DWC2 base, read-only, and only the
 * ones of the mode it is in: GOTGCTL, GUSBCFG and GINTSTS, which both modes
 * have, then HPRT0 in host mode, or DCTL and DSTS in device mode. A register
 * of the other mode raises the controller's Mode Mismatch interrupt, which
 * its driver logs as a warning: its debugfs regdump, read here each second
 * until 1.1.1, reads every register of both, and put 289 of them into the
 * kernel's log in 7 ms each second on the R36S, more than its 16 KB holds,
 * so the log of a plug was gone a second later (2026-12-02). Read only while
 * the dwc2 driver holds the controller, so its clocks are on. 0 when the
 * board names no FACTS_DWC2 (out untouched), else 1 and out said. */
static const volatile unsigned *dwc2_regs;
static unsigned long dwc2_base;
static int dwc2_tried;
static char dwc2_why[96];

static int dwc2_bound(unsigned long base)
{
	char at[24];
	DIR *d = opendir("/sys/bus/platform/drivers/dwc2");
	struct dirent *e;
	int found = 0;

	if (!d) return 0;
	snprintf(at, sizeof at, "%lx.", base);    /* its device: "ff300000.usb" */
	while (!found && (e = readdir(d)))
		found = !strncmp(e->d_name, at, strlen(at));
	closedir(d);
	return found;
}

static int dwc2_line(char *out, size_t n, char *lines, size_t ln)
{
	char regs[220];
	unsigned gintsts, hfnum = 0;
	int k;

	if (!dwc2_tried) {
		dwc2_tried = 1;
		dwc2_regs = map_named_page("FACTS_DWC2", &dwc2_base, dwc2_why, sizeof dwc2_why);
	}
	if (ln) snprintf(lines, ln, "-");
	if (!dwc2_regs && !dwc2_why[0])
		return 0;
	if (!dwc2_regs) {
		snprintf(out, n, "%s", dwc2_why);
		return 1;
	}
	if (!dwc2_bound(dwc2_base)) {
		snprintf(out, n, "unread (no dwc2 driver holds it)");
		return 1;
	}
	gintsts = dwc2_regs[0x014 / 4];         /* bit 0: 1 in host mode */
	/* The host's frame timer (HFNUM), before the others and again after
	 * them: whether the port is sending start-of-frames (ur_dwc2_lines) */
	if (gintsts & 1) hfnum = dwc2_regs[0x408 / 4];
	k = snprintf(regs, sizeof regs, "GOTGCTL = 0x%08x\nGUSBCFG = 0x%08x\nGINTSTS = 0x%08x\n",
	             dwc2_regs[0x000 / 4], dwc2_regs[0x00c / 4], gintsts);
	if (gintsts & 1)
		snprintf(regs + k, sizeof regs - (size_t)k, "HPRT0 = 0x%08x\nHFNUM = 0x%08x\nHFNUM2 = 0x%08x\n",
		         dwc2_regs[0x440 / 4], hfnum, dwc2_regs[0x408 / 4]);
	else
		snprintf(regs + k, sizeof regs - (size_t)k, "DCTL = 0x%08x\nDSTS = 0x%08x\n",
		         dwc2_regs[0x804 / 4], dwc2_regs[0x808 / 4]);
	ur_dwc2_line(regs, out, n);
	if (ln) ur_dwc2_lines(regs, lines, ln);
	return 1;
}

/* Once a start, with one role for good, the first time the port is a device
 * with the gadget bound and no computer on it yet: the controller's pull-up
 * taken off for a tenth of a second and the D+ D- lines read. Nothing pulls them up but a device's upstream port: a hub
 * between the port and the controller (dArkOSen's KERNEL/
 * USB_Gadget_Mass_Storage.md: some boards with Wi-Fi have one, and a hub
 * cannot pass a gadget to a computer), powered, shows as D+ high; a
 * computer's port (its pull-downs) or nothing shows both low. */
static int line_probe(void)
{
	DIR *d;
	struct dirent *e;
	char path[320], words[700], lines[96], line[900];
	int ran = 0;

	if (!fixed_role || !(d = opendir("/sys/class/udc")))
		return 0;
	while ((e = readdir(d))) {
		const char *k;
		char fn[64];
		int fd;

		if (e->d_name[0] == '.') continue;
		snprintf(path, sizeof path, "/sys/class/udc/%s/function", e->d_name);
		if (read_line(path, fn, sizeof fn) == 0 && !fn[0])
			continue;            /* no gadget bound yet: avoid soft_connect noise */
		snprintf(path, sizeof path, "/sys/class/udc/%s/soft_connect", e->d_name);
		if ((fd = open(path, O_WRONLY | O_CLOEXEC)) < 0) continue;
		if (write(fd, "disconnect", 10) != 10) {
			close(fd);
			continue;            /* no gadget bound yet: the next look */
		}
		usleep(100000);
		words[0] = '\0';
		dwc2_line(words, sizeof words, lines, sizeof lines);   /* device mode: DCTL, DSTS */
		if (write(fd, "connect", 7) != 7) { /* said by the facts that follow */ }
		close(fd);
		/* the device side's lines */
		k = strstr(lines, "device side");
		snprintf(line, sizeof line, "usbrole: the line probe, %s's pull-up off: %s: %s; %s\n", e->d_name,
		         !k ? "the lines unreadable" : strstr(k, "D+ 1") ? "D+ high, something pulls it up "
		         "(a powered hub's or a device's upstream port on the lines)"
		         : "D+ low (nothing pulls it up: no powered hub on the lines)", words[0] ? words : "-",
		         lines);
		log_to_kernel(line);
		ran = 1;
	}
	closedir(d);
	return ran;
}

/* A board's own diagnostics, named in its DEFAULTS (rule.c, ur_default):
 *
 * - FACTS_REGULATORS, regulators by their names, each one's state, voltage
 *   and users (/sys/class/regulator): the R36S's vcc_host, the OTG port's
 *   5 V as the controller's vbus-supply, usb_midu, the RK817's boost,
 *   otg_switch, the RK817's switch out of its charger input (the DC side),
 *   and the RK817's LDO9, vcc_wifi where a board's overlay names it (the
 *   R36XX's Wi-Fi chip on the port's lines), LDO_REG9 where none does,
 *   and vbus_otg, the fixed 5 V the RGB20S's overlay gives the controller
 *   in vcc_host's place;
 * - FACTS_DWC2, the DWC2 controller's register base: the registers of the
 *   mode it is in (dwc2_line), through /dev/mem, read-only;
 * - FACTS_PX30_USB2PHY, the RK3326's USB2 PHY's GRF base: its OTG port's
 *   status and control registers (rule.c, ur_usb2phy_line), read through
 *   /dev/mem, read-only. The R36S's device tree leaves that port disabled,
 *   so no driver reads its ID pin or its B-valid there; the kernel's PHY
 *   driver reads the same status register for the host port every minute,
 *   so reading it is safe.
 *
 * What test.6 asks of the R36S's port (2026-11-29): whether its 5 V reaches
 * the regulators that feed it, and whether the PHY sees its ID pin, its 5 V
 * and its lines move at a plug. Nothing written to any of them. */
static const volatile unsigned *phy_grf; /* the GRF page, mapped once */
static int phy_grf_tried;
static char phy_grf_why[96];             /* why it is not, for the facts */

static void phy_grf_map(void)
{
	if (phy_grf_tried) return;
	phy_grf_tried = 1;
	phy_grf = map_named_page("FACTS_PX30_USB2PHY", NULL, phy_grf_why, sizeof phy_grf_why);
}

/* The named regulator's facts in words, "-" when it is not found */
static void regulator_words(const char *name, char *out, size_t n)
{
	DIR *d = opendir("/sys/class/regulator");
	struct dirent *e;

	snprintf(out, n, "-");
	while (d && (e = readdir(d))) {
		char path[320], got[64], st[32], uv[32], us[16];

		if (e->d_name[0] == '.') continue;
		snprintf(path, sizeof path, "/sys/class/regulator/%s/name", e->d_name);
		if (read_line(path, got, sizeof got) < 0 || strcmp(got, name)) continue;
		snprintf(path, sizeof path, "/sys/class/regulator/%s/state", e->d_name);
		int has_st = read_line(path, st, sizeof st) == 0;
		snprintf(path, sizeof path, "/sys/class/regulator/%s/microvolts", e->d_name);
		int has_uv = read_line(path, uv, sizeof uv) == 0;
		snprintf(path, sizeof path, "/sys/class/regulator/%s/num_users", e->d_name);
		int has_us = read_line(path, us, sizeof us) == 0;

		ur_regulator_line(has_st ? st : NULL, has_uv ? uv : NULL, has_us ? us : NULL, out, n);
		break;
	}
	if (d) closedir(d);
}

/* The port's facts, a block in the kernel's log when one changed
 * (ur_facts_head), and the D+ D- lines of that moment under it, which move
 * with the bus's traffic and never make a block of their own. A block each
 * second for ten seconds after a plug or a role (1.1.1), and the
 * lines in the facts, made one each second a stick was in, and 8 in 0.35 s
 * as a stick's uevents came: more than the kernel's 32 KB ring, so its
 * other lines were gone before a log pack read them. */
static void log_facts(void)
{
	static char last[4096];
	static int said;
	const char *head;
	char all[4096] = "", path[320], v[512], line[700], dl[96] = "-", pl[96] = "";
	size_t used = 0;
	DIR *d;
	struct dirent *e;

#define ADD(what, text) do { \
	int k_ = snprintf(all + used, sizeof all - used, "%s: %s\n", (what), (text)); \
	if (k_ > 0 && (size_t)k_ < sizeof all - used) used += (size_t)k_; \
} while (0)
	read_flat(role_file, v, sizeof v);
	ADD("role", v);
	if ((d = opendir("/sys/class/power_supply"))) {
		while ((e = readdir(d))) {
			char ue[2048];

			if (e->d_name[0] == '.') continue;
			snprintf(path, sizeof path, "/sys/class/power_supply/%s/online", e->d_name);
			read_flat(path, v, 16);
			snprintf(path, sizeof path, "/sys/class/power_supply/%s/uevent", e->d_name);
			{
				int fd = open(path, O_RDONLY | O_CLOEXEC);
				ssize_t got = fd >= 0 ? read(fd, ue, sizeof ue - 1) : -1;

				if (fd >= 0) close(fd);
				ue[got > 0 ? got : 0] = '\0';
			}
			{
				char flat[400], what[300], uv[32];

				ur_uevent_line(ue, flat, sizeof flat);
				/* a USB input's power in words: the only reading of VBUS
				 * the R36S has, the RK817's VUSB */
				if (strstr(ue, "POWER_SUPPLY_TYPE=USB")) {
					snprintf(path, sizeof path, "/sys/class/power_supply/%s/voltage_avg", e->d_name);
					read_flat(path, uv, sizeof uv);
					snprintf(what, sizeof what, "supply %.40s online=%.8s in=%s", e->d_name, v,
					         ur_vbus_words(uv[0] == '-' ? -1 : strtol(uv, NULL, 10)));
				} else {
					snprintf(what, sizeof what, "supply %.40s online=%.8s", e->d_name, v);
				}
				ADD(what, flat);
			}
		}
		closedir(d);
	}
	if ((d = opendir("/sys/class/extcon"))) {
		while ((e = readdir(d))) {
			char what[300];

			if (e->d_name[0] == '.') continue;
			snprintf(path, sizeof path, "/sys/class/extcon/%s/state", e->d_name);
			read_flat(path, v, sizeof v);
			snprintf(what, sizeof what, "extcon %.40s", e->d_name);
			ADD(what, v);
		}
		closedir(d);
	}
	if ((d = opendir("/sys/class/udc"))) {
		while ((e = readdir(d))) {
			char st[64], sp[64], what[300];

			if (e->d_name[0] == '.') continue;
			snprintf(path, sizeof path, "/sys/class/udc/%s/state", e->d_name);
			read_flat(path, st, sizeof st);
			snprintf(path, sizeof path, "/sys/class/udc/%s/current_speed", e->d_name);
			read_flat(path, sp, sizeof sp);
			snprintf(what, sizeof what, "gadget controller %.40s", e->d_name);
			snprintf(v, sizeof v, "state %s, speed %s", st, sp);
			ADD(what, v);
		}
		closedir(d);
	}
	/* The DWC2's own registers of the mode it is in, in words (dwc2_line):
	 * the mode, the sessions and the ID it sees, a forced role, then the
	 * pull-up and the device side's state and lines, or the host port's
	 * power, connection and lines */
	if (dwc2_line(v, sizeof v, dl, sizeof dl))
		ADD("controller", v);
	{
		char names[256], *tok, *save = NULL;

		if (ur_default(defaults, "FACTS_REGULATORS", names, sizeof names))
			for (tok = strtok_r(names, " \t", &save); tok; tok = strtok_r(NULL, " \t", &save)) {
				char what[300];

				regulator_words(tok, v, sizeof v);
				snprintf(what, sizeof what, "regulator %.60s", tok);
				ADD(what, v);
			}
	}
	phy_grf_map();
	if (phy_grf) {
		ur_usb2phy_line((long)phy_grf[0x120 / 4], (long)phy_grf[0x100 / 4], v, sizeof v);
		ADD("PHY otg-port", v);
		ur_usb2phy_lines((long)phy_grf[0x120 / 4], pl, sizeof pl);
	} else if (phy_grf_why[0]) {
		ADD("PHY otg-port", phy_grf_why);
	}
	if ((d = opendir("/sys/bus/usb/devices"))) {
		while ((e = readdir(d))) {
			char vid[16], pid[16], prod[128], what[300];

			if (e->d_name[0] == '.' || strchr(e->d_name, ':')) continue;
			snprintf(path, sizeof path, "/sys/bus/usb/devices/%s/idVendor", e->d_name);
			read_flat(path, vid, sizeof vid);
			snprintf(path, sizeof path, "/sys/bus/usb/devices/%s/idProduct", e->d_name);
			read_flat(path, pid, sizeof pid);
			snprintf(path, sizeof path, "/sys/bus/usb/devices/%s/product", e->d_name);
			read_flat(path, prod, sizeof prod);
			snprintf(what, sizeof what, "usb device %.40s", e->d_name);
			snprintf(v, sizeof v, "%s:%s %s", vid, pid, prod);
			ADD(what, v);
		}
		closedir(d);
	}
#undef ADD
	if (!(head = ur_facts_head(said, all, last)))
		return;
	log_to_kernel(head);
	snprintf(last, sizeof last, "%s", all);
	said = 1;
	for (char *l = all, *nl; *l; l = nl + 1) {
		if (!(nl = strchr(l, '\n'))) break;
		*nl = '\0';
		snprintf(line, sizeof line, "usbrole:   %s\n", l);
		log_to_kernel(line);
	}
	if (strcmp(dl, "-") || pl[0]) {
		snprintf(line, sizeof line, "usbrole:   lines now: controller %s%s%s\n", dl,
		         pl[0] ? "; PHY otg-port " : "", pl);
		log_to_kernel(line);
	}
}

/* The first gadget controller's state, its line end off, "" unreadable */
/* n of the RK817's registers from `reg` on, read in one transfer (I2C_RDWR,
 * which the bus's lock keeps apart from the kernel's own) */
static int pmic_read(int fd, int addr, unsigned char reg, unsigned char *out, unsigned n)
{
	struct i2c_msg m[2] = { { .addr = (unsigned short)addr, .len = 1, .buf = &reg },
	                        { .addr = (unsigned short)addr, .flags = I2C_M_RD, .len = (unsigned short)n, .buf = out } };
	struct i2c_rdwr_ioctl_data d = { m, 2 };

	return ioctl(fd, I2C_RDWR, &d) == 2;
}

/* The RK817's bus, for a board whose DEFAULTS name it (FACTS_RK817, its bus
 * and address), -1 for none. Read only. */
static int pmic_bus(int *addr)
{
	static int fd = -2, at;
	char v[64], dev[48];

	if (fd == -2) {
		fd = -1;
		if (ur_default(defaults, "FACTS_RK817", v, sizeof v) && sscanf(v, "%47s %i", dev, &at) == 2 &&
		    (fd = open(dev, O_RDWR | O_CLOEXEC)) < 0)
			log_to_kernel("usbrole: power: the RK817's bus does not open\n");
	}
	*addr = at;
	return fd;
}

/* The battery under its load now. Its averages are a second's, so it is read
 * no sooner than that, but `turned`, as the role turns. A reading that fails
 * leaves the last good one for UR_READ_KEEP, no longer. */
#define UR_READ_KEEP 5u
static int power_read(ur_power *out, int turned)
{
	static ur_power last;
	static unsigned read_ms, failed;
	static int have, tried;
	unsigned char vcal[4], bat[4], rails[4];
	unsigned now = now_ms();
	ur_power p;
	int addr, fd = pmic_bus(&addr);

	if (fd < 0)
		return 0;
	if (!tried || turned || now - read_ms >= 900) {
		tried = 1;
		read_ms = now;
		if (pmic_read(fd, addr, 0x93, vcal, 4) && pmic_read(fd, addr, 0x78, bat, 4) &&
		    pmic_read(fd, addr, 0x7e, rails, 4) && ur_power_read(vcal, bat, rails, &p)) {
			unsigned char st, s0, s1;

			if (pmic_read(fd, addr, 0xf0, &st, 1) && pmic_read(fd, addr, 0xf8, &s0, 1) &&
			    pmic_read(fd, addr, 0xfa, &s1, 1))
				ur_power_flags(st, s0, s1, &p);
			last = p;
			have = 1;
			failed = 0;
		} else if (++failed >= UR_READ_KEEP) {
			have = 0;
		}
	}
	*out = last;
	return have;
}

/* The battery at rest, mV, -1 unreadable: what the port's 5 V needs (rule.h,
 * UR_BAT_MIN_MV) */
static int battery_mv(void)
{
	ur_power p;

	return power_read(&p, 0) ? ur_bat_rest(&p) : -1;
}

/* The RK817's OTG switch, the port's own 5 V: 1 on, 0 off, -1 unreadable */
static int own_5v(void)
{
	unsigned char v;
	int addr, fd = pmic_bus(&addr);

	return fd < 0 || !pmic_read(fd, addr, 0xb4, &v, 1) ? -1 : v >> 2 & 1;
}

/* Why the RK817 started this time and why it was off before, and what it
 * turns itself off at, in one line at usbrole's start: a restart that is the
 * supply's giving way says so here, at the next start. The values as they
 * are. In "on source" 0x80 is the POWER key, 0x40 a charger, 0x10 the reset
 * line, which U-Boot has the RK817 pull itself when its voltage gives way
 * (0xc6 bit 5), 0x04 the SoC's own reset and 0x02 a restart asked for; in
 * "off source" 0x10 is the voltage giving way, 0x20 the heat, 0x08 an off
 * asked for, 0x04 the key held. Read only. */
static void log_start_regs(void)
{
	static const struct { unsigned char reg; const char *name; } r[] = {
		{ 0xf5, "on source" }, { 0xf6, "off source" }, { 0xf0, "status" }, { 0xf1, "cfg0" },
		{ 0xf4, "cfg3" }, { 0xec, "discharge limit" }, { 0xe6, "charge end" }, { 0xc6, "low voltage resets" },
		{ 0xde, "boost" }, { 0xb4, "boost and otg on" }, { 0xbb, "buck1" }, { 0xbe, "buck2" },
		{ 0xc1, "buck3" }, { 0xc4, "buck4" },
	};
	char line[400] = "usbrole: RK817 at the start:";
	size_t used = strlen(line);
	int addr, fd = pmic_bus(&addr);

	if (fd < 0)
		return;
	for (unsigned i = 0; i < sizeof r / sizeof r[0]; i++) {
		unsigned char v;
		int n = pmic_read(fd, addr, r[i].reg, &v, 1)
		            ? snprintf(line + used, sizeof line - used, "%s %s 0x%02x", i ? "," : "", r[i].name, v)
		            : snprintf(line + used, sizeof line - used, "%s %s unread", i ? "," : "", r[i].name);

		if (n < 0 || used + (size_t)n >= sizeof line - 1)
			break;
		used += (size_t)n;
	}
	snprintf(line + used, sizeof line - used, "\n");
	log_to_kernel(line);
}

/* The battery, the system rail and the port in the kernel's log (rule.h,
 * ur_power). In the kernel's log, so the last ones before a sudden restart
 * are in its crash report. */
static void log_power(int host)
{
	static int host_last, said;
	static ur_power last;
	static unsigned last_ms;
	unsigned now = now_ms();
	char temp[16], line[200];
	ur_power p;

	if (!power_read(&p, said && host != host_last))
		return;
	if (read_line("/sys/class/thermal/thermal_zone0/temp", temp, sizeof temp) == 0)
		p.cpu_c = atoi(temp) / 1000;
	if (!ur_power_due(said ? &last : NULL, &p, host_last, host, now - last_ms))
		return;
	ur_power_line(&p, host, line, sizeof line);
	log_to_kernel(line);
	last = p;
	last_ms = now;
	host_last = host;
	said = 1;
}

static void udc_state(char *out, size_t n)
{
	DIR *d = opendir("/sys/class/udc");
	struct dirent *e;

	out[0] = '\0';
	while (d && !out[0] && (e = readdir(d))) {
		char path[320];

		if (e->d_name[0] == '.') continue;
		snprintf(path, sizeof path, "/sys/class/udc/%s/state", e->d_name);
		if (read_line(path, out, n) < 0) out[0] = '\0';
	}
	if (d) closedir(d);
}

/* ---- a handheld fed by another one's port (rule.h, ur_fed_*) ------------ */

static ur_fed fed;
static char fed_gadget[200];     /* FED_GADGET: bound at a data port's power */
static char fed_input[16];       /* FED_INPUT_UA: the cap once fed by a handheld */
static int  fed_state_fd = -1;   /* the UDC's state, polled for its changes */

/* The first gadget controller's name ("ff300000.usb"), "" for none */
static void udc_name(char *out, size_t n)
{
	DIR *d = opendir("/sys/class/udc");
	struct dirent *e;

	out[0] = '\0';
	while (d && !out[0] && (e = readdir(d)))
		if (e->d_name[0] != '.')
			snprintf(out, n, "%s", e->d_name);
	if (d) closedir(d);
}

/* The board's FED_ keys (DEFAULTS), and the UDC's state opened and read once,
 * so poll() reports its next change (POLLPRI): the kernel's sysfs_notify on
 * "state" at every configuration the host sets */
static void fed_setup(void)
{
	char udc[256], path[320], v[64];

	if (!ur_default(defaults, "FED_GADGET", fed_gadget, sizeof fed_gadget))
		fed_gadget[0] = '\0';
	if (!ur_default(defaults, "FED_INPUT_UA", fed_input, sizeof fed_input) ||
	    strtol(fed_input, NULL, 10) <= 0)
		fed_input[0] = '\0';
	if (!fed_input[0])
		return;
	udc_name(udc, sizeof udc);
	snprintf(path, sizeof path, "/sys/class/udc/%s/state", udc);
	if (!udc[0] || (fed_state_fd = open(path, O_RDONLY | O_CLOEXEC)) < 0) {
		log_to_kernel("usbrole: no gadget controller's state: a handheld that feeds this one is never seen\n");
		return;
	}
	if (read(fed_state_fd, v, sizeof v) < 0) { /* armed all the same */ }
}

/* The gadget bound to the first controller, in a child: power has just come
 * in from a data port. Its UDC file read and written there, where a write
 * held up on the USB stack (gadget.h says why) holds up no one; a gadget
 * bound already (Developer Mode, File Transfer) is left as it is. */
static void fed_bind(void)
{
	char path[260], cur[64], udc[256], line[512];
	int fd, ok;

	if (!fed_gadget[0] || fork() != 0)
		return;
	snprintf(path, sizeof path, "%s/UDC", fed_gadget);
	if (read_line(path, cur, sizeof cur) < 0) {
		log_to_kernel("usbrole: power from a data port, and no gadget to bind\n");
		_exit(1);
	}
	if (cur[0])
		_exit(0);
	udc_name(udc, sizeof udc);
	fd = udc[0] ? open(path, O_WRONLY | O_CLOEXEC) : -1;
	ok = fd >= 0 && write(fd, udc, strlen(udc)) == (ssize_t)strlen(udc);
	snprintf(line, sizeof line, ok ? "usbrole: power from a data port: the gadget bound (%s), so a handheld "
	         "that feeds this one can tell it is one\n" : "usbrole: power from a data port: the gadget not "
	         "bound (%s)\n", ok ? udc : strerror(errno));
	if (fd >= 0) close(fd);
	log_to_kernel(line);
	_exit(ok ? 0 : 1);
}

/* The configuration the host set, from the gadget's own "configuration"
 * beside the controller (the kernel's 9-px2-usbfed-1-gadget-configuration.patch):
 * 0 none, -1 unreadable (no gadget bound, or a kernel without it) */
static int gadget_configuration(void)
{
	char udc[256], dir[320], path[600], v[16];
	DIR *d;
	struct dirent *e;
	int got = -1;

	udc_name(udc, sizeof udc);
	snprintf(dir, sizeof dir, "/sys/class/udc/%s/device", udc);
	if (!udc[0] || !(d = opendir(dir)))
		return -1;
	while (got < 0 && (e = readdir(d))) {
		if (strncmp(e->d_name, "gadget", 6)) continue;
		snprintf(path, sizeof path, "%s/%s/configuration", dir, e->d_name);
		if (read_line(path, v, sizeof v) == 0) got = atoi(v);
	}
	closedir(d);
	return got;
}

/* The gadget's configuration as the host set it, for the launcher (fed_word);
 * and fed by a ZyperOS handheld, its gadget now in UR_FED_CONFIG, the
 * charger's input capped for this cable (FED_INPUT_UA), once; the kernel
 * lets the cap go when the cable comes out. Looked at on each power event
 * and each change of the UDC's state (both through follow_pin, which writes
 * the state line after). Only where the board binds a gadget and its UDC's
 * state is followed (fed_setup): else "-", and the launcher asks as ever. */
static void fed_look(void)
{
	char vbus[8], line[200];
	int v, conf, fd, ok, told = fed_gadget[0] && fed_state_fd >= 0;

	conf = told ? gadget_configuration() : -1;
	fed_word = ur_fed_word(told, fed.data_was, conf);
	if (!fed_input[0])
		return;
	v = read_line(vbus_in, vbus, sizeof vbus) < 0 ? -1 : !strcmp(vbus, "1");
	if (!ur_fed_cap(&fed, v, conf))
		return;
	fd = open(input_limit, O_WRONLY | O_CLOEXEC);
	ok = fd >= 0 && write(fd, fed_input, strlen(fed_input)) == (ssize_t)strlen(fed_input);
	snprintf(line, sizeof line, ok ? "usbrole: fed by a ZyperOS handheld (configuration %d): the input held to "
	         "%s uA until the cable comes out\n" : "usbrole: fed by a ZyperOS handheld (configuration %d), "
	         "the input not held: %s\n", conf, ok ? fed_input : strerror(errno));
	if (fd >= 0) close(fd);
	log_to_kernel(line);
}

/* A reading of the port (power in, the PHY's cables): the gadget bound when
 * power has just come in from a data port (SDP or CDP), and the cap looked
 * at. Bound only: usb0 stays down, no address and no DHCP from here (the
 * launcher brings it up on the player's answer), so the computer sees the
 * network adapter and nothing on the handheld answers over it. */
static void fed_follow(int vbus, const char *ext)
{
	int data = strstr(ext, "SDP=1") || strstr(ext, "CDP=1");

	if (ur_fed_power(&fed, vbus, data) && fed_gadget[0])
		fed_bind();
	fed_look();
}

/* The launcher's hold (DEVICE_FILE): a regular file of root's, a few bytes,
 * its process id, which must still live: a launcher that stopped (a crash, a
 * restart) holds nothing, and its file goes */
static int device_asked(void)
{
	char text[32];
	struct stat st;
	ssize_t got;
	int fd;

	if (!run_ok)
		return 0;
	fd = open(DEVICE_FILE, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
	if (fd < 0)
		return 0;
	if (fstat(fd, &st) < 0 || !S_ISREG(st.st_mode) || st.st_uid != 0 ||
	    st.st_size >= (off_t)sizeof text) {
		close(fd);
		unlink(DEVICE_FILE);
		return 0;
	}
	got = read(fd, text, sizeof text - 1);
	close(fd);
	text[got > 0 ? got : 0] = '\0';
	if (ur_request_held(text))
		return 1;
	unlink(DEVICE_FILE);
	log_to_kernel("usbrole: the launcher that held the port is gone: its hold let go\n");
	return 0;
}

/* ROLE=demand at usbrole's start (ur_demand_start): a USB accessory on the
 * port is the player's to keep, as if USB Accessories had been turned on,
 * until it is unplugged or power comes in; and with zyusbrole=demand, whose
 * port nothing has powered yet, the port is a host for a moment to see */
static void demand_start(void)
{
	char vbus[8];
	int v, bat, acc = 0, bus_any = 0, comp = 0;

	log_start_regs();
	bat = battery_mv();
	v = read_line(vbus_in, vbus, sizeof vbus) < 0 ? -1 : !strcmp(vbus, "1");
	usb_bus_scan(&acc, &bus_any, &comp);
	if (ur_demand_start(&demand, v, acc, comp, bat, now_ms()))
		log_to_kernel(acc ? "usbrole: a USB accessory on the port at the start: kept powered\n"
		                  : "usbrole: looking for a USB accessory on the port at the start\n");
	else if (v == 0 && ur_demand_low(&demand, bat))
		log_to_kernel("usbrole: the battery is too low for the port's 5 V: no look for a USB accessory\n");
}

/* Demand-driven host mode (ROLE=demand): cold device default, sticky host for
 * requested USB accessories until unplugged, external 5 V, Mac host, or Off. */
static unsigned follow_demand(char *role, size_t role_n)
{
	char udc[32], vbus[8], line[200];
	const char *want, *why;
	ur_sense in = { 0 };
	int fd, held, link_busy, tell, bat = battery_mv(), acc = 0, bus_any = 0, comp = 0;
	static int on_said;

	in.vbus = read_line(vbus_in, vbus, sizeof vbus) < 0 ? -1 : !strcmp(vbus, "1");
	udc_state(udc, sizeof udc);
	held = device_asked();
	if (demand.wanted && in.vbus == 0 && !held && link_on && !gadget_link.s.host)
		ul_io_host(&gadget_link, 1);
	link_busy = link_on && (gadget_link.s.bound || gadget_link.s.job != UL_JOB_NONE);
	if (!strncmp(role, "host", 4))
		usb_bus_scan(&acc, &bus_any, &comp);
	want = ur_demand_want(&demand,
	                      &(ur_demand_in){
	                              .vbus = in.vbus,
	                              .dev_held = held,
	                              .link_busy = link_busy,
	                              .accessory = acc,
	                              .bus_any = bus_any,
	                              .computer = comp,
	                              .bat_mv = bat,
	                              .now = now_ms(),
	                              .role_now = role,
	                              .udc_state = udc,
	                      },
	                      &why);
	if (!strcmp(want, "host") && link_on)
		ul_io_host(&gadget_link, 1);
	rule.plug = 0;
	rule.can_ask = 0;
	rule.computer = demand.computer;
	if (strcmp(role, want) && (fd = open(role_file, O_WRONLY | O_CLOEXEC)) >= 0) {
		if (write(fd, want, strlen(want)) > 0) {
			snprintf(line, sizeof line, "usbrole: %s: %s (the gadget controller %s)\n",
			         want, why, udc[0] ? udc : "-");
			log_to_kernel(line);
			snprintf(role, role_n, "%s", want);
		}
		close(fd);
	}
	if (strcmp(role, "host") && link_on && gadget_link.s.host)
		ul_io_host(&gadget_link, 0);
	/* The launcher after the port: the controller's driver turns the 5 V
	 * off a moment after the role's write returns */
	tell = ur_demand_tell(&demand, want, bat, demand.bat_min ? own_5v() : -1);
	if (tell != UR_TELL_NOTHING) {
		batt_low = tell == UR_TELL_LOW;
		write_state(&in, !strcmp(want, "host") ? "host" : "device");
	} else if (!on_said) {
		log_to_kernel("usbrole: the port's 5 V is still on: the launcher is told once it is off\n");
	}
	on_said = tell == UR_TELL_NOTHING;
	log_facts();
	log_power(!strcmp(role, "host"));
	return tell == UR_TELL_NOTHING ? 50 : FACTS_MS;
}

/* The port's facts, rule.c's answer, and the role switch set to it. How
 * long until it wants to look again with no event, 0 for not. */
static unsigned follow_pin(void)
{
	char state[16], role[16], vbus[8], ext[256] = "";
	ur_sense in;
	const char *want, *w;
	unsigned again;
	int fd;
	static unsigned said;   /* the plug last said to wait for an answer */

	if (role_off || read_line(role_file, role, sizeof role) < 0)
		return 0;
	if (demand_mode)
		return follow_demand(role, sizeof role);
	if (fixed_role) {
		static int probed;
		char udc[32], line[200];
		const char *why;

		in = (ur_sense){ 0 };
		udc_state(udc, sizeof udc);
		if (vbus_yield) {
			in.vbus = read_line(vbus_in, vbus, sizeof vbus) < 0 ? -1 : !strcmp(vbus, "1");
			want = ur_fixed_vbus_want(fixed_role, device_asked(), in.vbus, role, udc, &why);
		} else {
			want = ur_fixed_want(fixed_role, device_asked(), role, udc, &why);
		}
		/* /run/usbrole/state only carries "host" or "device" (src/usbpower.c):
		 * "none" is a transient device-side B-session drop, not host mode */
		write_state(&in, strcmp(want, "host") ? "device" : "host");
		if (strcmp(role, want) && (fd = open(role_file, O_WRONLY | O_CLOEXEC)) >= 0) {
			/* to device, the controller's driver turns its vbus-supply (the
			 * port's 5 V) off before the device role, its own order
			 * (dwc2's conn_id_status_change); to host, on again */
			if (write(fd, want, strlen(want)) > 0) {
				snprintf(line, sizeof line, "usbrole: %s: %s (the gadget controller %s)\n",
				         want, why, udc[0] ? udc : "-");
				log_to_kernel(line);
				snprintf(role, sizeof role, "%s", want);
			}
			close(fd);
		}
		/* the line probe once, on a device port with no computer yet */
		if (!probed && !strcmp(role, "device") && !strncmp(udc, "not attached", 12))
			probed = line_probe();
		log_facts();
		return FACTS_MS;
	}
	in.vbus = read_line(vbus_in, vbus, sizeof vbus) < 0 ? -1 : !strcmp(vbus, "1");
	in.charger = 0;
	if (otg) {
		/* The PMIC's Type-C state: a sink on CC the pin, a source on CC
		 * power coming in (rule.h, ur_otg_sense); no charger detection */
		ur_otg_sense(scope_file[0] && read_line(scope_file, state, sizeof state) == 0 ? state : NULL,
		             in.vbus, &in);
	} else {
		in.pin = read_line(host_state, state, sizeof state) < 0 ? -1 : !strcmp(state, "1");
		/* Every cable of the PHY's extcon, one a line: its charger detection */
		if ((fd = open(ext_state, O_RDONLY | O_CLOEXEC)) >= 0) {
			ssize_t got = read(fd, ext, sizeof ext - 1);

			close(fd);
			ext[got > 0 ? got : 0] = '\0';
			in.charger = strstr(ext, "SDP=1") || strstr(ext, "CDP=1") || strstr(ext, "DCP=1");
		}
	}
	in.computer = !strcmp(otg ? ur_otg_role(role) : role, "host") && computer_on_bus();
	want = ur_decide(&rule, &in, now_ms(), &again) == UR_HOST ? "host" : "device";
	write_state(&in, want);
	if (rule.can_ask && said != rule.plug) {
		said = rule.plug;
		log_to_kernel(rule.auto_mode && !rule.paused ? "usbrole: a plug wants power: powered after its settle\n"
		              : rule.auto_mode ? "usbrole: a plug wants power: asked, since a computer was just here\n"
		              : "usbrole: a plug wants power: waiting for the player\n");
	}
	if (in.computer)
		log_to_kernel("usbrole: a computer on the bus: device until it is unplugged\n");
	/* The gadget's link stands aside before the port's own 5 V goes out:
	 * that power is no plug (link.h) */
	if (link_on && !strcmp(want, "host"))
		ul_io_host(&gadget_link, 1);
	/* The otg manager's role by its own words (ur_otg_write), the switch's
	 * as they are */
	w = otg ? ur_otg_write(role, want) : strcmp(role, want) ? want : NULL;
	if (w && (fd = open(role_file, O_WRONLY | O_CLOEXEC)) >= 0) {
		if (write(fd, w, strlen(w)) > 0)
			log_to_kernel(strcmp(want, "host") ?
			              "usbrole: device, nothing plugged in wants power\n" :
			              "usbrole: host, something plugged in wants power\n");
		else if (otg)
			log_to_kernel(strcmp(want, "host") ? "usbrole: device, and the manager said no\n"
			              : "usbrole: host, and the manager said no\n");
		close(fd);
	}
	/* and follows the cable's power again once the port is a device */
	if (link_on && strcmp(want, "host"))
		ul_io_host(&gadget_link, 0);
	/* power in from a data port only on a device port: a host's power
	 * reading is its own 5 V; and the state line again, its fed= now */
	fed_follow(strcmp(want, "device") ? 0 : in.vbus, ext);
	write_state(&in, want);
	/* The otg manager's port: its facts at each event, as a port for good
	 * says them, for what a test on the handheld reads (its regulators,
	 * the USB supply's scope, the devices on the bus) */
	if (otg)
		log_facts();
	return again;
}

/* The output's controls, "... Playback Volume" and "... Playback Switch", at
 * full and on. Not a headset's microphone monitor or sidetone, which are
 * playback controls too: full there is the room in your ears, or feedback. */
static void dac_full(int card)
{
	struct snd_ctl_elem_id ids[64];
	struct snd_ctl_elem_list list = { .space = 64, .pids = ids };
	char path[32];
	int fd, set = 0;

	snprintf(path, sizeof path, "/dev/snd/controlC%d", card);
	if ((fd = open(path, O_RDWR | O_CLOEXEC)) < 0)
		return;
	if (ioctl(fd, SNDRV_CTL_IOCTL_ELEM_LIST, &list) < 0)
		list.used = 0;
	for (unsigned int i = 0; i < list.used; i++) {
		struct snd_ctl_elem_info info = { .id = ids[i] };
		struct snd_ctl_elem_value v = { .id = ids[i] };
		const char *name = (const char *)ids[i].name;
		int volume = strstr(name, "Playback Volume") != NULL;
		int on = strstr(name, "Playback Switch") != NULL;

		if ((!volume && !on) || strstr(name, "Mic") || strstr(name, "Sidetone") ||
		    strstr(name, "Monitor"))
			continue;
		if (ioctl(fd, SNDRV_CTL_IOCTL_ELEM_INFO, &info) < 0 ||
		    !(info.access & SNDRV_CTL_ELEM_ACCESS_WRITE) ||
		    info.type != (volume ? SNDRV_CTL_ELEM_TYPE_INTEGER
		                         : SNDRV_CTL_ELEM_TYPE_BOOLEAN))
			continue;
		for (unsigned int c = 0; c < info.count && c < 128; c++)
			v.value.integer.value[c] = volume ? info.value.integer.max : 1;
		if (ioctl(fd, SNDRV_CTL_IOCTL_ELEM_WRITE, &v) >= 0)
			set++;
	}
	close(fd);
	if (set) {
		char text[64];

		snprintf(text, sizeof text, "usbrole: card %d's playback at full\n", card);
		log_to_kernel(text);
	}
}

/* The driver for a device, by its alias ("usb:v0BDAp8179...",
 * "sdio:c00v0296d5347"; ur_module_alias). Not waited for: SIGCHLD is
 * ignored, so nothing has to reap it. */
static void load_driver(const char *alias)
{
	if (!ur_module_alias(alias) || fork() != 0)
		return;
	execl("/sbin/modprobe", "modprobe", "-q", alias, (char *)NULL);
	_exit(127);
}

/* The device name ("1-1") to usb_modeswitch's own udev program, as the rule
 * gives it ('/%k'), when the dispatcher has a config for its id
 * ("0bda:1a2b"); the program starts the dispatcher and returns. Not waited
 * for. udev runs its programs with every signal at its default, and so does
 * this: the dispatcher waits for usb_modeswitch to read how it went, which
 * an ignored SIGCHLD (ours, inherited) would lose. */
static void switch_mode(const char *name, const char *id)
{
	char arg[64];

	if (!ur_switch_config(switch_dirs, id) || fork() != 0)
		return;
	signal(SIGCHLD, SIG_DFL);
	snprintf(arg, sizeof arg, "/%s", name);
	execl("/lib/udev/usb_modeswitch", "usb_modeswitch", arg, (char *)NULL);
	_exit(127);
}

/* Devices plugged in before this started: the boot's own events came before
 * there was anyone to hear them */
static void load_present(void)
{
	DIR *d = opendir("/sys/bus/usb/devices");
	struct dirent *e;

	if (!d)
		return;
	while ((e = readdir(d))) {
		char path[320], alias[256];

		if (e->d_name[0] == '.')
			continue;
		snprintf(path, sizeof path, "/sys/bus/usb/devices/%s/modalias", e->d_name);
		if (read_line(path, alias, sizeof alias) == 0)
			load_driver(alias);
		/* A whole device ("1-1", an interface is "1-1:1.0"), switched as
		 * its bind's event would have it */
		if (!strchr(e->d_name, ':')) {
			char vendor[8], product[8], id[24];

			snprintf(path, sizeof path, "/sys/bus/usb/devices/%s/idVendor", e->d_name);
			if (read_line(path, vendor, sizeof vendor) < 0)
				continue;
			snprintf(path, sizeof path, "/sys/bus/usb/devices/%s/idProduct", e->d_name);
			if (read_line(path, product, sizeof product) < 0)
				continue;
			snprintf(id, sizeof id, "%s:%s", vendor, product);
			switch_mode(e->d_name, id);
		}
	}
	closedir(d);
}

/* The SDIO cards the kernel found at boot, before this started: a Wi-Fi
 * chip soldered on the sdio slot, which is there from the boot on. A card
 * found later says so with its own event, as a USB device does. */
static void load_present_sdio(void)
{
	DIR *d = opendir("/sys/bus/sdio/devices");
	struct dirent *e;

	if (!d)
		return;
	while ((e = readdir(d))) {
		char path[320], alias[256];

		if (e->d_name[0] == '.')
			continue;
		snprintf(path, sizeof path, "/sys/bus/sdio/devices/%s/modalias", e->d_name);
		if (read_line(path, alias, sizeof alias) == 0)
			load_driver(alias);
	}
	closedir(d);
}

int main(void)
{
	struct sockaddr_nl addr = { .nl_family = AF_NETLINK, .nl_groups = 1 };
	char msg[4096], supply[64], pin[16], yield[16];
	int sock;

	fixed_role = read_fixed();
	demand_mode = fixed_role && !strcmp(fixed_role, "demand");
	vbus_yield = ur_default(defaults, "VBUS_YIELD", yield, sizeof yield) && !strcmp(yield, "1");
	if (!ur_default(defaults, "SUPPLY", supply, sizeof supply) || strchr(supply, '/'))
		snprintf(supply, sizeof supply, "%s", SUPPLY_DEFAULT);
	snprintf(vbus_in, sizeof vbus_in, "/sys/class/power_supply/%s/online", supply);
	snprintf(input_limit, sizeof input_limit, "/sys/class/power_supply/%s/input_current_limit", supply);
	/* The pin is the supply's Type-C state where the board says so */
	if (ur_default(defaults, "PIN", pin, sizeof pin) && !strcmp(pin, "cc"))
		snprintf(scope_file, sizeof scope_file, "/sys/class/power_supply/%s/scope", supply);
	if (!ur_default(defaults, "LINK_GADGET", link_gadget, sizeof link_gadget))
		link_gadget[0] = '\0';
	/* What the board gives, and what usbrole does with it (link.h,
	 * ul_start): a role to set, or the gadget's link alone where there is
	 * no role switch (a port the board holds a device for good, the RG35XX
	 * SP's, whose PHY's own driver follows its ID pin; a Type-C port with no
	 * otg manager), or nothing to do */
	find_files();
	switch (ul_start(role_file[0] != '\0', host_state[0] != '\0', scope_file[0] != '\0', fixed_role,
	                 link_gadget[0] != '\0')) {
	case UL_START_ROLE:
		break;
	case UL_START_LINK:
		if (!fixed_role)
			log_to_kernel("usbrole: no otg manager's otg_role: the port stays a device, and the "
			              "gadget's link is all usbrole follows\n");
		role_off = 1;
		break;
	default:
		log_to_kernel("usbrole: no USB-HOST cable or no role switch\n");
		/* init respawns us; don't spin */
		sleep(10);
		return 1;
	}
	sock = socket(AF_NETLINK, SOCK_DGRAM | SOCK_CLOEXEC, NETLINK_KOBJECT_UEVENT);
	if (sock < 0 || bind(sock, (struct sockaddr *)&addr, sizeof addr) < 0) {
		log_to_kernel("usbrole: can't listen for the kernel's events\n");
		sleep(10);
		return 1;
	}

	signal(SIGCHLD, SIG_IGN);
	run_dir();
	fed_setup();
	if (demand_mode) {
		demand_start();
		follow_pin();
	}
	if (link_gadget[0] && run_ok) {
		ul_io_start(&gadget_link, &(ul_cfg){ RUN_DIR, link_gadget, "/sys/class/udc", vbus_in, "/dev/kmsg",
		                              now_ms });
		link_on = 1;
	} else if (link_gadget[0]) {
		log_to_kernel("usbrole: no run directory of its own: the gadget's link is left as it is\n");
	}
	int watch = run_ok ? inotify_init1(IN_NONBLOCK | IN_CLOEXEC) : -1;

	if (watch >= 0 && inotify_add_watch(watch, RUN_DIR, IN_CLOSE_WRITE | IN_MOVED_TO | IN_DELETE) < 0) {
		close(watch);
		watch = -1;
	}
	unsigned again = follow_pin();
	/* A DAC already in, if init restarted us. Card 0 is the RK817. */
	for (int card = 1; card < 8; card++)
		dac_full(card);
	load_present();
	load_present_sdio();
	/* The PHY's extcon announces each change of its cables as a uevent:
	 * "change@/devices/.../extcon/extcon0". A sound card's controls arrive
	 * as "add@/devices/.../sound/card1/controlC1", the node already made. */
	for (;;) {
		/* poll() leaves out an entry whose fd is -1 */
		struct pollfd p[5] = { { .fd = sock, .events = POLLIN }, { .fd = watch, .events = POLLIN },
		                       { .fd = fed_state_fd, .events = POLLPRI } };
		ssize_t got = 0;
		const char *last;
		unsigned wait = again;
		int r, n = 3;

		/* The link: its controller's state and a job's end, and its clock */
		if (link_on) {
			unsigned lw = ul_io_wait(&gadget_link);

			n += ul_io_fds(&gadget_link, p + 3);
			if (lw && (!wait || lw < wait))
				wait = lw;
		}
		/* The grace running out: looked at again on time, events or not */
		r = poll(p, (nfds_t)n, wait ? (int)wait : -1);
		if (demand_mode) {
			if (p[0].revents & POLLIN) {
				got = recv(sock, msg, sizeof msg - 1, 0);
				if (got > 0) {
					msg[got] = '\0';
					if (strstr(msg, "/extcon/") || strstr(msg, "/power_supply/") ||
					    strstr(msg, "/usb1/1-") || ((fixed_role || otg) && (strstr(msg, "/udc/") || strstr(msg, "/usb"))))
						again = follow_pin();
				}
			}
			if (watch >= 0 && (p[1].revents & POLLIN)) {
				char ev[1024];

				while (read(watch, ev, sizeof ev) > 0) {}
				read_mode();
				read_request();
				again = follow_pin();
			}
			if (r == 0)
				again = follow_pin();
		}
		/* The link looks at everything of its own at each wake: a job's
		 * end, the power, the controller's state, a request, Developer
		 * Mode, the clock; a few small files */
		int was_job = link_on && gadget_link.s.job != UL_JOB_NONE;

		if (link_on) {
			ul_io_look(&gadget_link);
			if (demand_mode && was_job && gadget_link.s.job == UL_JOB_NONE)
				again = follow_pin();
		}
		if (r == 0) {
			if (!demand_mode)
				again = follow_pin();
			continue;
		}
		/* The UDC's state changed (a host set a configuration, a reset, the
		 * cable out): read again to wait for the next, and the port looked
		 * at again, which looks at the cap and says fed= */
		if (fed_state_fd >= 0 && (p[2].revents & (POLLPRI | POLLERR))) {
			char st[64];

			if (lseek(fed_state_fd, 0, SEEK_SET) < 0 || read(fed_state_fd, st, sizeof st) < 0) {
				close(fed_state_fd);
				fed_state_fd = -1;
			}
			again = follow_pin();
		}
		/* The launcher's request, the moment it is written */
		if (!demand_mode && watch >= 0 && (p[1].revents & POLLIN)) {
			char ev[1024];

			while (read(watch, ev, sizeof ev) > 0) {}
			read_mode();
			read_request();
			again = follow_pin();
		}
		if (!(p[0].revents & POLLIN))
			continue;
		if (!demand_mode) {
			got = recv(sock, msg, sizeof msg - 1, 0);
			if (got <= 0)
				continue;
			msg[got] = '\0';
		} else if (got <= 0) {
			continue;
		}
		last = strrchr(msg, '/');
		/* The pin's cable, and the charger's input, which can settle
		 * after it */
		if (!demand_mode && (strstr(msg, "/extcon/") || strstr(msg, "/power_supply/") ||
		    strstr(msg, "/usb1/1-") || ((fixed_role || otg) && (strstr(msg, "/udc/") || strstr(msg, "/usb"))))) {
			again = follow_pin();
		}
		else if (!strncmp(msg, "add@", 4) && last && !strncmp(last, "/controlC", 9) &&
		         atoi(last + 9) > 0)
			dac_full(atoi(last + 9));
		/* The message's fields follow its header, each ended by a 0 */
		if (!strncmp(msg, "add@", 4))
			for (const char *f = msg + strlen(msg) + 1; f < msg + got; f += strlen(f) + 1)
				if (!strncmp(f, "MODALIAS=", 9))
					load_driver(f + 9);
		/* A whole device bound, its interfaces made: usb_modeswitch, if its
		 * id has a config */
		{
			char name[64], id[16];

			if (ur_switch_event(msg, (unsigned long)got, name, sizeof name, id, sizeof id))
				switch_mode(name, id);
		}
	}
}
