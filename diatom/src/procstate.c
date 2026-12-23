/* See procstate.h. */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "procfile.h"
#include "procstate.h"
#include "procstates.h"

/* The app answers in 5 to 180 ms (it plays its sound out); one that takes
 * this long is not going to */
#define LET_GO_MS 4000

/* The cgroup a game runs in is the system's that runs it now, never the
 * one it was saved in: a load leaves it where Diatom is */
#define NO_GROUPS "--manage-cgroups=ignore"

/* In the work folder beside CRIU's images: what the process's stdin, stdout
 * and stderr were, a line each, for the new ones to go in their places */
#define LINKS "links"

extern char **environ;

static void say(diatom_log_level lvl, const char *fmt, ...)
{
	char buf[512];
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(buf, sizeof buf, fmt, ap);
	va_end(ap);
	diatom_port_log(lvl, buf);
}

bool ps_active(const diatom_core *c)
{
	return c->proc_let_go && c->proc_go_on && c->proc_take_up && procstates_here();
}

bool ps_key(uint8_t key[SK_KEY])
{
	if (sk_key(getenv("DIATOM_STATE_KEY"), key)) return true;
	say(DIATOM_LOG_ERROR, "state: no key for this card's states (DIATOM_STATE_KEY)");
	return false;
}

/* The folder the app named is a game's own of its record stores,
 * ".../rms/<game>", and nothing else: files in it are deleted at a load, and
 * the game's part of the name is the jar's to choose */
static bool records_are(const char *dir)
{
	const char *game = strrchr(dir, '/');

	return game && game - dir >= 4 && !strncmp(game - 4, "/rms", 4) && game[1] &&
	       strcmp(game + 1, ".") && strcmp(game + 1, "..") && !strstr(dir, "/../");
}

bool ps_work(char *out, size_t n)
{
	const char *key = getenv("DIATOM_STATE_KEY");

	return key && key[0] && (size_t)snprintf(out, n, "%s.work", key) < n;
}

/* CRIU, run to its end: its exit code, or -1. Its own words go to `log` in
 * the work folder, and its errors on to Diatom's log when it fails. */
static int run_criu(char *const av[], const char *work, const char *log)
{
	posix_spawn_file_actions_t fa;
	char  path[2048], line[512];
	pid_t pid;
	int   st = -1, rc;
	FILE *f;

	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_addopen(&fa, 1, "/dev/null", O_WRONLY, 0);
	posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", O_WRONLY, 0);
	rc = posix_spawn(&pid, av[0], &fa, NULL, av, environ);
	posix_spawn_file_actions_destroy(&fa);
	if (rc) {
		say(DIATOM_LOG_ERROR, "state: %s: %s", av[0], strerror(rc));
		return -1;
	}
	while (waitpid(pid, &st, 0) < 0)
		if (errno != EINTR) return -1;
	rc = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
	if (rc) {
		snprintf(path, sizeof path, "%s/%s", work, log);
		if ((f = fopen(path, "re"))) {
			while (fgets(line, sizeof line, f)) {
				line[strcspn(line, "\n")] = '\0';
				if (strstr(line, "Error")) say(DIATOM_LOG_ERROR, "state: criu: %s", line);
			}
			fclose(f);
		}
	}
	return rc;
}

/* `from`'s files into `to`, or back, their names with `add` put before them
 * or `cut` taken off. A folder that is not there has none. */
static bool copy_files(const char *from, const char *cut, const char *to, const char *add, bool sync)
{
	struct dirent *e;
	struct stat st;
	bool ok = true;
	DIR *d = opendir(from);

	if (!d) return errno == ENOENT;
	while (ok && (e = readdir(d))) {
		char a[2048], b[2048];

		if (strncmp(e->d_name, cut, strlen(cut))) continue;
		if ((size_t)snprintf(a, sizeof a, "%s/%s", from, e->d_name) >= sizeof a ||
		    (size_t)snprintf(b, sizeof b, "%s/%s%s", to, add, e->d_name + strlen(cut)) >= sizeof b)
			ok = false;
		else if (!stat(a, &st) && S_ISREG(st.st_mode))
			ok = pf_copy(a, b, sync);
	}
	closedir(d);
	return ok;
}

