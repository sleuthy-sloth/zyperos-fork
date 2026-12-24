/* zyhome: MENU+START, held a second, ends whatever runs and brings back the
 * home. The way out of a dead end: a game that will not open its menu, a
 * port that ignores MENU, a screen that stopped answering.
 *
 * Run by launch.sh for the whole time ZyperOS is up, beside everything and
 * owned by nothing, so it still works when the launcher, Diatom or a port is
 * the thing that is stuck. It only reads the pad (no grab), so every press
 * still reaches whoever had it.
 *
 * What it does, in order:
 *   1. leaves CTL_HOME_FLAG, so the launcher that starts next starts on the
 *      home and continues no game (src/main.c);
 *   2. a port running (its record, src/ctl.h): USR2 to launch.sh, the
 *      in-game menu's own Quit; if the port is still there after
 *      PORT_GRACE_MS, its process group is killed;
 *   3. otherwise the launcher: TERM, which ends a game the way POWER's save
 *      does (the resident is told to stop, the state is written); if it is
 *      still up after LAUNCHER_GRACE_MS, KILL to it and to Diatom.
 * launch.sh then starts Diatom and the launcher again, as after any exit.
 *
 * MENU and START are the codes the device's input table maps to them
 * (src/device/<id>_input.h, which mk/cross.mk names for the build: the
 * image's, <ID>_IMAGE_INPUT, every code the pads of the handhelds its image
 * carries send), so a handheld that runs it needs no line here; and MENU is
 * also the player's MENU Button (R3, L3, SELECT held: src/menubutton.h),
 * which the launcher leaves beside its socket (src/ctl.h's CTL_MENU_NAME),
 * read again at each press, as the player may change it while this runs.
 * HOME, where a handheld has a key of its own for it (the Brick Pro's),
 * does the same at its press (tools/zychord.h).
 *
 * And START+SELECT held ten seconds, for a handheld whose MENU key is not
 * there or does nothing: SELECT held is the MENU Button from then on
 * (tools/zychord.h's zyrescue, menu_select below). */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#include "../src/ctl.h"
#include "zychord.h"
/* The device's table: ZYHOME_INPUT_H its header, ZYHOME_INPUT its value */
#include ZYHOME_INPUT_H

static const dev_input g_input = ZYHOME_INPUT;

#define MAX_PADS          8
#define PORT_GRACE_MS     8000
#define LAUNCHER_GRACE_MS 6000
#define NLONGS(n)         (((n) + 8 * sizeof(long) - 1) / (8 * sizeof(long)))
#define HAS(b, c)         (((b)[(c) / (8 * sizeof(long))] >> ((c) % (8 * sizeof(long)))) & 1)

static long now_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
}

static void nap(unsigned ms)
{
	struct timespec ts = { ms / 1000, (long)(ms % 1000) * 1000000L };

	nanosleep(&ts, NULL);
}

/* The pids whose /proc comm is `name`, at most `n` */
static int pids_named(const char *name, int *out, int n)
{
	DIR *d = opendir("/proc");
	struct dirent *e;
	int k = 0;

	if (!d) return 0;
	while (k < n && (e = readdir(d))) {
		char p[64], comm[64] = "";
		FILE *f;

		if (e->d_name[0] < '1' || e->d_name[0] > '9') continue;
		snprintf(p, sizeof p, "/proc/%s/comm", e->d_name);
		if (!(f = fopen(p, "r"))) continue;
		if (fgets(comm, sizeof comm, f)) comm[strcspn(comm, "\n")] = 0;
		fclose(f);
		if (!strcmp(comm, name)) out[k++] = atoi(e->d_name);
	}
	closedir(d);
	return k;
}

static int signal_named(const char *name, int sig)
{
	int pids[8], n = pids_named(name, pids, 8);

	for (int i = 0; i < n; i++) kill(pids[i], sig);
	return n;
}

