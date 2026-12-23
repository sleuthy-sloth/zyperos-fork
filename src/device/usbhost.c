/* SPDX-License-Identifier: GPL-3.0-only */
/* A USB port that plastron's usbrole makes a host (src/usbpower.h,
 * src/phonelink.h): usbrole's state, USB Accessory and MENU's setting, and
 * what the port powers: a phone's USB tethering, an iPhone, another ZyperOS
 * handheld (the Link Cable's other end). The same on every device whose port
 * usbrole drives, the GKD Pixel 2's and the R36S's (src/device/pixel2.c) and
 * the TrimUI Brick's and Smart Pro's (src/device/brick.c): its device file
 * includes this, with spawn.h's spawn_capture. Only files the kernel and
 * usbrole make: the USB devices on the bus, the network interfaces and
 * their drivers, usbrole's folder. */
#include <arpa/inet.h>
#include <dirent.h>
#include <fcntl.h>
#include <net/if.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include "phonelink.h"
#include "spawn.h"
#include "usbpeer.h"
#include "usbpower.h"

/* A small sysfs file whole, ended; false for none or empty */
static bool usbhost_read(const char *path, char *buf, size_t n)
{
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	ssize_t got;

	if (fd < 0) return false;
	got = read(fd, buf, n - 1);
	close(fd);
	if (got < 0) got = 0;
	buf[got] = '\0';
	return got > 0;
}

/* plastron's usbrole: its state, USB Accessory and the setting (usbpower.h) */
#define USBROLE_RUN "/run/usbrole"

bool plat_usb_power(usb_power *out) { return usbpower_read(USBROLE_RUN, out); }

bool plat_usb_power_grant(unsigned plug)
{
	bool ok = usbpower_request(USBROLE_RUN, plug);

	fprintf(stderr, "usb: power the device on the port (plug %u)%s\n", plug, ok ? "" : ": not written");
	return ok;
}

bool plat_usb_power_mode(bool automatic)
{
	bool ok = usbpower_mode(USBROLE_RUN, automatic);

	fprintf(stderr, "usb: accessories %s%s\n", automatic ? "powered automatically" : "asked about",
	        ok ? "" : ": not written");
	return ok;
}

bool plat_usb_host_demand(bool on)
{
	bool ok = usbpower_demand(USBROLE_RUN, on);

	fprintf(stderr, "usb: host mode %s%s\n", on ? "requested" : "off", ok ? "" : ": not written");
	return ok;
}

/* A phone's USB tethering (phonelink.h). The phone's network interface, by
 * its driver, renamed PHONELINK_IF while still down (the kernel gave it
 * "usb0" when that was free, and USB File Transfer's gadget needs that
 * name), brought up, and a lease asked of the phone's DHCP server once, as
 * Wi-Fi's is (plastron's wifi-dhcp): udhcpc stays and renews, its script
 * sets the address and a default route through the phone (whose internet the
 * handheld then has: the clock syncs, as on Wi-Fi). When the interface goes
 * (the cable out, tethering off), the client goes too. All that only with
 * `act` (the plug answered Phone); otherwise it is only looked at. A few
 * small reads; asked twice a second at most. */
#define PHONE_DHCP_PID "/var/run/udhcpc." PHONELINK_IF ".pid"

static pid_t phone_dhcp_running(void)
{
	char buf[16] = "";
	pid_t pid;

	if (!usbhost_read(PHONE_DHCP_PID, buf, sizeof buf)) return 0;
	pid = (pid_t)atoi(buf);
	return pid > 0 && kill(pid, 0) == 0 ? pid : 0;
}

/* The phone's network is gone: its client ended, and its name server taken
 * out of /etc/resolv.conf, which the client, ended by SIGTERM or stopped by
 * the interface going, leaves there (gone-links says what that did). Asked
 * for a phone that went under a port or a game too, whose launcher is
 * another one now, so the files say whether there is anything to do. */
static void phone_gone(void)
{
	char resolv[1024];
	pid_t pid = phone_dhcp_running();

	if (pid) {
		kill(pid, SIGTERM);
		unlink(PHONE_DHCP_PID);
		fprintf(stderr, "usb: the phone's network went\n");
	}
	if (usbhost_read("/etc/resolv.conf", resolv, sizeof resolv) && phonelink_left(resolv)) {
		char *argv[] = { "/bin/sh", PHONELINK_GONE, "deconfig", NULL };

		fprintf(stderr, "usb: the phone's name server taken out (%d)\n", spawn_capture(argv, NULL, 0, 3));
	}
}