static bool write_links(int pid, const char *work)
{
	char  path[2048], link[1024];
	FILE *f;
	int   i;
	bool  ok = true;

	snprintf(path, sizeof path, "%s/%s", work, LINKS);
	if (!(f = fopen(path, "we"))) return false;
	for (i = 0; i < 3; i++) {
		ssize_t n;

		snprintf(path, sizeof path, "/proc/%d/fd/%d", pid, i);
		n = readlink(path, link, sizeof link - 1);
		if (n <= 0) { ok = false; break; }
		link[n] = '\0';
		fprintf(f, "%s\n", link);
	}
	return fclose(f) == 0 && ok;
}

bool ps_take(diatom_core *c, const char *work)
{
	char records[1024], pid_s[16];
	int  pid = 0;
	bool ok = false;

	if (!pf_folder_new(work)) {
		say(DIATOM_LOG_ERROR, "state: no folder %s: %s", work, strerror(errno));
		return false;
	}
	if (!c->proc_let_go(LET_GO_MS, &pid, records, sizeof records)) {
		say(DIATOM_LOG_ERROR, "state: the game's process did not let go");
	} else if (records[0] && !records_are(records)) {
		say(DIATOM_LOG_ERROR, "state: %s is no folder of a game's records", records);
	} else if (write_links(pid, work)) {
		snprintf(pid_s, sizeof pid_s, "%d", pid);
		/* Left stopped, so the records are those of the moment in the images */
		ok = run_criu((char *[]){ (char *)procstates_criu(), "dump", "-t", pid_s, "-D", (char *)work,
		                          "-o", "dump.log", "--leave-stopped", NO_GROUPS, NULL }, work, "dump.log") == 0;
		if (ok && records[0] && !copy_files(records, "", work, PF_RECORD_PREFIX, false)) {
			say(DIATOM_LOG_ERROR, "state: the game's records could not be copied");
			ok = false;
		}
		kill(pid, SIGCONT);
	}
	c->proc_go_on();
	if (!ok) pf_folder_drop(work);
	return ok;
}

/* The records as `work` has them: every file of theirs in its place, and
 * none the state did not have. First the new ones whole beside the old, so
 * a card that is full stops it with the old ones there. */
#define NEW ".zynew"
static bool put_records(const char *work, const char *dir)
{
	char a[2048], b[2048];
	struct dirent *e;
	struct stat st;
	DIR *d;
	bool ok = true;

	if (!(d = opendir(work))) return false;
	while (ok && (e = readdir(d))) {
		if (strncmp(e->d_name, PF_RECORD_PREFIX, strlen(PF_RECORD_PREFIX))) continue;
		/* The app makes the folder with a game's first record */
		if (mkdir(dir, 0755) != 0 && errno != EEXIST) { ok = false; break; }
		snprintf(a, sizeof a, "%s/%s", work, e->d_name);
		snprintf(b, sizeof b, "%s/%s" NEW, dir, e->d_name + strlen(PF_RECORD_PREFIX));
		ok = pf_copy(a, b, true);
	}
	closedir(d);
	if (!(d = opendir(dir))) return ok;
	while ((e = readdir(d))) {
		size_t n = strlen(e->d_name), k = strlen(NEW);
		bool   fresh = n > k && !strcmp(e->d_name + n - k, NEW);

		snprintf(a, sizeof a, "%s/%s", dir, e->d_name);
		if (stat(a, &st) || !S_ISREG(st.st_mode)) continue;
		/* What the state has under this name, a new one's without its end:
		 * a new one it has not is from a load that was cut off */
		snprintf(b, sizeof b, "%s/%s%.*s", work, PF_RECORD_PREFIX, (int)(fresh ? n - k : n),
		         e->d_name);
		if (ok ? access(b, F_OK) != 0 : fresh) unlink(a);
	}
	closedir(d);
	if (!ok || !(d = opendir(work))) return ok;
	while ((e = readdir(d))) {
		if (strncmp(e->d_name, PF_RECORD_PREFIX, strlen(PF_RECORD_PREFIX))) continue;
		snprintf(a, sizeof a, "%s/%s" NEW, dir, e->d_name + strlen(PF_RECORD_PREFIX));
		snprintf(b, sizeof b, "%s/%s", dir, e->d_name + strlen(PF_RECORD_PREFIX));
		if (rename(a, b) != 0) ok = false;
	}
	closedir(d);
	return pf_dir_sync(dir) && ok;
}

