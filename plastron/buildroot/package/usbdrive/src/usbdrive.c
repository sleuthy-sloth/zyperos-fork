/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * usbdrive: the GKD Pixel 2's card as a USB drive, the rules in drive.h.
 *
 *   usbdrive FRAMES LAUNCH
 *
 * Run by ZyperOS's launch.sh in place of itself (exec) when ZyperOS asks
 * for it (Computer Connected > USB Drive): FRAMES is a folder in /tmp with
 * the pictures ZyperOS drew for it before it left, in its language and theme
 * (raw, the panel's own 480x640 turned, as splash --still shows them):
 * connected.raw ("Connected as a USB drive. Eject it on the computer to
 * finish."), finishing.raw and failed.raw. LAUNCH is launch.sh on the card,
 * run again once the card is back. Everything here is the image's, so
 * nothing holds the card while it is the computer's.
 *
 * With ZyperOS's atlas in FRAMES too (atlas.h), connected.raw is held here
 * rather than by splash, and its two tiles say what moves, how fast and
 * how much each way, once a second, from what the gadget itself served
 * (drivestat.h: the f_mass_storage thread's own bytes, the card's /sys
 * stat only as a fallback); only a change is drawn, so an idle drive costs
 * nothing. The same look tells the side lights' gauge what moves, one short
 * line on its FIFO, never waited for: a wave down while the computer writes,
 * up while it reads (drivestat.h's dst_lights_line).
 *
 * The handheld's own buttons work on it too (drive.h's drv_key): FUNCTION
 * and volume step the brightness on the launcher's ladder (bright.txt), its
 * bar shown for a moment (bright.raw) and the rung left for ZyperOS to keep;
 * B ejects from the handheld (f_mass_storage's forced_eject, so the computer
 * sees the medium go), asking first on confirm.raw if the computer wrote in
 * the last 5 s.
 *
 * On a port that is a USB host by default (the R36S's, hostport.h), the
 * port is held for the computer while the card is its own, as ZyperOS's File
 * Transfer holds it, and let go once the drive is unbound; and the cable's
 * end is the gadget's bus suspended, as such a port reads no power coming
 * in (drive.h's drv_wait_bus).
 *
 * On a handheld with a second card slot (package/cardslot, second.h), the
 * second card goes to the computer too, as a second drive: once the system
 * card is free, cardslot is asked to hold the card, and when it says "held"
 * the card's partition is the drive function's lun.1 (luns.h), with an
 * inquiry of its own beside the games partition's (inquiry.h). The export
 * then ends once the computer ejected both drives, on B (both taken away),
 * at the cable's end or on POWER; the card is then given back to cardslot,
 * which reads it again, checks it if the computer left it dirty, and mounts
 * it. The page is ZyperOS's connected2.raw then, naming both drives. A card
 * cardslot will not lend leaves the drive as it was, the system card alone.
 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <linux/input.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "atlas.h"
#include "cardslot.h"   /* package/cardslot: the second card's files */
#include "cfgaside.h"
#include "device.h"
#include "drive.h"
#include "drivestat.h"
#include "gbind.h"
#include "hostport.h"
#include "inquiry.h"
#include "luns.h"
#include "panel.h"
#include "second.h"

#define CARD       "/mnt/SDCARD"
#define PART       DEV_PART
#define GADGET     DEV_GADGET
#define PART_STAT  DEV_PART_STAT
#define BACKLIGHT  DEV_BACKLIGHT
#define GAUGE_FIFO "/run/gauge"   /* the side lights' gauge (package/gauge) */
#define BRIGHT_OUT "/tmp/zyperos_usbdrive_bright"   /* the rung, for ZyperOS to keep */
#define BAR_MS     1500u                            /* the bar up this long after a press */

static pid_t still;          /* splash --still showing a frame */
/* The drives the computer gets: 1 the games partition, 2 with the second
 * card's (luns.h) */
static int luns = 1;
/* The second card, held from cardslot for lun.1 (second.h): its device and
 * its partition's /sys stat */
static bool card2_held;
static char card2_file[64], card2_stat[96];
/* The connected page ZyperOS left: connected2.raw names both drives */
static const char *connected = "connected.raw";
/* Where power coming in is read, NULL on a port that reads none (device.h) */
static const char *const vbus_in = DEV_VBUS_IN;
static char  frames[PATH_MAX];

static void say(const char *fmt, const char *arg)
{
	char line[256];
	int fd = open("/dev/kmsg", O_WRONLY | O_CLOEXEC);

	snprintf(line, sizeof line, fmt, arg ? arg : "");
	if (fd >= 0) {
		if (write(fd, line, strlen(line)) < 0) { /* nothing to do */ }
		close(fd);
	}
}

/* One line to the side lights' gauge, on the FIFO it makes and holds, never
 * waiting: nothing when no gauge reads it (ENXIO) or its pipe is full, and
 * nothing kept for later. A gauge that dies between the open and the write
 * raises SIGPIPE, which is taken here rather than ending the export. */
static void gauge_say(const char *line)
{
	char buf[64];
	int n = snprintf(buf, sizeof buf, "%s\n", line), fd;
	sigset_t pipe_sig, old;
	struct timespec none = { 0, 0 };

	if (n <= 1 || n >= (int)sizeof buf) return;
	fd = open(GAUGE_FIFO, O_WRONLY | O_NONBLOCK | O_CLOEXEC);
	if (fd < 0) return;
	sigemptyset(&pipe_sig);
	sigaddset(&pipe_sig, SIGPIPE);
	sigprocmask(SIG_BLOCK, &pipe_sig, &old);
	if (write(fd, buf, (size_t)n) < 0 && errno == EPIPE)
		sigtimedwait(&pipe_sig, NULL, &none);   /* the pending SIGPIPE, taken */
	sigprocmask(SIG_SETMASK, &old, NULL);
	close(fd);
}

static unsigned now_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (unsigned)(t.tv_sec * 1000u + t.tv_nsec / 1000000u);
}

static int put(const char *path, const char *text)
{
	int fd = open(path, O_WRONLY | O_CLOEXEC), ok;

	if (fd < 0) return -1;
	ok = write(fd, text, strlen(text)) == (ssize_t)strlen(text) ? 0 : -1;
	close(fd);
	return ok;
}

static int get(const char *path, char *out, size_t n)
{
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	ssize_t got;

	out[0] = '\0';
	if (fd < 0) return -1;
	got = read(fd, out, n - 1);
	close(fd);
	out[got > 0 ? got : 0] = '\0';
	out[strcspn(out, "\n")] = '\0';
	return 0;
}

/* One of ZyperOS's pictures on the panel, in place of the last */
static void show(const char *name)
{
	char path[PATH_MAX + 32];

	if (still > 0) { kill(still, SIGTERM); waitpid(still, NULL, 0); still = 0; }
	snprintf(path, sizeof path, "%s/%s", frames, name);
#ifdef USBDRIVE_BRICK
	/* The Brick's splash holds no picture: its panel does (panel_fb.c). A
	 * picture is 480 rows of ZyperOS's canvas at 0.625: 640 wide on a 4:3
	 * one, wider on the Smart Pro's 16:9, so its width is its file's size */
	{
		struct stat st;
		int w = stat(path, &st) == 0 && st.st_size > 0 && st.st_size % (480 * 4) == 0
		        ? (int)(st.st_size / (480 * 4)) : 640;

		if (w < 320 || w > 1280) w = 640;
		if (!panel_show(path, w, 480, DEV_TURNED)) say("usbdrive: %s not shown\n", name);
	}
	return;
#endif
	if (access(path, R_OK) || access("/usr/lib/zyperos/splash", X_OK)) return;
	if ((still = fork()) == 0) {
		execl("/usr/lib/zyperos/splash", "splash", "--still", path, (char *)NULL);
		_exit(127);
	}
}

/* The connected page with its live rows (atlas.h): the page ZyperOS drew,
 * the atlas, and the page being made, all landscape */
static struct {
	bool on;
	at_layout l;
	uint32_t *base, *atlas, *page;
	uint32_t *confirm;           /* the question's page, NULL for none */
	bool covered;                /* the question is up over the page */
	dst_state d;
	unsigned looked;
} live;

/* The brightness: the launcher's ladder and rung, and its bar at each rung */
static struct {
	bool on;
	at_bright b;
	uint32_t *bars;              /* rungs x bar.w x bar.h, NULL for no bar */
	unsigned until;              /* the bar comes down then, 0 not up */
} bri;

static bool live_start(void)
{
	char path[PATH_MAX + 32], text[4096];
	size_t n = 0;
	FILE *f;

	snprintf(path, sizeof path, "%s/atlas.txt", frames);
	if (!(f = fopen(path, "r"))) return false;
	n = fread(text, 1, sizeof text - 1, f);
	fclose(f);
	text[n] = '\0';
	if (!at_parse(text, &live.l)) {
		say("usbdrive: the atlas is not usable: the page as it is\n", NULL);
		return false;
	}
	n = (size_t)live.l.w * live.l.h;
	live.base = malloc(n * 4);
	live.atlas = malloc(n * 4);
	live.page = malloc(n * 4);
	if (!live.base || !live.atlas || !live.page) return false;
	snprintf(path, sizeof path, "%s/%s", frames, connected);
	if (!at_load(path, live.l.w, live.l.h, DEV_TURNED, live.base)) return false;
	snprintf(path, sizeof path, "%s/atlas.raw", frames);
	if (!at_load(path, live.l.w, live.l.h, DEV_TURNED, live.atlas)) return false;
	memcpy(live.page, live.base, n * 4);
	/* The question's page, for B while the computer may still be copying */
	if ((live.confirm = malloc(n * 4))) {
		snprintf(path, sizeof path, "%s/confirm.raw", frames);
		if (!at_load(path, live.l.w, live.l.h, DEV_TURNED, live.confirm)) {
			free(live.confirm);
			live.confirm = NULL;
		}
	}
	if (!panel_open(live.page, live.l.w, live.l.h)) return false;
	live.on = true;
	return true;
}

/* What is on the panel now: the page, or the question over it */
static const uint32_t *live_shown(void)
{
	return live.covered && live.confirm ? live.confirm : live.page;
}

/* bright.txt, and on the live page the bar's pictures */
static void bright_start(void)
{
	char path[PATH_MAX + 32], text[1024];
	size_t n;
	FILE *f;

	snprintf(path, sizeof path, "%s/bright.txt", frames);
	if (!(f = fopen(path, "r"))) return;
	n = fread(text, 1, sizeof text - 1, f);
	fclose(f);
	text[n] = '\0';
	/* The bar is drawn on the live page alone: without it, no page to hold
	 * the bar to, and the ladder is what counts */
	if (!at_parse_bright(text, live.on ? live.l.w : 0, live.on ? live.l.h : 0, &bri.b)) {
		say("usbdrive: bright.txt is not usable: no brightness\n", NULL);
		return;
	}
	bri.on = true;
	if (!live.on) return;
	n = (size_t)bri.b.rungs * bri.b.bar.w * bri.b.bar.h;
	snprintf(path, sizeof path, "%s/bright.raw", frames);
	if ((bri.bars = malloc(n * 4)) && (f = fopen(path, "rb"))) {
		if (fread(bri.bars, 4, n, f) != n) { free(bri.bars); bri.bars = NULL; }
		fclose(f);
	} else {
		free(bri.bars);
		bri.bars = NULL;
	}
}

/* The rung set, kept for ZyperOS, and its bar shown */
static void bright_set(int level, unsigned now)
{
	char text[16];

	snprintf(text, sizeof text, "%d\n", bri.b.ladder[level]);
#ifdef USBDRIVE_BRICK
	{
		/* The disp2 engine's DISP_LCD_SET_BRIGHTNESS, screen 0, as
		 * ZyperOS's Brick file sets it (no /sys/class/backlight) */
		unsigned long a[4] = { 0, (unsigned long)bri.b.ladder[level], 0, 0 };
		int fd = open("/dev/disp", O_RDWR | O_CLOEXEC);

		if (fd >= 0) {
			ioctl(fd, 0x102, a);
			close(fd);
		}
	}
#else
	put(BACKLIGHT, text);
#endif
	{
		int fd = open(BRIGHT_OUT, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);

		snprintf(text, sizeof text, "%d\n", level);
		if (fd >= 0) {
			if (write(fd, text, strlen(text)) < 0) { /* the next start keeps its own */ }
			close(fd);
		}
	}
	if (live.on && bri.bars) {
		const at_rect *r = &bri.b.bar;

		panel_blit(bri.bars + (size_t)level * r->w * r->h, r->w, r->h, r->x, r->y);
		bri.until = now + BAR_MS;
		if (!bri.until) bri.until = 1;
	}
}

/* The bar down once its time is up: the panel's own picture back under it */
static void bright_follow(unsigned now)
{
	const at_rect *r = &bri.b.bar;

	if (!bri.until || (int)(now - bri.until) < 0) return;
	bri.until = 0;
	if (live.on) panel_update(live_shown(), r->x, r->y, r->w, r->h);
}

/* A way's three slots: its mark, moving or idle, its speed, its total */
static void live_way(const dst_way *w, int mark_slot, int on, int off, int speed_slot, int total_slot)
{
	int tok[DST_FMT_MAX], n, k;
	const int slots[3] = { mark_slot, speed_slot, total_slot };

	for (k = 0; k < 3; k++) {
		const at_rect *r = &live.l.slot[slots[k]];

		if (k == 0) {
			tok[0] = w->active ? on : off;
			n = 1;
		} else {
			int fam = k == 1 ? AT_BIG : AT_SMALL, i;

			n = k == 1 ? dst_fmt_rate(w->rate, tok, DST_FMT_MAX) : dst_fmt_total(w->total, tok, DST_FMT_MAX);
			for (i = 0; i < n; i++) tok[i] += fam;
		}
		at_compose(&live.l, slots[k], tok, n, live.atlas, live.page);
		/* Under the question, the page is kept up to date out of sight */
		if (!live.covered) panel_update(live.page, r->x, r->y, r->w, r->h);
	}
}

/* What moves, counted where the gadget serves it: the f_mass_storage
 * kernel thread's own I/O counters (drivestat.h). Found by name once the
 * gadget is bound, looked for again until then; while it cannot be read
 * the block stat stands in for the tiles and B always asks. */
static struct {
	int pid;                     /* "file-storage", 0 not found yet */
	bool sure;                   /* the last look read its counters */
	int source;                  /* what live.d counts: 0 none yet, 1 the thread, 2 the stat */
} io;

static int io_find(void)
{
	DIR *d = opendir("/proc");
	struct dirent *e;
	int pid = 0;

	while (d && (e = readdir(d)) && !pid) {
		char p[64], comm[32];
		int n = atoi(e->d_name);

		if (n <= 1) continue;
		snprintf(p, sizeof p, "/proc/%d/comm", n);
		if (!get(p, comm, sizeof comm) && !strcmp(comm, "file-storage")) pid = n;
	}
	if (d) closedir(d);
	return pid;
}

/* The bytes read from the cards and written to them: the thread's, which
 * serves every LUN of the function and so counts both drives, or the
 * stat's sectors when it cannot be read (io.sure says which), each drive's
 * partition added up */
static bool io_read(unsigned long long *rd, unsigned long long *wr)
{
	char text[512], p[64];
	unsigned long long r2, w2;
	int fd;
	ssize_t n;

	if (!io.pid) io.pid = io_find();
	io.sure = false;
	if (io.pid) {
		snprintf(p, sizeof p, "/proc/%d/io", io.pid);
		if ((fd = open(p, O_RDONLY | O_CLOEXEC)) >= 0) {
			n = read(fd, text, sizeof text - 1);
			close(fd);
			text[n > 0 ? n : 0] = '\0';
			io.sure = n > 0 && dst_parse_io(text, rd, wr);
		}
		if (!io.sure) io.pid = 0;     /* gone, or not that thread: looked for again */
	}
	if (io.sure) return true;
	if (get(PART_STAT, text, sizeof text) || !dst_parse_stat(text, rd, wr)) return false;
	if (luns < 2) return true;
	if (get(card2_stat, text, sizeof text) || !dst_parse_stat(text, &r2, &w2)) return false;
	*rd += r2;
	*wr += w2;
	return true;
}

/* /proc/meminfo's Dirty: written by the computer, not on the card yet */
static unsigned long io_dirty_kb(void)
{
	char text[2048];
	unsigned long kb = 0;
	int fd = open("/proc/meminfo", O_RDONLY | O_CLOEXEC);
	ssize_t n;

	if (fd < 0) return 0;
	n = read(fd, text, sizeof text - 1);
	close(fd);
	text[n > 0 ? n : 0] = '\0';
	return n > 0 && drv_parse_dirty(text, &kb) ? kb : 0;
}

/* Once a second; the tiles drawn when what they say changed, and the side
 * lights told what moves (drivestat.h's dst_lights_line): a wave while it
 * moves, rest when it stops */
static void live_follow(void)
{
	unsigned long long rd, wr;
	unsigned now = now_ms();
	char line[64];
	bool changed;
	int source;

	/* Followed with or without the live page: B's question needs when the
	 * computer last wrote */
	if (live.looked && now - live.looked < 1000u) return;
	live.looked = now;
	if (!io_read(&rd, &wr)) return;
	/* A new source counts from where it is: the thread's bytes and the
	 * stat's are not the same count */
	source = io.sure ? 1 : 2;
	if (source != io.source) {
		if (io.source) say("usbdrive: counting %s\n", io.sure ? "the gadget's own bytes" : "the card's blocks");
		if (live.d.lit) gauge_say("move 0 0");
		memset(&live.d, 0, sizeof live.d);
		io.source = source;
	}
	changed = dst_step(&live.d, rd, wr, now);
	if (dst_lights_line(&live.d, line, sizeof line)) gauge_say(line);
	if (!changed || !live.on) return;
	live_way(&live.d.in, AT_SLOT_MARK_IN, AT_G_IN_ON, AT_G_IN_OFF, AT_SLOT_SPEED_IN, AT_SLOT_TOTAL_IN);
	live_way(&live.d.out, AT_SLOT_MARK_OUT, AT_G_OUT_ON, AT_G_OUT_OFF, AT_SLOT_SPEED_OUT, AT_SLOT_TOTAL_OUT);
}

/* The live page down: whatever splash put up since is on glass */
static void live_stop(void)
{
	if (live.on) panel_close();
	live.on = false;
}

static bool mounted(void)
{
	char line[512];
	FILE *f = fopen("/proc/mounts", "r");
	bool on = false;

	while (f && fgets(line, sizeof line, f))
		if (strstr(line, " " CARD " ")) on = true;
	if (f) fclose(f);
	return on;
}

/* Is this link under the card? */
static bool on_card(const char *link)
{
	char to[PATH_MAX];
	ssize_t n = readlink(link, to, sizeof to - 1);

	if (n <= 0) return false;
	to[n] = '\0';
	return !strncmp(to, CARD "/", strlen(CARD) + 1) || !strcmp(to, CARD);
}

/* Every process but this one and its picture that has the card open: its
 * folder, its program or a file. Signalled with `sig` when it is not 0. */
static int holders(int sig)
{
	DIR *d = opendir("/proc");
	struct dirent *e;
	int n = 0;

	while (d && (e = readdir(d))) {
		char p[64], fdd[64];
		pid_t pid = (pid_t)atoi(e->d_name);
		bool holds = false;
		DIR *fds;
		struct dirent *f;

		if (pid <= 1 || pid == getpid() || pid == still) continue;
		snprintf(p, sizeof p, "/proc/%d/cwd", pid);
		holds = on_card(p);
		snprintf(p, sizeof p, "/proc/%d/exe", pid);
		holds = holds || on_card(p);
		snprintf(fdd, sizeof fdd, "/proc/%d/fd", pid);
		if (!holds && (fds = opendir(fdd))) {
			while (!holds && (f = readdir(fds))) {
				char fp[PATH_MAX];

				if (f->d_name[0] == '.') continue;
				snprintf(fp, sizeof fp, "%s/%s", fdd, f->d_name);
				holds = on_card(fp);
			}
			closedir(fds);
		}
		if (!holds) continue;
		n++;
		if (sig) kill(pid, sig);
	}
	if (d) closedir(d);
	return n;
}

/* The card free: what holds it asked to go, then made to; what a port
 * mounted from it unmounted; synced and unmounted as at shutdown */
static bool card_off(void)
{
	char line[512], mounts[16][256];
	int n = 0, i, tries;
	FILE *f;

	if (holders(SIGTERM)) sleep(1);
	if (holders(SIGKILL)) usleep(300000);
	/* A port's loop devices and bind mounts under the card, newest first */
	if ((f = fopen("/proc/mounts", "r"))) {
		while (n < 16 && fgets(line, sizeof line, f)) {
			char dev[256], dir[256];

			if (sscanf(line, "%255s %255s", dev, dir) == 2 &&
			    !strncmp(dir, CARD "/", strlen(CARD) + 1))
				snprintf(mounts[n++], sizeof mounts[0], "%s", dir);
		}
		fclose(f);
	}
	for (i = n - 1; i >= 0; i--)
		if (umount(mounts[i])) umount2(mounts[i], MNT_DETACH);
	sync();
	for (tries = 0; tries < 60 && mounted(); tries++) {
		if (!umount(CARD)) break;
		usleep(50000);
	}
	return !mounted();
}

static void card_on(void)
{
	/* datapart's own start: checked first when the computer left it dirty */
	if (system("/etc/init.d/datapart start > /dev/null 2>&1")) say("usbdrive: the card did not mount again\n", NULL);
}

/* Whether `dev` or a partition of it is mounted; true when /proc/mounts
 * cannot be read, so a card that cannot be told free is not exported */
static bool dev_mounted(const char *dev)
{
	char line[512];
	FILE *f = fopen("/proc/mounts", "r");
	bool on = !f;

	while (f && !on && fgets(line, sizeof line, f)) on = sc_mounted(line, dev);
	if (f) fclose(f);
	return on;
}

/* Whether the kernel still has a file system on `dev`. This process's list
 * of mounts does not say so of one mounted in another mount namespace, nor
 * of one let go with MNT_DETACH that something still uses; an exclusive open
 * does: a mount holds its device that way, so the open is refused (EBUSY)
 * until the last one is gone. Any other error is a device that cannot be
 * told free: taken, so not exported. */
static bool dev_taken(const char *dev)
{
	int fd = open(dev, O_RDONLY | O_EXCL | O_CLOEXEC);

	if (fd < 0) {
		char why[96];

		snprintf(why, sizeof why, "%s: %s", dev, strerror(errno));
		say("usbdrive: not free: %s\n", why);
		return true;
	}
	close(fd);
	return false;
}

/* The second card for lun.1, on a handheld with a second card slot: held
 * from cardslot when it can lend it (second.h), unmounted by it, and
 * nothing of it mounted. Nothing to say with no slot (no state file). */
static void second_hold(void)
{
	sc_state st, held;
	const char *name;

	if (!sc_read(CS_STATE, &st)) return;
	if (!sc_lendable(&st)) {
		say("usbdrive: the second card is %s: the system card alone\n", st.state);
		return;
	}
	if (!sc_hold(CS_CTL, CS_STATE, &held)) {
		sc_read(CS_STATE, &st);
		say("usbdrive: cardslot kept the second card (%s): the system card alone\n",
		    st.refused[0] ? st.refused : st.state[0] ? st.state : "no answer");
		return;
	}
	card2_held = true;
	if (!sc_lun_file(&held, card2_file, sizeof card2_file)) {
		say("usbdrive: the second card was held with no device to give: the system card alone\n", NULL);
		return;
	}
	if (!drv_may_export(dev_mounted(card2_file), 0, dev_taken(card2_file))) {
		say("usbdrive: %s is still mounted: the system card alone\n", card2_file);
		return;
	}
	name = strrchr(card2_file, '/') + 1;
	snprintf(card2_stat, sizeof card2_stat, "/sys/class/block/%s/stat", name);
	luns = 2;
	say("usbdrive: the second card held for the computer (%s)\n", card2_file);
}

/* The second card back to cardslot, which reads it again, checks it if the
 * computer left it dirty and mounts it. After the system card's own mount:
 * a check's report goes on the system card (cardslot.h's CHECK_LOG) */
static void second_release(void)
{
	if (!card2_held) return;
	card2_held = false;
	if (sc_request(CS_CTL, CS_REQ_RELEASE)) say("usbdrive: the second card given back to cardslot\n", NULL);
	else say("usbdrive: no cardslot to give the second card back to: it reads the card when it starts\n", NULL);
}

static char udc[64];
/* The USB link's owner, NULL where this writes the UDC file (device.h) */
static const char *const link_owner = DEV_LINK_OWNER;
/* The gadget's other configurations while the card is the computer's */
static cfg_aside_t aside;

/* The port held for the computer while the card is its own, on a port that
 * is a USB host by default (DEV_PORT_HOLD, hostport.h): the launcher's hold,
 * handed to launch.sh, which this process is now, written again with this
 * id; and let go once the drive is unbound, so usbrole makes the port a host
 * again, its 5 V on. Nothing on a port that is a device first. */
static const char *const port_request = DEV_PORT_HOLD;
static bool port_gone;

static void port_hold(void)
{
	if (!port_request) return;
	if (hostport_hold(port_request, (long)getpid())) say("usbdrive: the port held for the computer (%s)\n", port_request);
	else say("usbdrive: the port's hold could not be written again (%s)\n", port_request);
}

/* Once, whichever way it ends: the request is this process's (handed to it,
 * or written by it) */
static void port_let_go(void)
{
	if (!port_request || port_gone) return;
	hostport_let_go(port_request);
	port_gone = true;
	say("usbdrive: the port let go: a host again once no computer's session is on it\n", NULL);
}

/* The cable's end on a port that reads no power coming in: the gadget's bus
 * suspended (hostport.h), each change said; unreadable is not suspended, so
 * the computer's eject, B and POWER still end it */
static bool bus_suspended(void)
{
	static int was = -2;
	int now = hostport_suspended("/sys/class/udc", udc);

	if (now != was) {
		say(now < 0 ? "usbdrive: the gadget's bus: unreadable\n"
		    : now ? "usbdrive: the gadget's bus: suspended\n" : "usbdrive: the gadget's bus: awake\n", NULL);
		was = now;
	}
	return now == 1;
}

/* The gadget on the controller, or let go: by the link's owner where the
 * board has one (gbind.h, DEV_LINK_OWNER), which says when it is done; else
 * the UDC file written here. False when it was not done. */
static bool gadget_bind(bool on)
{
	if (!udc[0]) {
		DIR *d = opendir("/sys/class/udc");
		struct dirent *e;

		while (d && (e = readdir(d)))
			if (e->d_name[0] != '.') { snprintf(udc, sizeof udc, "%s", e->d_name); break; }
		if (d) closedir(d);
	}
	return gb_bind(GADGET, udc, link_owner, on, say);
}

/* The drive's serial was written by export_on, so export_off takes it back */
static bool serial_ours;

/* The partition as the gadget's one function, in NCM's place, and its one
 * configuration: the others set aside (cfgaside.h; a Mac set the Pixel 2's
 * c.2, "Fed by a handheld", over the drive in c.1, and got no drive). A
 * device id of its own (bcdDevice), so Windows does not reuse what it chose
 * for NCM. With the second card held, its partition the function's second
 * LUN (luns.h) */
static bool export_on(void)
{
	/* What each drive tells the computer it is (inquiry.h) */
	const luns_drive drives[LUNS_MAX] = { { PART, INQUIRY }, { card2_file, INQUIRY_SECOND } };
	int took;

	/* With an owner, the configuration is edited only once it has let the
	 * gadget go (its configs cannot change under a bound gadget) */
	if (!gadget_bind(false) && link_owner) return false;
	if (cfg_aside(GADGET, &aside)) {
		say("usbdrive: the gadget's other configurations would not go: not exported\n", NULL);
		return false;
	}
	unlink(GADGET "/configs/c.1/ncm.usb0");
	if (!(took = luns_on(GADGET, drives, luns))) {
		say("usbdrive: the LUN did not take " PART "\n", NULL);
		return false;
	}
	if (took < luns) {
		say("usbdrive: the second LUN did not take %s: the system card alone\n", card2_file);
		luns = took;
	}
	/* A serial of its own while it is a drive (luns.h): with none, Windows
	 * showed the second card's drive no disk */
	serial_ours = luns_serial_on(GADGET) == 1;
	if (!serial_ours) say("usbdrive: the drive has no serial of its own\n", NULL);
	put(GADGET "/bcdDevice", "0x0301");
	put(GADGET "/configs/c.1/strings/0x409/configuration", "Mass Storage");
	if (!gadget_bind(true) && link_owner) return false;
	return true;
}

static void export_off(void)
{
	gadget_bind(false);
	if (!luns_off(GADGET)) say("usbdrive: the drive's function did not come down whole\n", NULL);
	if (serial_ours && !luns_serial_off(GADGET)) say("usbdrive: the drive's serial not taken back\n", NULL);
	serial_ours = false;
	put(GADGET "/bcdDevice", "0x0201");
	put(GADGET "/configs/c.1/strings/0x409/configuration", "NCM");
	if (symlink(GADGET "/functions/ncm.usb0", GADGET "/configs/c.1/ncm.usb0") && errno != EEXIST)
		say("usbdrive: NCM not linked back\n", NULL);
	if (cfg_back(GADGET, &aside))
		say("usbdrive: a configuration set aside did not come back whole\n", NULL);
	/* Unbound: ZyperOS binds it when it is asked to (its usblink.h) */
}

/* POWER, grabbed from powerkey while the card is the computer's: its press
 * is this program's, so the card is un-exported before the power goes */
static int power_open(void)
{
	for (int i = 0; i < 32; i++) {
		char path[32];
		unsigned char keys[KEY_MAX / 8 + 1] = { 0 };
		int fd;

		snprintf(path, sizeof path, "/dev/input/event%d", i);
		if ((fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC)) < 0) continue;
		if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys), keys) >= 0 && (keys[KEY_POWER / 8] & (1 << (KEY_POWER % 8)))) {
			ioctl(fd, EVIOCGRAB, 1);
			return fd;
		}
		close(fd);
	}
	return -1;
}