static void phone_dhcp_start(const char *ifname)
{
	pid_t pid = fork();

	if (pid < 0) return;
	if (pid == 0) {
		if (fork() == 0) {
			char *argv[] = { "/sbin/udhcpc", "-i", (char *)ifname, "-S", "-t", "10", "-T", "3",
			                 "-b", "-p", PHONE_DHCP_PID, NULL };
			int null = open("/dev/null", O_RDWR);

			if (null >= 0) { dup2(null, 1); dup2(null, 2); }
			execv(argv[0], argv);
			_exit(127);
		}
		_exit(0);
	}
	waitpid(pid, NULL, 0);
	fprintf(stderr, "usb: the phone's network %s: asking it for an address\n", ifname);
}

static bool netdev_up(const char *ifname)
{
	char path[96], buf[32];

	snprintf(path, sizeof path, "/sys/class/net/%s/flags", ifname);
	return usbhost_read(path, buf, sizeof buf) && (strtoul(buf, NULL, 16) & 1);   /* IFF_UP */
}

bool plat_phone_link(bool act, char *ifname, size_t in, char *ip, size_t n)
{
	char names[16][IFNAMSIZ], drivers[16][32], name[IFNAMSIZ];
	const char *np[16], *dp[16];
	DIR *d = opendir("/sys/class/net");
	struct dirent *e;
	int count = 0, k, fd;

	if (ifname && in) ifname[0] = '\0';
	if (ip && n) ip[0] = '\0';
	while (d && count < 16 && (e = readdir(d))) {
		char path[300], link[256];
		ssize_t got;
		const char *base;

		if (e->d_name[0] == '.') continue;
		snprintf(names[count], sizeof names[count], "%.*s", IFNAMSIZ - 1, e->d_name);
		snprintf(path, sizeof path, "/sys/class/net/%s/device/driver", e->d_name);
		got = readlink(path, link, sizeof link - 1);
		link[got > 0 ? got : 0] = '\0';
		base = strrchr(link, '/');
		snprintf(drivers[count], sizeof drivers[count], "%.31s", base ? base + 1 : link);
		np[count] = names[count];
		dp[count] = drivers[count];
		count++;
	}
	if (d) closedir(d);
	if ((k = phonelink_pick(np, dp, count)) < 0) {
		if (act) phone_gone();
		return false;
	}
	snprintf(name, sizeof name, "%s", names[k]);
	if (act && strcmp(name, PHONELINK_IF) && !netdev_up(name)) {
		char *argv[] = { "/sbin/ip", "link", "set", "dev", name, "name", PHONELINK_IF, NULL };
		int r = spawn_capture(argv, NULL, 0, 3);

		fprintf(stderr, "usb: the phone's network (%s, %s) renamed %s (%d)\n", name, drivers[k],
		        PHONELINK_IF, r);
		if (r == 0) snprintf(name, sizeof name, "%s", PHONELINK_IF);
	}
	if (act && !netdev_up(name)) {
		char *argv[] = { "/sbin/ip", "link", "set", name, "up", NULL };

		fprintf(stderr, "usb: the phone's network up (%d)\n", spawn_capture(argv, NULL, 0, 3));
	}
	if (act && !phone_dhcp_running()) phone_dhcp_start(name);
	if (ifname && in) snprintf(ifname, in, "%s", name);
	if (ip && n && (fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0)) >= 0) {
		struct ifreq ifr;

		memset(&ifr, 0, sizeof ifr);
		snprintf(ifr.ifr_name, sizeof ifr.ifr_name, "%s", name);
		ifr.ifr_addr.sa_family = AF_INET;
		if (ioctl(fd, SIOCGIFADDR, &ifr) == 0)
			inet_ntop(AF_INET, &((struct sockaddr_in *)&ifr.ifr_addr)->sin_addr, ip, (socklen_t)n);
		close(fd);
	}
	return true;
}

/* The device on the port's bus is an iPhone (or an iPad): the bus's first
 * device, while the port is a host */
bool plat_usb_iphone(void)
{
	char v[16], prod[64];

	return usbhost_read("/sys/bus/usb/devices/1-1/idVendor", v, sizeof v) &&
	       usbhost_read("/sys/bus/usb/devices/1-1/product", prod, sizeof prod) &&
	       phonelink_is_iphone(v, prod);
}

/* ...or another ZyperOS handheld, the Link Cable's other end: its gadget's
 * maker, the same first device */
bool plat_usb_handheld(void)
{
	char maker[32];

	return usbhost_read("/sys/bus/usb/devices/1-1/manufacturer", maker, sizeof maker) &&
	       phonelink_is_handheld(maker);
}