/* CRIU makes the process again, on new pipes: its number here, 0 when it
 * could not, and this side's ends of them */
static int restore(const char *work, int *to_app, int *from_app)
{
	char  link[3][1024], arg[3][1100], path[2048];
	int   in[2] = { -1, -1 }, out[2] = { -1, -1 }, fds[3], err = -1, pid = 0, i;
	FILE *f;

	snprintf(path, sizeof path, "%s/%s", work, LINKS);
	if (!(f = fopen(path, "re"))) return 0;
	for (i = 0; i < 3; i++) {
		if (!fgets(link[i], sizeof link[i], f)) break;
		link[i][strcspn(link[i], "\n")] = '\0';
	}
	fclose(f);
	if (i < 3) return 0;
	if (pipe(in) || pipe(out) || (err = dup(2)) < 0) goto done;
	fds[0] = in[0];
	fds[1] = out[1];
	fds[2] = err;
	/* This side's ends are not the new process's */
	fcntl(in[1], F_SETFD, FD_CLOEXEC);
	fcntl(out[0], F_SETFD, FD_CLOEXEC);
	/* A pipe by its own name, a file by its path without the first "/" */
	for (i = 0; i < 3; i++)
		snprintf(arg[i], sizeof arg[i], "fd[%d]:%s", fds[i], link[i] + (link[i][0] == '/'));
	snprintf(path, sizeof path, "%s/pid", work);
	unlink(path);
	/* A sibling of CRIU's, so this process's child: the core waits on it */
	if (run_criu((char *[]){ (char *)procstates_criu(), "restore", "-D", (char *)work, "-o", "restore.log",
	                         "--restore-detached", "--restore-sibling", "--pidfile", path,
	                         "--inherit-fd", arg[0], "--inherit-fd", arg[1],
	                         "--inherit-fd", arg[2], NO_GROUPS, NULL }, work, "restore.log") == 0 &&
	    (f = fopen(path, "re"))) {
		if (fscanf(f, "%d", &pid) != 1) pid = 0;
		fclose(f);
	}
done:
	if (in[0] >= 0) close(in[0]);
	if (out[1] >= 0) close(out[1]);
	if (err >= 0) close(err);
	if (pid) {
		*to_app = in[1];
		*from_app = out[0];
	} else {
		if (in[1] >= 0) close(in[1]);
		if (out[0] >= 0) close(out[0]);
	}
	return pid;
}

bool ps_put(diatom_core *c, const char *work)
{
	char records[1024];
	int  old = 0, pid, to_app = -1, from_app = -1;
	bool ok = false;

	/* The one that runs lets go too: of the sound device, for the new one,
	 * and of its records, which it must not write any more */
	if (!c->proc_let_go(LET_GO_MS, &old, records, sizeof records)) {
		say(DIATOM_LOG_ERROR, "state: the game's process did not let go");
		c->proc_go_on();
		return false;
	}
	if (records[0] && !records_are(records)) {
		say(DIATOM_LOG_ERROR, "state: %s is no folder of a game's records", records);
		c->proc_go_on();
		return false;
	}
	kill(old, SIGSTOP);
	if ((pid = restore(work, &to_app, &from_app))) {
		if (!records[0] || put_records(work, records)) {
			c->proc_take_up(pid, to_app, from_app);
			ok = true;
		} else {
			say(DIATOM_LOG_ERROR, "state: the game's records could not be put back");
			kill(pid, SIGKILL);
			waitpid(pid, NULL, 0);
			close(to_app);
			close(from_app);
		}
	}
	if (!ok) {
		kill(old, SIGCONT);
		c->proc_go_on();
	}
	return ok;
}
