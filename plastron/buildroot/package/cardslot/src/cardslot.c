/* SPDX-License-Identifier: GPL-3.0-or-later */
/* cardslot: the second card slot's one owner. cardslot.h says what it does
 * and the files it keeps; card.c has its rules. This file gives the rules
 * their system calls and waits for the kernel, the FIFO and the checks. */
#define _GNU_SOURCE
#include "card.h"
#include "cardslot.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/netlink.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/resource.h>
#include <sys/signalfd.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define CHECK_OUT CS_RUN "/check.txt"
/* The check's report keeps its last lines on the system card, as datapart's */
#define REPORT_KEEP (64 * 1024)

static cs_config g_cfg;
static int g_kmsg = -1;

static void say(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void say(const char *fmt, ...)
{
	char line[256];
	int n = snprintf(line, sizeof line, "cardslot: ");
	va_list ap;

	va_start(ap, fmt);
	n += vsnprintf(line + n, sizeof line - (size_t)n - 1, fmt, ap);
	va_end(ap);
	if (n > (int)sizeof line - 2) n = (int)sizeof line - 2;
	line[n++] = '\n';
	if (g_kmsg < 0 || write(g_kmsg, line, (size_t)n) < 0)
		if (write(2, line, (size_t)n) < 0) return;
}

/* ---- the machine's system calls ------------------------------------------- */

typedef struct {
	int fd;
} dev_ctx;

static bool dev_read(void *ctx, unsigned long long off, void *buf, size_t n)
{
	return pread(((dev_ctx *)ctx)->fd, buf, n, (off_t)off) == (ssize_t)n;
}

static unsigned long long sys_size(const char *name)
{
	char path[128], buf[32];
	unsigned long long sectors = 0;
	int fd;
	ssize_t n;

	snprintf(path, sizeof path, "/sys/class/block/%s/size", name);
	fd = open(path, O_RDONLY | O_CLOEXEC);
	if (fd < 0) return 0;
	n = read(fd, buf, sizeof buf - 1);
	close(fd);
	if (n <= 0) return 0;
	buf[n] = 0;
	sectors = strtoull(buf, NULL, 10);
	return sectors * 512;   /* the block layer counts 512-byte sectors */
}

/* A candidate read from its first bytes */
static bool candidate(const char *name, cs_part *p)
{
	dev_ctx c;
	bool ok;

	memset(p, 0, sizeof *p);
	snprintf(p->dev, sizeof p->dev, "/dev/%s", name);
	p->size = sys_size(name);
	c.fd = open(p->dev, O_RDONLY | O_CLOEXEC);
	if (c.fd < 0) {
		say("%s: %s", p->dev, strerror(errno));
		return false;
	}
	ok = cs_probe(dev_read, &c, p->size, &p->fs);
	close(c.fd);
	return ok;
}

/* The card's partitions as sysfs lists them under its disk (each a folder
 * <disk>p<N>), else the whole disk; the largest with a filesystem */
static bool op_find(void *ctx, cs_part *out)
{
	enum { MAX = 16 };
	cs_part c[MAX];
	bool ok[MAX];
	char path[128];
	int n = 0, best;
	size_t dl = strlen(g_cfg.disk);
	DIR *d;
	struct dirent *e;

	(void)ctx;
	snprintf(path, sizeof path, "/sys/class/block/%s", g_cfg.disk);
	d = opendir(path);
	while (d && (e = readdir(d)) && n < MAX) {
		if (strncmp(e->d_name, g_cfg.disk, dl) || e->d_name[dl] != 'p') continue;
		ok[n] = candidate(e->d_name, &c[n]);
		n++;
	}
	if (d) closedir(d);
	if (!n) {
		ok[0] = candidate(g_cfg.disk, &c[0]);
		n = 1;
	}
	best = cs_pick(c, ok, n);
	if (best < 0) return false;
	*out = c[best];
	return true;
}

/* A check (read only, at the lowest priority: nobody waits for it) or the
 * asked repair (the person waits for it: the normal priority) */
static int fsck_start(const cs_part *p, bool repair)
{
	const char *prog = cs_fsck_prog(p->fs.fs);
	const char *opt = repair ? cs_fsck_repair_opt(p->fs.fs) : cs_fsck_opt(p->fs.fs);
	pid_t pid;

	pid = fork();
	if (pid < 0) {
		say("fork: %s", strerror(errno));
		return -1;
	}
	if (!pid) {
		int out = open(CHECK_OUT, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
		int in = open("/dev/null", O_RDONLY | O_CLOEXEC);
		sigset_t none;

		sigemptyset(&none);
		sigprocmask(SIG_SETMASK, &none, NULL);
		/* the lowest CPU and I/O priority there is: a game or the
		 * system card never waits for the second card's check */
		if (!repair) {
			setpriority(PRIO_PROCESS, 0, 19);
			/* IOPRIO_WHO_PROCESS 1, IOPRIO_CLASS_IDLE 3 << 13 (linux/ioprio.h) */
			syscall(SYS_ioprio_set, 1, 0, 3 << 13);
		}
		if (in >= 0) dup2(in, 0);
		if (out >= 0) {
			dup2(out, 1);
			dup2(out, 2);
		}
		execlp(prog, prog, opt, p->dev, (char *)NULL);
		_exit(127);
	}
	return (int)pid;
}

static int op_check_start(void *ctx, const cs_part *p)
{
	(void)ctx;
	return fsck_start(p, false);
}

static int op_repair_start(void *ctx, const cs_part *p)
{
	(void)ctx;
	return fsck_start(p, true);
}

static void op_check_stop(void *ctx, int pid)
{
	(void)ctx;
	kill((pid_t)pid, SIGTERM);
}

static int op_mount(void *ctx, const cs_part *p)
{
	(void)ctx;
	if (mount(p->dev, CS_MOUNT, p->fs.fs, MS_NOATIME | MS_NODEV | MS_NOSUID, cs_mount_data(p->fs.fs)) < 0)
		return errno;
	return 0;
}

static int op_umount(void *ctx, bool detach)
{
	(void)ctx;
	if (umount2(CS_MOUNT, detach ? MNT_DETACH : 0) < 0) return errno == EINVAL ? 0 : errno;
	return 0;
}

static void op_write(void *ctx, const char *text)
{
	size_t n = strlen(text);
	int fd = open(CS_STATE ".new", O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);

	(void)ctx;
	if (fd < 0 || write(fd, text, n) != (ssize_t)n || close(fd) < 0 || rename(CS_STATE ".new", CS_STATE) < 0)
		say("the state file: %s", strerror(errno));
}

static long op_now_ms(void *ctx)
{
	struct timespec t;

	(void)ctx;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static void op_log(void *ctx, const char *line)
{
	(void)ctx;
	say("%s", line);
}

static const cs_ops g_ops = {
	.find = op_find, .check_start = op_check_start, .repair_start = op_repair_start, .check_stop = op_check_stop,
	.mount = op_mount, .umount = op_umount, .write = op_write,
	.now_ms = op_now_ms, .log = op_log,
};

/* ---- the check's report, on the system card --------------------------------- */

/* The report after the ones before it, the file's last REPORT_KEEP bytes of
 * them kept, as datapart keeps the system card's (a whole line first) */
static void report(int status, long ms, const char *dev, const char *prog, const char *why)
{
	char old[REPORT_KEEP], text[8192], head[256];
	ssize_t n_old = 0, n_text = 0;
	int fd, out;
	time_t now = time(NULL);
	struct tm tm;
	char when[32] = "";

	if (!*g_cfg.check_log) return;
	fd = open(g_cfg.check_log, O_RDONLY | O_CLOEXEC);
	if (fd >= 0) {
		off_t end = lseek(fd, 0, SEEK_END), from = end > REPORT_KEEP ? end - REPORT_KEEP : 0;

		n_old = pread(fd, old, sizeof old, from);
		close(fd);
		if (n_old < 0) n_old = 0;
		if (from > 0) {
			char *nl = memchr(old, '\n', (size_t)n_old);
			ssize_t cut = nl ? nl - old + 1 : n_old;

			memmove(old, old + cut, (size_t)(n_old - cut));
			n_old -= cut;
		}
	}
	fd = open(CHECK_OUT, O_RDONLY | O_CLOEXEC);
	if (fd >= 0) {
		n_text = read(fd, text, sizeof text);
		close(fd);
		if (n_text < 0) n_text = 0;
	}
	if (localtime_r(&now, &tm)) strftime(when, sizeof when, "%Y-%m-%d %H:%M:%S", &tm);
	snprintf(head, sizeof head, "--- %s %s (%s) %s; %s: status %d after %ld ms\n",
	         when, dev, g_cfg.slot, why, prog, status, ms);
	{
		char tmp[300];
		const char *slash = strrchr(g_cfg.check_log, '/');

		if (slash) {
			char dir[256];
			size_t dl = (size_t)(slash - g_cfg.check_log);

			if (dl < sizeof dir) {
				memcpy(dir, g_cfg.check_log, dl);
				dir[dl] = 0;
				mkdir(dir, 0755);   /* the folder of the system card's logs */
			}
		}
		snprintf(tmp, sizeof tmp, "%s.new", g_cfg.check_log);
		out = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, 0644);
		if (out < 0) return;
		if (write(out, old, (size_t)n_old) != n_old || write(out, head, strlen(head)) < 0 ||
		    write(out, text, (size_t)n_text) != n_text || close(out) < 0 ||
		    rename(tmp, g_cfg.check_log) < 0)
			say("the check's report: %s", strerror(errno));
	}
}

/* ---- the events ------------------------------------------------------------- */

static cs_machine g_m;

static bool present(void)
{
	char sys[128], dev[64];

	snprintf(sys, sizeof sys, "/sys/class/block/%s", g_cfg.disk);
	snprintf(dev, sizeof dev, "/dev/%s", g_cfg.disk);
	return cs_disk_there(sys, dev);
}

static void uevents(int nl)
{
	char buf[8192];
	ssize_t n;

	for (;;) {
		struct sockaddr_nl from;
		socklen_t fl = sizeof from;
		cs_uevent e;
		int what;

		n = recvfrom(nl, buf, sizeof buf - 1, MSG_DONTWAIT, (struct sockaddr *)&from, &fl);
		if (n == 0) break;

		if (n < 0) {
			if (errno == EINTR) continue;
			if (errno == ENOBUFS) {
				/* events were lost: sysfs says how the slot is now */
				say("uevents lost; reading the slot again");
				if (present()) cs_added(&g_m);
				else cs_removed(&g_m);
				continue;
			}
			break;   /* EAGAIN: all read */
		}
		/* the kernel's own (port 0), never another program's */
		if (fl != sizeof from || from.nl_pid != 0) continue;
		buf[n] = 0;
		if (!cs_uevent_parse(buf, (size_t)n, &e)) continue;
		what = cs_uevent_for(&e, g_cfg.disk);
		if (what > 0) {
			say("%s in", g_cfg.slot);
			cs_added(&g_m);
		} else if (what < 0) {
			cs_removed(&g_m);
		}
	}
}

/* Request lines from the FIFO; a word longer than a line is dropped */
static void requests(int ctl)
{
	static char line[64];
	static size_t at;
	char buf[256];
	ssize_t n;

	while ((n = read(ctl, buf, sizeof buf)) > 0) {
		for (ssize_t i = 0; i < n; i++) {
			if (buf[i] == '\n') {
				line[at < sizeof line ? at : sizeof line - 1] = 0;
				if (at < sizeof line) cs_request(&g_m, line);
				at = 0;
			} else if (at < sizeof line) {
				line[at++] = buf[i];
			}
		}
	}
}

static void children(void)
{
	int st;
	pid_t pid;

	while ((pid = waitpid(-1, &st, WNOHANG)) > 0) {
		int status = WIFEXITED(st) ? WEXITSTATUS(st) : 128 + (WIFSIGNALED(st) ? WTERMSIG(st) : 0);

		if (pid == g_m.repair_pid && g_m.state == CS_REPAIRING) {
			char what[32];

			snprintf(what, sizeof what, "%s %s", cs_fsck_prog(g_m.part.fs.fs), cs_fsck_repair_opt(g_m.part.fs.fs));
			report(status, op_now_ms(NULL) - g_m.check_t0, g_m.part.dev, what, "a repair was asked for");
		} else if (pid == g_m.check_pid) {
			long ms = op_now_ms(NULL) - g_m.check_t0;
			char what[32];

			snprintf(what, sizeof what, "%s %s", cs_fsck_prog(g_m.part.fs.fs), cs_fsck_opt(g_m.part.fs.fs));
			say("%s %s finished with status %d", cs_fsck_prog(g_m.part.fs.fs), g_m.part.dev, status);
			report(status, ms, g_m.part.dev, what,
			       g_m.state == CS_REPAIRING ? "after its repair" : "was not unmounted cleanly");
		}
		cs_check_done(&g_m, (int)pid, status);
	}
}

int main(void)
{
	struct sockaddr_nl sa = { .nl_family = AF_NETLINK, .nl_groups = 1 };
	char text[2048];
	int fd, nl, ctl, sfd, rcv = 1 << 20;
	ssize_t n;
	sigset_t set;
	struct pollfd p[3];

	g_kmsg = open("/dev/kmsg", O_WRONLY | O_CLOEXEC);
	fd = open(CS_DEFAULT, O_RDONLY | O_CLOEXEC);
	n = fd >= 0 ? read(fd, text, sizeof text - 1) : -1;
	if (fd >= 0) close(fd);
	text[n > 0 ? n : 0] = 0;
	if (!cs_config_parse(text, &g_cfg)) {
		say(CS_DEFAULT " names no DISK= and SLOT=");
		return 1;
	}
	if (mkdir(CS_RUN, 0700) < 0 && errno != EEXIST) {
		say(CS_RUN ": %s", strerror(errno));
		return 1;
	}
	{
		struct stat st;

		if (!lstat(CS_CTL, &st) && !S_ISFIFO(st.st_mode)) unlink(CS_CTL);
		if (mkfifo(CS_CTL, 0600) < 0 && errno != EEXIST) {
			say(CS_CTL ": %s", strerror(errno));
			return 1;
		}
	}
	/* read and write: the FIFO never reads as ended between two writers */
	ctl = open(CS_CTL, O_RDWR | O_NONBLOCK | O_CLOEXEC);
	sigemptyset(&set);
	sigaddset(&set, SIGCHLD);
	sigaddset(&set, SIGTERM);
	sigaddset(&set, SIGINT);
	sigaddset(&set, SIGHUP);
	sigprocmask(SIG_BLOCK, &set, NULL);
	sfd = signalfd(-1, &set, SFD_CLOEXEC | SFD_NONBLOCK);
	/* the socket before the first look at sysfs, so a card that comes
	 * between the two is still an event */
	nl = socket(AF_NETLINK, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, NETLINK_KOBJECT_UEVENT);
	if (nl < 0 || bind(nl, (struct sockaddr *)&sa, sizeof sa) < 0 || ctl < 0 || sfd < 0) {
		say("start: %s", strerror(errno));
		return 1;
	}
	setsockopt(nl, SOL_SOCKET, SO_RCVBUFFORCE, &rcv, sizeof rcv);
	say("watching %s (%s)", g_cfg.disk, g_cfg.slot);
	cs_start(&g_m, &g_ops, &g_cfg, present());

	p[0] = (struct pollfd){ .fd = nl, .events = POLLIN };
	p[1] = (struct pollfd){ .fd = ctl, .events = POLLIN };
	p[2] = (struct pollfd){ .fd = sfd, .events = POLLIN };
	for (;;) {
		if (poll(p, 3, -1) < 0) {
			if (errno == EINTR) continue;
			say("poll: %s", strerror(errno));
			return 1;
		}
		if (p[2].revents & POLLIN) {
			struct signalfd_siginfo si;

			while (read(sfd, &si, sizeof si) == sizeof si) {
				if (si.ssi_signo == SIGCHLD) children();
				else if (si.ssi_signo == SIGTERM || si.ssi_signo == SIGINT) {
					cs_stop(&g_m);
					say("stopped");
					return 0;
				}
			}
		}
		if (p[0].revents & POLLIN) uevents(nl);
		if (p[1].revents & POLLIN) requests(ctl);
	}
}