/* The pid whose command line has `arg` as one of its words, or -1 */
static int pid_with_arg(const char *arg)
{
	DIR *d = opendir("/proc");
	struct dirent *e;
	int found = -1;

	if (!d) return -1;
	while (found < 0 && (e = readdir(d))) {
		char p[64], cmd[CTL_PATH * 2];
		FILE *f;
		size_t n;

		if (e->d_name[0] < '1' || e->d_name[0] > '9' || atoi(e->d_name) == (int)getpid())
			continue;
		snprintf(p, sizeof p, "/proc/%s/cmdline", e->d_name);
		if (!(f = fopen(p, "r"))) continue;
		n = fread(cmd, 1, sizeof cmd - 1, f);
		fclose(f);
		cmd[n] = '\0';
		for (size_t i = 0; i < n; i += strlen(cmd + i) + 1)
			if (!strcmp(cmd + i, arg)) { found = atoi(e->d_name); break; }
	}
	closedir(d);
	return found;
}

static void go_home(void)
{
	int pid, script;
	long since, until;
	char path[CTL_PATH];
	FILE *f = fopen(CTL_HOME_FLAG, "w");

	if (f) fclose(f);
	fprintf(stderr, "zyhome: back to the home\n");

	if (ctl_port_read(ctl_dir(), &pid, &since, path, sizeof path) && kill(pid, 0) == 0) {
		script = pid_with_arg(path);
		fprintf(stderr, "zyhome: ending the port %s\n", path);
		if (script > 0) kill(pid, SIGUSR2);
		until = now_ms() + PORT_GRACE_MS;
		while (now_ms() < until && pid_with_arg(path) > 0) nap(200);
		if ((script = pid_with_arg(path)) > 0) {
			fprintf(stderr, "zyhome: the port did not end, killing its group\n");
			kill(-script, SIGKILL);
			kill(script, SIGKILL);
		}
		return;
	}

	if (!signal_named("zyperos.elf", SIGTERM)) {
		/* No launcher and no port: launch.sh is between the two, and starts
		 * the launcher on its own, which reads the mark */
		return;
	}
	until = now_ms() + LAUNCHER_GRACE_MS;
	while (now_ms() < until) {
		int p[1];

		if (!pids_named("zyperos.elf", p, 1)) return;
		nap(100);
	}
	fprintf(stderr, "zyhome: the launcher did not end, killing it and Diatom\n");
	signal_named("zyperos.elf", SIGKILL);
	signal_named("diatom", SIGKILL);
}

/* The MENU Button the launcher left (ctl_menu_read): its stand-in, IN_NONE
 * for MENU's own key alone or for none left */
static in_button menu_as(void)
{
	char w[16];

	if (!ctl_menu_read(ctl_dir(), w, sizeof w)) return IN_NONE;
	if (!strcmp(w, "r3")) return IN_R3;
	if (!strcmp(w, "l3")) return IN_L3;
	if (!strcmp(w, "select")) return IN_SELECT;
	return IN_NONE;
}

/* SELECT held is the MENU Button from here on: said to the launcher, which
 * keeps it, says so on screen and tells the game (CTL_MENU_SELECT). With no
 * launcher to hear it (a port runs, or it is stuck) it is left for the next
 * one, CTL_MENU_FLAG, and MENU+START has it at once. */
static void menu_select(void)
{
	struct sockaddr_un sa = { .sun_family = AF_UNIX };
	const struct timeval tv = { 2, 0 };
	char ans[64] = "";
	int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
	FILE *f;

	snprintf(sa.sun_path, sizeof sa.sun_path, "%s/%s", ctl_dir(), CTL_SOCK_NAME);
	if (fd >= 0) {
		setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
		if (connect(fd, (struct sockaddr *)&sa, sizeof sa) == 0 && write(fd, "menu-select\n", 12) == 12 &&
		    read(fd, ans, sizeof ans - 1) < 0)
			ans[0] = '\0';
		close(fd);
	}
	if (!strncmp(ans, "ok", 2)) {
		fprintf(stderr, "zyhome: START+SELECT held: SELECT held is MENU\n");
		return;
	}
	if (menu_as() == IN_SELECT) return;   /* and the next launcher has it already */
	fprintf(stderr, "zyhome: START+SELECT held: SELECT held is MENU, for the next launcher\n");
	if ((f = fopen(CTL_MENU_FLAG, "w"))) fclose(f);
	ctl_menu_write(ctl_dir(), "select");
}

