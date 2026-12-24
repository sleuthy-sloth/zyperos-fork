/* SPDX-License-Identifier: GPL-3.0-only */
/* A game whose emulator stopped, recorded where it stopped (src/gamestall.h) */
#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "gamestall.h"

void gamestall_begin(gamestall *g)
{
	memset(g, 0, sizeof *g);
}

bool gamestall_step(gamestall *g, bool ok, unsigned long long ticks, unsigned now)
{
	if (!ok) {
		g->known = false;
		return false;
	}
	if (!g->known || ticks != g->ticks) {
		g->known = true;
		g->ticks = ticks;
		g->since = now;
		return false;
	}
	if (g->said || now - g->since < GAMESTALL_MS) return false;
	g->said = true;
	return true;
}

/* A small file whole into `buf`, ended; its length, -1 for none */
static int slurp(const char *path, char *buf, size_t n)
{
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	ssize_t got, all = 0;

	if (fd < 0) return -1;
	while (all < (ssize_t)n - 1 && (got = read(fd, buf + all, n - 1 - (size_t)all)) > 0) all += got;
	close(fd);
	buf[all] = '\0';
	return (int)all;
}

/* utime and stime, fields 14 and 15, counted past the name's last ")",
 * which may hold spaces and parentheses itself */
static bool stat_ticks(const char *stat, unsigned long long *ticks, char *state)
{
	const char *p = strrchr(stat, ')');
	unsigned long long ut, st;
	int field;

	if (!p) return false;
	p++;
	/* field 3, the state, is the first after the name */
	while (*p == ' ') p++;
	if (state) *state = *p;
	for (field = 3; field < 14 && *p; field++) {
		p = strchr(p, ' ');
		if (!p) return false;
		while (*p == ' ') p++;
	}
	if (sscanf(p, "%llu %llu", &ut, &st) != 2) return false;
	*ticks = ut + st;
	return true;
}

bool gamestall_ticks(const char *proc, int pid, unsigned long long *ticks)
{
	char path[256], buf[1024];

	if (pid <= 0) return false;
	snprintf(path, sizeof path, "%s/%d/stat", proc, pid);
	return slurp(path, buf, sizeof buf) > 0 && stat_ticks(buf, ticks, NULL);
}

/* One line out, as the log's own lines go */
static void put(int fd, const char *line)
{
	size_t n = strlen(line);

	if (write(fd, line, n) < 0) { /* nowhere else to say it */ }
}

void gamestall_record(const char *proc, int pid, int fd)
{
	char path[320], buf[4096], line[600], comm[64], wchan[96];
	DIR *d;
	struct dirent *e;
	unsigned long long ticks;
	int fs;

	snprintf(line, sizeof line,
	         "game: Diatom (pid %d) has used no CPU for %u s while its game runs: stuck. "
	         "Where each of its threads is, for the report:\n", pid, GAMESTALL_MS / 1000u);
	put(fd, line);
	snprintf(path, sizeof path, "%s/%d/task", proc, pid);
	if ((d = opendir(path))) {
		while ((e = readdir(d))) {
			char state = '?', *s, *nl;

			if (e->d_name[0] < '0' || e->d_name[0] > '9') continue;
			snprintf(path, sizeof path, "%s/%d/task/%s/comm", proc, pid, e->d_name);
			if (slurp(path, comm, sizeof comm) < 0) snprintf(comm, sizeof comm, "?");
			if ((nl = strchr(comm, '\n'))) *nl = '\0';
			snprintf(path, sizeof path, "%s/%d/task/%s/stat", proc, pid, e->d_name);
			if (slurp(path, buf, sizeof buf) > 0) stat_ticks(buf, &ticks, &state);
			snprintf(path, sizeof path, "%s/%d/task/%s/wchan", proc, pid, e->d_name);
			if (slurp(path, wchan, sizeof wchan) < 0) snprintf(wchan, sizeof wchan, "?");
			if ((nl = strchr(wchan, '\n'))) *nl = '\0';
			snprintf(line, sizeof line, "game:   thread %s (%s), state %c, waiting in %s\n", e->d_name, comm,
			         state, wchan[0] && strcmp(wchan, "0") ? wchan : "-");
			put(fd, line);
			snprintf(path, sizeof path, "%s/%d/task/%s/stack", proc, pid, e->d_name);
			if (slurp(path, buf, sizeof buf) > 0)
				for (s = strtok(buf, "\n"); s; s = strtok(NULL, "\n")) {
					snprintf(line, sizeof line, "game:     %s\n", s);
					put(fd, line);
				}
		}
		closedir(d);
	} else {
		put(fd, "game:   its threads could not be read\n");
	}
	put(fd, "game: the kernel's blocked tasks follow in its own lines (sysrq w), and this log is written "
	        "to the card\n");
	snprintf(path, sizeof path, "%s/sysrq-trigger", proc);
	if ((fs = open(path, O_WRONLY | O_APPEND | O_CLOEXEC)) >= 0) {
		if (write(fs, "w", 1) < 0) { /* the record above stands */ }
		close(fs);
	}
	fsync(fd);
}

bool gamestall_watch(gamestall *g, int pid, unsigned now)
{
	unsigned long long ticks = 0;
	bool ok;

	if (g->said || (g->looked && now - g->looked < GAMESTALL_LOOK)) return false;
	g->looked = now ? now : 1;
	ok = gamestall_ticks("/proc", pid, &ticks);
	if (!gamestall_step(g, ok, ticks, now)) return false;
	gamestall_record("/proc", pid, 2);
	return true;
}
