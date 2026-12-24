/* The GPU's working time from fdinfo. See gpubusy.h. */
#include "gpubusy.h"

#include <dirent.h>
#include <fcntl.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CLIENTS 32
#define ENGINES 8

static char g_switch[PATH_MAX];   /* the profiling file this turned on, or "" */
static char g_was;
static double g_last = -1.0;

/* DIATOM_TEST_ROOT: a folder with a proc/ and a sys/ of a check's own
 * (test/gpubusy_test.c, test/framerate.py) */
static const char *root(void)
{
	const char *e = getenv("DIATOM_TEST_ROOT");

	return e ? e : "";
}

static char read_one(const char *path)
{
	char c = 0;
	int fd = open(path, O_RDONLY | O_CLOEXEC);

	if (fd < 0) return 0;
	if (read(fd, &c, 1) != 1) c = 0;
	close(fd);
	return c;
}

static bool write_one(const char *path, char c)
{
	int fd = open(path, O_WRONLY | O_CLOEXEC);
	bool ok;

	if (fd < 0) return false;
	ok = write(fd, &c, 1) == 1;
	close(fd);
	return ok;
}

void gpubusy_begin(void)
{
	char dir[PATH_MAX], path[PATH_MAX];
	struct dirent *e;
	DIR *d;

	gpubusy_end();
	snprintf(dir, sizeof dir, "%s/sys/class/drm", root());
	d = opendir(dir);
	while (d && !g_switch[0] && (e = readdir(d))) {
		if (strncmp(e->d_name, "renderD", 7)) continue;
		if (snprintf(path, sizeof path, "%s/%s/device/profiling", dir, e->d_name) >= (int)sizeof path)
			continue;
		g_was = read_one(path);
		if (g_was == '0' && write_one(path, '1')) memcpy(g_switch, path, sizeof path);
	}
	if (d) closedir(d);
}

void gpubusy_end(void)
{
	if (g_switch[0]) write_one(g_switch, g_was);
	g_switch[0] = '\0';
	g_last = -1.0;
}

struct sums {
	unsigned long long seen[CLIENTS];
	int  clients, engines;
	char name[ENGINES][32];
	double ns[ENGINES];
};

/* One open file of the GPU's: its engines' time added, unless its client was
 * counted already (two files of one client show the same numbers) */
static void add(struct sums *s, const char *path)
{
	char line[256], name[32];
	unsigned long long client = 0, v;
	bool counted = false;
	FILE *f = fopen(path, "re");
	int i;

	if (!f) return;
	while (!counted && fgets(line, sizeof line, f)) {
		if (sscanf(line, "drm-client-id: %llu", &client) == 1) {
			for (i = 0; i < s->clients; i++) counted |= s->seen[i] == client;
			if (!counted && s->clients < CLIENTS) s->seen[s->clients++] = client;
		} else if (sscanf(line, "drm-engine-%31[^:]: %llu ns", name, &v) == 2) {
			if (!strncmp(name, "capacity-", 9)) continue;
			for (i = 0; i < s->engines && strcmp(s->name[i], name); i++) ;
			if (i == ENGINES) continue;
			if (i == s->engines) {
				snprintf(s->name[i], sizeof s->name[i], "%s", name);
				s->ns[s->engines++] = 0.0;
			}
			s->ns[i] += (double)v;
		}
	}
	fclose(f);
}

double gpubusy_take(void)
{
	struct sums s = { .clients = 0 };
	char dir[PATH_MAX], path[PATH_MAX], to[64];
	double most = 0.0, was = g_last;
	struct dirent *e;
	DIR *d;
	int i;

	snprintf(dir, sizeof dir, "%s/proc/self/fd", root());
	d = opendir(dir);
	while (d && (e = readdir(d))) {
		ssize_t n;

		if (snprintf(path, sizeof path, "%s/%s", dir, e->d_name) >= (int)sizeof path) continue;
		n = readlink(path, to, sizeof to - 1);
		if (n <= 0) continue;
		to[n] = '\0';
		if (strncmp(to, "/dev/dri/", 9)) continue;
		if (snprintf(path, sizeof path, "%s/proc/self/fdinfo/%s", root(), e->d_name) < (int)sizeof path)
			add(&s, path);
	}
	if (d) closedir(d);
	for (i = 0; i < s.engines; i++) if (s.ns[i] > most) most = s.ns[i];
	/* A count that stands at nothing is a kernel that does not count */
	g_last = most > 0.0 ? most / 1000.0 : -1.0;
	return was < 0.0 || g_last < was ? -1.0 : g_last - was;
}