static bool power_pressed(int fd)
{
	struct input_event ev;
	bool down = false;

	while (fd >= 0 && read(fd, &ev, sizeof ev) == sizeof ev)
		if (ev.type == EV_KEY && ev.code == KEY_POWER && ev.value == 0) down = true;
	return down;
}

/* The joypad (A, B, FUNCTION) and the volume keys, read but not grabbed:
 * nothing else reads them while ZyperOS is away */
static bool input_has(int fd, int code)
{
	unsigned char keys[KEY_MAX / 8 + 1] = { 0 };

	return fd >= 0 && ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys), keys) >= 0 && (keys[code / 8] & (1 << (code % 8)));
}

static int input_with(int code)
{
	for (int i = 0; i < 32; i++) {
		char path[32];
		int fd;

		snprintf(path, sizeof path, "/dev/input/event%d", i);
		if ((fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC)) < 0) continue;
		if (input_has(fd, code)) return fd;
		close(fd);
	}
	return -1;
}

/* Each press and release on `fd` through drv_key; the first action that
 * ends or changes the page is acted on, the rest of the batch read */
static drv_act keys_read(int fd, drv_keys *k, unsigned now)
{
	struct input_event ev;
	drv_act act = DRV_A_NONE;

	while (fd >= 0 && read(fd, &ev, sizeof ev) == sizeof ev) {
		int key = -1;
		drv_act a;

		if (ev.type != EV_KEY || ev.value == 2) continue;
		switch (ev.code) {
		case DEV_KEY_FN:    key = DRV_K_FN; break;
		case KEY_VOLUMEUP:  key = DRV_K_VOLUP; break;
		case KEY_VOLUMEDOWN:key = DRV_K_VOLDN; break;
		case DEV_KEY_A:     key = DRV_K_A; break;
		case DEV_KEY_B:     key = DRV_K_B; break;
#ifdef USBDRIVE_BRICK
		/* F1 and F2, the Brick's brightness keys: the chord's step,
		 * FUNCTION taken as held for the press */
		case BTN_THUMBL:
		case BTN_THUMBR: {
			bool was = k->fn;

			if (!bri.on || ev.value != 1) continue;
			k->fn = true;
			a = drv_key(k, ev.code == BTN_THUMBR ? DRV_K_VOLUP : DRV_K_VOLDN, true, false);
			k->fn = was;
			if (a == DRV_A_BRIGHT) bright_set(k->level, now);
			continue;
		}
#endif
		default:            continue;
		}
		if (!bri.on && (key == DRV_K_VOLUP || key == DRV_K_VOLDN)) continue;
		a = drv_key(k, key, ev.value == 1,
		            drv_copying(io.sure, live.d.in.total > 0, now, live.d.in.moved_ms, io_dirty_kb()));
		if (a == DRV_A_BRIGHT) {
			char line[48];

			bright_set(k->level, now);
			/* The level on the side lights too, as on the shelf */
			if (drv_bright_line(line, sizeof line, k->level, k->max) > 0) gauge_say(line);
		}
		else if (a != DRV_A_NONE && act == DRV_A_NONE) act = a;
	}
	return act;
}