int main(void)
{
	struct pollfd fds[MAX_PADS];
	int n = 0;
	DIR *d = opendir("/dev/input");
	struct dirent *e;
	zychord c;
	zyrescue r;
	int i;

	signal(SIGPIPE, SIG_IGN);
	while (d && (e = readdir(d)) && n < MAX_PADS) {
		char path[300];
		unsigned long keys[NLONGS(KEY_MAX)] = { 0 };
		bool ours = false;
		int fd;

		if (strncmp(e->d_name, "event", 5)) continue;
		snprintf(path, sizeof path, "/dev/input/%s", e->d_name);
		if ((fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC)) < 0) continue;
		ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys), keys);
		/* A node that sends the table's MENU, START or HOME */
		for (i = 0; i < g_input.n_keys && !ours; i++)
			ours = zychord_btn_of(&g_input, g_input.keys[i].code) != ZC_NONE &&
			       g_input.keys[i].code <= KEY_MAX && HAS(keys, g_input.keys[i].code);
		if (ours) {
			fds[n].fd = fd;
			fds[n++].events = POLLIN;
		} else {
			close(fd);
		}
	}
	if (d) closedir(d);
	if (!n) {
		fprintf(stderr, "zyhome: no pad with MENU, START or HOME\n");
		return 1;
	}

	zychord_init(&c);
	zyrescue_init(&r);
	in_button as = menu_as();

	for (;;) {
		struct input_event ev[32];
		int wait = zychord_wait(&c, now_ms());
		const int rescue = zyrescue_wait(&r, now_ms());

		if (rescue >= 0 && (wait < 0 || rescue < wait)) wait = rescue;
		if (poll(fds, n, wait) < 0 && errno != EINTR) return 1;
		for (i = 0; i < n; i++) {
			ssize_t got;

			if (!(fds[i].revents & POLLIN)) continue;
			while ((got = read(fds[i].fd, ev, sizeof ev)) > 0)
				for (size_t k = 0; k < (size_t)got / sizeof ev[0]; k++) {
					zychord_btn b;

					if (ev[k].type != EV_KEY || ev[k].value == 2) continue;
					zyrescue_key(&r, dev_button_of_code(&g_input, ev[k].code), ev[k].value != 0, now_ms());
					/* A press: the MENU Button as it is now; a change
					 * drops a SELECT hold under way */
					if (ev[k].value == 1) {
						const in_button now_as = menu_as();

						if (now_as != as) {
							as = now_as;
							c.sel_wait = c.sel_chorded = false;
							if (c.sel_menu) zychord_select(&c, false, now_ms());
						}
					}
					switch ((b = zychord_btn_of_as(&g_input, ev[k].code, as))) {
					case ZC_MENU:   zychord_key(&c, true, ev[k].value != 0, now_ms()); break;
					case ZC_START:  zychord_key(&c, false, ev[k].value != 0, now_ms()); break;
					case ZC_SELECT: zychord_select(&c, ev[k].value != 0, now_ms()); break;
					case ZC_OTHER:  if (ev[k].value) zychord_other(&c); break;
					case ZC_HOME:   zychord_home(&c, ev[k].value != 0); break;
					case ZC_NONE:   break;
					}
				}
		}
		if (zychord_due(&c, now_ms())) go_home();
		/* SELECT held already MENU too: the launcher says so, or a player
		 * who holds the two learns nothing */
		if (zyrescue_due(&r, now_ms())) menu_select();
	}
}
