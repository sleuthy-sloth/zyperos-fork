/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * hwdog: pets the SoC's hardware watchdog, so a handheld that stops is
 * reset rather than left frozen with its backlight on.
 *
 * The chain on the Pixel 2 and the other RK3326 handhelds, from power on
 * (linux-px2.config, boot-prelude.cmd): U-Boot starts the PX30's watchdog;
 * the kernel pets it from its driver's probe until something opens
 * /dev/watchdog, for watchdog.open_timeout=60 s at most; this opens it at
 * init's first step and pets it from then on, with a WATCHDOG_S timeout. A
 * kernel that stops anywhere, before init or after, stops the petting: the
 * watchdog's first stage, an interrupt, panics (the kernel's dw_wdt patch,
 * linux-px2.config), and the panic restarts the handheld through the RK817,
 * which pstore's RAM and the card come back from; crashlog reports it at the
 * next start. The chip's own reset, one stage later, is for a kernel that
 * takes no interrupt.
 *
 * On the TrimUI Brick and Smart Pro (the A133, Allwinner's 4.9 kernel): its
 * driver, sunxi_wdt, starts the watchdog at its probe with its longest
 * timeout, 16 s (CONFIG_SUNXI_WDOG_BOOTON, TrimUI's own setting), and the
 * kernel never pets it, so this opens it right after init's mounts. The
 * chip takes no WATCHDOG_S: this keeps the device's own timeout and pets it
 * at a sixth of whatever timeout the device took, the PX30's 10 s of 60, so
 * each pet has the same five sixths to spare. Its reset is every restart's
 * on that chip: plastron's TF-A restarts it by arming this same watchdog.
 * There the RAM keeps nothing across the reset, so no pstore: what this
 * did last is a note in the RTC's general-purpose registers instead (-n,
 * below), which keep it as long as the battery is in.
 *
 * What it must never do is reset a handheld that is only busy. The false
 * reset plastron PR #115 feared was a petter late on a slow card under a
 * long copy: so this touches no file after it starts (its every page locked
 * in RAM, mlockall, so not even a page of its own code is read back from the
 * card), runs at a real-time priority (SCHED_FIFO) above anything the copy
 * or a game runs, and has five sixths of the timeout to spare at each pet
 * (50 s of the PX30's 60).
 *
 * And the launcher, where it says it is alive: ZyperOS's launcher writes a
 * heartbeat into BEAT (a count, in RAM) while its main loop comes round or
 * holds a long task on purpose (ZyperOS's src/wdog.h), and its launch.sh
 * takes the file away once the launcher has ended. A launcher that stops
 * in its loop is its own watchdog's first, which restarts the handheld at
 * 120 s. One stuck in the kernel with every thread of it (a wait on the
 * GPU, its way out) was nobody's: the screen stayed as it was, and the
 * kernel's log went with the power when POWER was held. So a heartbeat
 * unchanged for BEAT_S: the blocked tasks into the kernel's log (sysrq w),
 * and no more petting, so the watchdog's first stage panics within
 * WATCHDOG_S and pstore keeps the whole log for crashlog (a W); on the
 * A133, the chip resets within its 16 s and the note says why. That is a
 * record of the fault and a restart, not a cure. No file is no launcher on
 * purpose (a port, USB Drive, a power-off, a start before the launcher's
 * loop, a launcher from before the heartbeat): petted as before. Reading
 * it touches no card: /run is RAM.
 *
 *   hwdog -b   from init's first sysinit line: in the background at once
 *   hwdog      from a respawn line: waits for the device while another
 *              hwdog has it (EBUSY), and takes over if that one goes
 *   -n FILE:OFFSET  the note, four bytes at OFFSET in FILE (the A133's
 *              /sys/bus/nvmem/devices/sunxi-rtc-gpdata0/nvmem:28, the RTC's
 *              word 7): "hwdA" once the watchdog is armed, "hwdL" when the
 *              launcher's heartbeat stood still and the petting ended,
 *              "hwdS" at a shutdown's stop. At the start after, -b reads it
 *              before anything else and says how the session before ended:
 *              L, the watchdog's reset of a stuck launcher; A, no shutdown
 *              while petted, so the watchdog's reset of a system that had
 *              stopped, a restart that skipped the shutdown, or the power
 *              cut; S, a shutdown. Written at those three moments only,
 *              and never the card: sysfs, the RTC's own registers.
 *
 * And POWER held (-p MS, a board whose power chip cuts the power itself
 * when POWER is held, the TrimUI handhelds' AXP at 10 s): a handheld whose
 * game stopped while the system ran (a Brick on 1.1.2, 2026-12-20: twice,
 * the watchdog petted to the end) was turned off by holding POWER, the power
 * chip's cut took what the card had not yet been given, and the card's
 * check at the next start repaired it (fsck.exfat status 1), or lost a
 * player's settings, saves and videos with it (Board #250). So this watches
 * the power key too, the kernel's KEY_POWER, in the wait between two pets:
 * held for MS, everything is written to the card (sync), every mount made
 * read-only (sysrq u, which a file still open for writing does not stop),
 * and the handheld turned off (reboot, RB_POWER_OFF), the SysRq keys' own
 * S, U and O, ahead of the chip's cut. A press of any shorter length is the
 * launcher's, as ever. The note says so at the next start ("hwdP").
 * The key's events start the count, and its state in the kernel
 * (EVIOCGKEY), looked at four times a second while it counts, ends it: the
 * launcher takes the key for itself over a stopped port (EVIOCGRAB,
 * src/device/brick.c's plat_input_alone), and a release then never comes
 * here as an event. The state is the device's own, whoever holds it.
 *
 * A shutdown's TERM stops the watchdog (the magic close: no NOWAYOUT), as a
 * shutdown waits on the card for as long as it takes. No /dev/watchdog (an
 * older kernel, QEMU): it says so once and does nothing more, and its
 * respawn copy waits for good rather than respawning.
 *
 * A test of the chain, zytest on the kernel's line (U-Boot's boot.scr takes
 * it from /zytest.txt on the boot partition, once, and empties the file):
 *   zytest=hang    init held at this step for good, the device never
 *                  opened: the kernel stops petting at open_timeout, and
 *                  the chip resets about 60 s into the start
 *   zytest=stall   armed and never petted: a reset about 60 s after
 */
#include <errno.h>
#include <stdarg.h>
#include <stdbool.h>
#include <fcntl.h>
#include <getopt.h>
#include <dirent.h>
#include <linux/input.h>
#include <linux/watchdog.h>
#include <poll.h>
#include <sched.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/reboot.h>
#include <time.h>
#include <unistd.h>

#define DEVICE     "/dev/watchdog"
#define KMSG       "/dev/kmsg"
#define BEAT       "/run/zyperos-heartbeat"     /* ZyperOS's WDOG_BEAT */
#define SYSRQ      "/proc/sysrq-trigger"
#define WATCHDOG_S 60
#define PET_PARTS  6         /* a pet at a sixth of the timeout: 10 s of 60 */
#define PET_S      10        /* where the device says no timeout */
#define BEAT_S     150       /* past the launcher's own restart, 120 s */
#define WAIT_S     5         /* between two tries while another hwdog has it */
#define RT_PRIO    10

static volatile sig_atomic_t g_stop;
/* ZyperOS's tools/hwdog-check.sh: a file for the device, the kernel's log,
 * the heartbeat and sysrq, and shorter times, from the environment, in a
 * build for it only */
static const char *g_device = DEVICE, *g_kmsg = KMSG, *g_beat = BEAT, *g_sysrq = SYSRQ;
static unsigned g_pet_s, g_beat_s = BEAT_S;   /* g_pet_s 0: from the timeout */
/* -p MS: POWER held that long, the card made safe and the handheld off (above),
 * 0 none. The power key's device: the first of /dev/input's with KEY_POWER,
 * or the check's file; the mounts from /proc/mounts, or the check's file */
static unsigned g_hold_ms;
static const char *g_input, *g_mounts = "/proc/mounts";
#define HOLD_LOOK_MS 250     /* between two looks at the key's state while it is held */
#ifdef HWDOG_CHECK
static const char *g_keystate;   /* the check's file for the key's state: "1" down */
#endif

/* The note across a reset (-n): its file, open from the start on, and where
 * in it */
static int g_note = -1, g_note_errno;
static off_t g_note_at;
static const char *g_note_file;
#define NOTE_ARMED    "hwdA"
#define NOTE_LAUNCHER "hwdL"
#define NOTE_SHUTDOWN "hwdS"
#define NOTE_POWER    "hwdP"
#define NOTE_KEY      "hwdK"        /* POWER down, seen, and not yet held long enough */
/* -t: the seconds since the start at each pet, in the RTC's word 4, for
 * railnote's report (a test card's, Board #225) */
static bool g_pet_note;
#define PET_WORD_AT   16

static void on_term(int sig)
{
	(void)sig;
	g_stop = 1;
}

/* One line in the kernel's log, which pstore keeps across a reset */
static void say(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void say(const char *fmt, ...)
{
	char line[256];
	va_list ap;
	int n, fd;

	n = snprintf(line, sizeof line, "<13>hwdog: ");
	va_start(ap, fmt);
	n += vsnprintf(line + n, sizeof line - (size_t)n - 1, fmt, ap);
	va_end(ap);
	if (n > (int)sizeof line - 2) n = (int)sizeof line - 2;
	line[n++] = '\n';
	if ((fd = open(g_kmsg, O_WRONLY | O_APPEND | O_CLOEXEC)) >= 0) {
		if (write(fd, line, (size_t)n) < 0) { /* nowhere else to say it */ }
		close(fd);
	}
}

static void nap(unsigned s)
{
	struct timespec t = { (time_t)s, 0 };

	while (!g_stop && nanosleep(&t, &t) < 0 && errno == EINTR) { }
}

static void forever(void)
{
	for (;;) pause();
}

static unsigned mono_s(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (unsigned)t.tv_sec;
}

/* The launcher's heartbeat: its file's start in `v`, or false for no file */
static bool beat_read(char *v, size_t size)
{
	int fd = open(g_beat, O_RDONLY | O_CLOEXEC);
	ssize_t n;

	if (fd < 0) return false;
	n = read(fd, v, size - 1);
	close(fd);
	v[n > 0 ? n : 0] = '\0';
	return true;
}

/* Whether the launcher's heartbeat has stood still for g_beat_s, looked at
 * once a pet. A new file, or a file again after none, starts the count. */
static bool beat_stopped(void)
{
	static char last[32];
	static bool watching, said;
	static unsigned since;
	char v[32];
	unsigned now = mono_s();

	if (!beat_read(v, sizeof v)) {
		watching = false;
		return false;
	}
	if (!watching || strcmp(v, last)) {
		if (!said) say("watching the launcher's heartbeat, %s: %u s unchanged is a stuck launcher", g_beat, g_beat_s);
		said = true;
		watching = true;
		snprintf(last, sizeof last, "%s", v);
		since = now;
		return false;
	}
	return now - since >= g_beat_s;
}

/* -n FILE:OFFSET: the note's file opened, or said why not */
static void note_open(char *spec)
{
	char *colon = strrchr(spec, ':'), *end;
	long at;

	if (!colon || colon == spec) return;
	at = strtol(colon + 1, &end, 10);
	if (*end || at < 0) return;
	*colon = '\0';
	g_note_file = spec;
	g_note_at = (off_t)at;
	g_note = open(spec, O_RDWR | O_CLOEXEC);
	g_note_errno = errno;
}

/* The note written: one of NOTE_*, four bytes, said once if it fails */
static void note_put(const char *what)
{
	static bool said;

	if (g_note < 0) return;
	if (pwrite(g_note, what, 4, g_note_at) != 4 && !said) {
		say("the note not written to %s:%lld (%s)", g_note_file, (long long)g_note_at, strerror(errno));
		said = true;
	}
}

/* The time of this pet, as railnote.c reads it (pet_at, sum) */
static void pet_put(void)
{
	unsigned s = mono_s() / 2u;
	uint32_t w = (s > 65535u ? 65535u : s) << 16 | 0xd600u;
	uint8_t sum = (uint8_t)(0x5au * 3u + (w >> 24) + (w >> 16) + (w >> 8));

	w |= sum;
	if (g_note < 0 || pwrite(g_note, &w, 4, PET_WORD_AT) != 4) { /* the note says enough */ }
}

/* How the session before ended, from its note, said once at the start */
static void note_said(void)
{
	char v[4];

	if (!g_note_file) return;
	if (g_note < 0) {
		say("no note across a reset: %s (%s)", g_note_file, strerror(g_note_errno));
		return;
	}
	if (pread(g_note, v, 4, g_note_at) != 4) {
		say("the note in %s:%lld not read (%s)", g_note_file, (long long)g_note_at, strerror(errno));
		return;
	}
	if (!memcmp(v, NOTE_LAUNCHER, 4))
		say("the session before ended in the watchdog's reset: the launcher's heartbeat had stood still, "
		    "so the watchdog was no longer petted (the note in %s)", g_note_file);
	else if (!memcmp(v, NOTE_ARMED, 4))
		say("the session before ended with no shutdown while the watchdog was petted: the watchdog's "
		    "reset of a system that had stopped, a restart that skipped the shutdown, or the power cut "
		    "(the note in %s)", g_note_file);
	else if (!memcmp(v, NOTE_KEY, 4))
		say("the session before ended with POWER down and seen here, but not turned off by this: let go "
		    "never seen, or the power chip's cut came first (the note in %s)", g_note_file);
	else if (!memcmp(v, NOTE_SHUTDOWN, 4))
		say("the session before ended with a shutdown (the note in %s)", g_note_file);
	else if (!memcmp(v, NOTE_POWER, 4))
		say("the session before ended with POWER held: the card written and made read-only, then the "
		    "handheld turned off, ahead of the power chip's cut (the note in %s)", g_note_file);
	else
		say("no note from the session before in %s:%lld (%02x%02x%02x%02x): the first start with one, "
		    "or the RTC lost its power", g_note_file, (long long)g_note_at,
		    (unsigned char)v[0], (unsigned char)v[1], (unsigned char)v[2], (unsigned char)v[3]);
}

/* One SysRq key; appended, so the check's stand-in keeps each in order */
static void sysrq(char what)
{
	int fd = open(g_sysrq, O_WRONLY | O_APPEND | O_CLOEXEC);

	if (fd < 0) return;
	if (write(fd, &what, 1) < 0) { /* the panic still comes */ }
	close(fd);
}

static unsigned mono_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (unsigned)t.tv_sec * 1000u + (unsigned)(t.tv_nsec / 1000000);
}

/* The power key: the first input device that has KEY_POWER, read without
 * waiting; -1 for none */
static int power_key_open(void)
{
	unsigned long bits[KEY_MAX / (8 * sizeof(unsigned long)) + 1];
	char path[64];
	int i, fd;

	if (g_input) return open(g_input, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
	for (i = 0; i < 64; i++) {
		snprintf(path, sizeof path, "/dev/input/event%d", i);
		if ((fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC)) < 0) continue;
		memset(bits, 0, sizeof bits);
		if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof bits), bits) >= 0 &&
		    (bits[KEY_POWER / (8 * sizeof(unsigned long))] >> (KEY_POWER % (8 * sizeof(unsigned long)))) & 1)
			return fd;
		close(fd);
	}
	return -1;
}

/* Whether POWER is down now, as the kernel has it: the device's state, which
 * another program's grab does not hide. Unreadable, it is not down: the
 * handheld is never turned off on a guess */
static bool power_key_down(int fd)
{
	unsigned long bits[KEY_MAX / (8 * sizeof(unsigned long)) + 1];

#ifdef HWDOG_CHECK
	if (g_keystate) {
		FILE *f = fopen(g_keystate, "re");
		int c = f ? fgetc(f) : EOF;

		if (f) fclose(f);
		return c == '1';
	}
#endif
	memset(bits, 0, sizeof bits);
	return ioctl(fd, EVIOCGKEY(sizeof bits), bits) >= 0 &&
	       ((bits[KEY_POWER / (8 * sizeof(unsigned long))] >> (KEY_POWER % (8 * sizeof(unsigned long)))) & 1);
}

/* Every mount of a block device read-only in the mounts' list */
static bool all_read_only(void)
{
	char line[512], dev[160], dir[160], type[32], opts[200];
	bool all = true;
	FILE *f = fopen(g_mounts, "re");

	if (!f) return true;
	while (fgets(line, sizeof line, f))
		if (sscanf(line, "%159s %159s %31s %199s", dev, dir, type, opts) == 4 && !strncmp(dev, "/dev/", 5) &&
		    strncmp(opts, "ro", 2) != 0)
			all = false;
	fclose(f);
	return all;
}

/* POWER held for g_hold_ms: the card written, read-only, and off */
static void power_held(void)
{
	unsigned t0;

	say("POWER held %u s: everything written to the card, every mount made read-only, and the handheld "
	    "turned off, ahead of the power chip's own cut", g_hold_ms / 1000u);
	note_put(NOTE_POWER);
	sync();
	sysrq('u');
	/* The kernel makes them read-only in a work of its own: turned off once
	 * it is done, and no later than the power chip would */
	for (t0 = mono_ms(); !all_read_only() && mono_ms() - t0 < 2000u;) {
		struct timespec t = { 0, 50000000 };

		nanosleep(&t, NULL);
	}
	sync();
#ifdef HWDOG_CHECK
	sysrq('o');
#else
	reboot(RB_POWER_OFF);
#endif
	forever();
}

/* The key's press or release, noted with -t: a press seen here leaves "hwdK"
 * until its release, so a power chip's cut says whether this ran at all */
static unsigned key_seen(unsigned since)
{
	static bool down;

	if (g_pet_note && down != (since != 0)) note_put(since ? NOTE_KEY : NOTE_ARMED);
	down = since != 0;
	return since;
}

/* The wait between two pets, with the power key's events read as they
 * come: POWER held for g_hold_ms ends in power_held. *held: since when it
 * is held, 0 not. The key's descriptor back, -1 once its device is gone. */
static int pet_wait(int key, unsigned *held)
{
	unsigned end = mono_ms() + g_pet_s * 1000u;

	while (!g_stop) {
		unsigned now = mono_ms(), left;
		struct pollfd p = { key, POLLIN, 0 };
		struct input_event ev[16];
		ssize_t n;
		int i;

		if ((int)(end - now) <= 0) break;
		left = end - now;
		if (*held && !power_key_down(key)) *held = key_seen(0);
		if (*held) {
			if ((int)(*held + g_hold_ms - now) <= 0) power_held();
			if (*held + g_hold_ms - now < left) left = *held + g_hold_ms - now;
			if (left > HOLD_LOOK_MS) left = HOLD_LOOK_MS;
		}
		if (poll(&p, 1, (int)left) <= 0) continue;
		if (p.revents & (POLLERR | POLLHUP | POLLNVAL)) {
			unsigned at = mono_ms();

			close(key);
			*held = key_seen(0);
			say("the power key's device went: looked for again at each pet");
			nap((int)(end - at) > 0 ? (end - at) / 1000u : 0);
			return -1;
		}
		while ((n = read(key, ev, sizeof ev)) > 0)
			for (i = 0; i < (int)(n / (ssize_t)sizeof ev[0]); i++)
				if (ev[i].type == EV_KEY && ev[i].code == KEY_POWER && ev[i].value != 2)
					*held = key_seen(ev[i].value ? (mono_ms() | 1u) : 0);
	}
	return key;
}

int main(int argc, char **argv)
{
	const char *test = getenv("zytest");
	bool background = false;
	struct sigaction sa;
	struct sched_param sp = { .sched_priority = RT_PRIO };
	int fd, opt, timeout = WATCHDOG_S, key = -1;
	unsigned held = 0;
	bool waited = false, key_missed = false;

	while ((opt = getopt(argc, argv, "bn:p:t")) != -1) {
		if (opt == 'b') background = true;
		else if (opt == 'n') note_open(optarg);
		else if (opt == 'p') g_hold_ms = (unsigned)atoi(optarg);
		else if (opt == 't') g_pet_note = true;
	}

#ifdef HWDOG_CHECK
	if (getenv("HWDOG_DEVICE")) g_device = getenv("HWDOG_DEVICE");
	if (getenv("HWDOG_KMSG")) g_kmsg = getenv("HWDOG_KMSG");
	if (getenv("HWDOG_BEAT")) g_beat = getenv("HWDOG_BEAT");
	if (getenv("HWDOG_SYSRQ")) g_sysrq = getenv("HWDOG_SYSRQ");
	if (getenv("HWDOG_PET_S")) g_pet_s = (unsigned)atoi(getenv("HWDOG_PET_S"));
	if (getenv("HWDOG_BEAT_S")) g_beat_s = (unsigned)atoi(getenv("HWDOG_BEAT_S"));
	if (getenv("HWDOG_INPUT")) g_input = getenv("HWDOG_INPUT");
	if (getenv("HWDOG_MOUNTS")) g_mounts = getenv("HWDOG_MOUNTS");
	g_keystate = getenv("HWDOG_KEYSTATE");
#endif

	/* The session before's note, read in init's own line, before anything
	 * of this session could write it */
	if (background) note_said();
	if (background && test && !strncmp(test, "hang", 4)) {
		say("zytest=hang: init held here, %s never opened: the kernel pets it until "
		    "watchdog.open_timeout, then the chip resets (a test)", g_device);
		forever();
	}
	if (background) {
		pid_t pid = fork();

		if (pid < 0) return 1;
		if (pid > 0) return 0;               /* init goes on at once */
		setsid();
	}
	memset(&sa, 0, sizeof sa);
	sa.sa_handler = on_term;
	sigemptyset(&sa.sa_mask);
	sigaction(SIGTERM, &sa, NULL);
	sigaction(SIGINT, &sa, NULL);
	signal(SIGHUP, SIG_IGN);
	/* Nothing of this read from the card again, and first in line for the CPU */
	if (mlockall(MCL_CURRENT | MCL_FUTURE)) say("mlockall failed (%s): going on", strerror(errno));
	if (sched_setscheduler(0, SCHED_FIFO, &sp)) say("no real-time priority (%s): going on", strerror(errno));

	for (;;) {
		if ((fd = open(g_device, O_WRONLY | O_CLOEXEC)) >= 0) break;
		if (errno == EBUSY) {                /* the other hwdog has it */
			waited = true;
			nap(WAIT_S);
			if (g_stop) return 0;
			continue;
		}
		if (background) {
			say("no %s (%s): nothing to pet", g_device, strerror(errno));
			return 0;
		}
		forever();                           /* respawned: wait for good, quietly */
	}
	if (ioctl(fd, WDIOC_SETTIMEOUT, &timeout) < 0) {
		say("%d s not taken (%s): the device's own timeout kept", timeout, strerror(errno));
		timeout = 0;
		ioctl(fd, WDIOC_GETTIMEOUT, &timeout);
	}
	if (!g_pet_s)
		g_pet_s = timeout >= PET_PARTS ? (unsigned)timeout / PET_PARTS : timeout > 0 ? 1 : PET_S;
	note_put(NOTE_ARMED);
	say("%s armed%s: %d s, petted every %u s", g_device, waited ? ", taken over" : "", timeout, g_pet_s);
	if (test && !strncmp(test, "stall", 5)) {
		say("zytest=stall: never petted from here: the chip resets in %d s (a test)", timeout);
		forever();
	}
	while (!g_stop) {
		if (beat_stopped()) {
			say("the launcher's heartbeat has not changed for %u s: its blocked tasks below (sysrq w), "
			    "and %s no longer petted: the watchdog resets the handheld within %d s",
			    g_beat_s, g_device, timeout);
			note_put(NOTE_LAUNCHER);
			sysrq('w');
			/* For good: a shutdown's TERM no longer stops it, and the
			 * respawned hwdog never gets the device */
			forever();
		}
		ioctl(fd, WDIOC_KEEPALIVE, 0);
		if (g_pet_note) pet_put();
		/* The power key, and again at each pet while there is none: its
		 * driver may come after this, which starts right after the mounts */
		if (g_hold_ms && key < 0) {
			key = power_key_open();
			if (key >= 0)
				say("POWER held %u s: the card made safe and the handheld off, ahead of the power chip's cut",
				    g_hold_ms / 1000u);
			else if (!key_missed)
				say("no power key yet: looked for again at each pet");
			key_missed = key < 0;
		}
		if (key >= 0)
			key = pet_wait(key, &held);
		else
			nap(g_pet_s);
	}
	/* A shutdown: stopped, so its wait on the card is never cut short */
	if (write(fd, "V", 1) != 1) say("the magic close failed (%s)", strerror(errno));
	close(fd);
	note_put(NOTE_SHUTDOWN);
	say("stopped at the shutdown");
	return 0;
}