static void back_to_zyperos(const char *launch)
{
	/* For ZyperOS: this plug was answered (its usblink_skip_ask) */
	int fd = open("/tmp/zyperos_usbdrive_back", O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);

	if (fd >= 0) close(fd);
	if (still > 0) { kill(still, SIGTERM); waitpid(still, NULL, 0); still = 0; }
	port_let_go();
	say("usbdrive: back to ZyperOS\n", NULL);
	execl("/bin/sh", "sh", launch, (char *)NULL);
	say("usbdrive: %s did not start\n", launch);
	_exit(1);
}

int main(int argc, char **argv)
{
	drv_wait w = { 0 };
	drv_end end = DRV_STAY;
	char v[64], st[32];
	int pfd, pad, vol;
	drv_keys keys = { 0 };

	if (argc < 3) {
		fprintf(stderr, "usage: usbdrive FRAMES LAUNCH\n");
		return 2;
	}
	snprintf(frames, sizeof frames, "%s", argv[1]);
	/* Nothing of launch.sh's kept open (its script is on the card) */
	for (int fd = 3; fd < 1024; fd++) close(fd);
	signal(SIGPIPE, SIG_IGN);
	signal(SIGHUP, SIG_IGN);
	show("finishing.raw");
	port_hold();
	say("usbdrive: the card for the computer: freeing it\n", NULL);
	/* Fail closed: not exported unless unmounted, nothing holds it and the
	 * kernel has no file system on it */
	if (!card_off() || !drv_may_export(mounted(), holders(0), dev_taken(PART))) {
		say("usbdrive: the card is still in use: not exported\n", NULL);
		show("failed.raw");
		sleep(5);
		if (!mounted()) card_on();
		back_to_zyperos(argv[2]);
	}
	second_hold();
	if (!export_on()) {
		export_off();
		show("failed.raw");
		sleep(5);
		card_on();
		second_release();
		back_to_zyperos(argv[2]);
	}
	say(luns > 1 ? "usbdrive: both cards are the computer's\n" : "usbdrive: the card is the computer's\n", NULL);
	/* ZyperOS's page for two drives names both */
	if (luns > 1) {
		char p[PATH_MAX + 32];

		snprintf(p, sizeof p, "%s/connected2.raw", frames);
		if (!access(p, R_OK)) connected = "connected2.raw";
		else say("usbdrive: no page for two drives: the page for one\n", NULL);
	}
	/* The live page when the atlas is there; else the page as ZyperOS drew
	 * it, as before. The page goes up before splash lets go, so the panel
	 * never goes black between them. */
	if (live_start()) {
		if (still > 0) { kill(still, SIGTERM); waitpid(still, NULL, 0); still = 0; }
		say("usbdrive: the page's rows follow the card\n", NULL);
		live_follow();
	} else {
		show(connected);
	}
	bright_start();
	pfd = power_open();
	pad = input_with(DEV_KEY_A);
	/* The volume keys are a device of their own (the Pixel 2's, the Smart
	 * Pro's LRADC) or the gamepad's (the Brick's brick-pad), where a second
	 * reader of the same device would see each press twice */
	vol = input_has(pad, KEY_VOLUMEUP) ? -1 : input_with(KEY_VOLUMEUP);
	keys.level = bri.on ? bri.b.level : 0;
	keys.max = bri.on ? bri.b.rungs - 1 : 0;
	while (end == DRV_STAY) {
		struct pollfd pf[3] = { { pfd, POLLIN, 0 }, { pad, POLLIN, 0 }, { vol, POLLIN, 0 } };
		unsigned now;
		drv_act act;

		/* A press wakes it at once; else five looks a second */
		poll(pf, 3, 200);
		now = now_ms();
		act = keys_read(pad, &keys, now);
		if (act == DRV_A_NONE) act = keys_read(vol, &keys, now);
		else keys_read(vol, &keys, now);
		if (act == DRV_A_ASK) {
			char why[96];

			snprintf(why, sizeof why, "%s, last write %u ms ago, %lu kB dirty",
			         io.sure ? "the gadget's bytes" : "not sure", now - live.d.in.moved_ms, io_dirty_kb());
			say("usbdrive: B while the computer may still be copying: asked (%s)\n", why);
			if (live.on && live.confirm) {
				live.covered = true;
				panel_update(live.confirm, 0, 0, live.l.w, live.l.h);
			} else {
				show("confirm.raw");
			}
		} else if (act == DRV_A_KEEP) {
			if (live.on) {
				live.covered = false;
				panel_update(live.page, 0, 0, live.l.w, live.l.h);
			} else {
				show(connected);
			}
		} else if (act == DRV_A_EJECT) {
			/* Each drive's medium taken away, as a computer sees a card
			 * pulled from its reader: it lets go of them, then the export
			 * ends as an eject */
			luns_eject(GADGET, luns);
			end = DRV_PIXEL;
			break;
		}
		bright_follow(now);
		{
			char p[160];
			/* A drive the computer has not ejected yet: the export ends
			 * once every one is (luns.h) */
			bool files = luns_any_file(GADGET, luns);

			snprintf(p, sizeof p, "/sys/class/udc/%s/state", udc);
			get(p, st, sizeof st);
			/* The cable by the power coming in where the port reads it,
			 * else by the gadget's bus */
			if (vbus_in) {
				get(vbus_in, v, sizeof v);
				end = drv_wait_step(&w, !strcmp(v, "1"), files, !strcmp(st, "configured"),
				                    power_pressed(pfd), now_ms());
			} else {
				end = drv_wait_bus(&w, bus_suspended(), files, !strcmp(st, "configured"),
				                   power_pressed(pfd), now_ms());
			}
		}
		live_follow();
	}
	/* The side lights back to the battery at once */
	if (live.d.lit) gauge_say("move 0 0");
	say(end == DRV_EJECTED ? "usbdrive: ejected by the computer\n"
	    : end == DRV_PIXEL ? "usbdrive: ejected on the handheld\n"
	    : end == DRV_UNPLUGGED ? "usbdrive: the cable came out\n"
	    : end == DRV_SUSPENDED ? "usbdrive: the computer let the bus go: the cable came out, or it went to sleep\n"
	    : end == DRV_POWER ? "usbdrive: POWER\n" : "usbdrive: no computer took it\n", NULL);
	show("finishing.raw");
	/* splash has the display now; the live page's buffer can go */
	usleep(100000);
	live_stop();
	export_off();
	sync();
	/* Unbound: the port can be a host again (the link off first, then the
	 * hold, as File Transfer's close does) */
	port_let_go();
	if (pfd >= 0) { ioctl(pfd, EVIOCGRAB, 0); close(pfd); }
	if (pad >= 0) close(pad);
	if (vol >= 0) close(vol);
	if (end == DRV_POWER) {
		if (still > 0) { kill(still, SIGTERM); waitpid(still, NULL, 0); }
		execl("/sbin/poweroff", "poweroff", (char *)NULL);
		return 1;
	}
	card_on();
	second_release();
	back_to_zyperos(argv[2]);
	return 0;
}
