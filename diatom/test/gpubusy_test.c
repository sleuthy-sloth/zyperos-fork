/* The GPU's time from a /proc and a /sys made here: src/gpubusy.h. */
#include "gpubusy.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static const char *dir;   /* argv[1], made here and left for the next run */
static int fails;

static void check(const char *name, int ok)
{
	printf("  %s %s\n", ok ? "ok  " : "FAIL", name);
	fails += !ok;
}

static const char *at(const char *path)
{
	static char p[512];

	snprintf(p, sizeof p, "%s/%s", dir, path);
	return p;
}

static void put(const char *path, const char *text)
{
	FILE *f = fopen(at(path), "w");

	if (f) { fputs(text, f); fclose(f); }
}

/* An open file of the GPU's, `ms` of fragment work and `vms` of vertex work */
static void client(int fd, int id, int ms, int vms)
{
	char path[64], text[512];

	snprintf(path, sizeof path, "proc/self/fdinfo/%d", fd);
	snprintf(text, sizeof text, "pos:\t0\ndrm-driver:\tpanfrost\ndrm-client-id:\t%d\n"
	         "drm-engine-fragment:\t%d000000 ns\ndrm-cycles-fragment:\t9\n"
	         "drm-engine-vertex-tiler:\t%d000000 ns\n", id, ms, vms);
	put(path, text);
}

static void link_fd(int fd, const char *to)
{
	char path[64];

	snprintf(path, sizeof path, "proc/self/fd/%d", fd);
	(void)!symlink(to, at(path));
}

static char switch_is(void)
{
	FILE *f = fopen(at("sys/class/drm/renderD128/device/profiling"), "r");
	int c = f ? fgetc(f) : 0;

	if (f) fclose(f);
	return (char)c;
}

int main(int argc, char **argv)
{
	static const char *const dirs[] = { "proc", "proc/self", "proc/self/fd", "proc/self/fdinfo",
		"sys", "sys/class", "sys/class/drm", "sys/class/drm/renderD128",
		"sys/class/drm/renderD128/device" };

	if (argc < 2) return 1;
	dir = argv[1];
	mkdir(dir, 0755);
	setenv("DIATOM_TEST_ROOT", at("none"), 1);
	check("no GPU here: not known", gpubusy_take() < 0 && gpubusy_take() < 0);
	setenv("DIATOM_TEST_ROOT", dir, 1);
	for (size_t i = 0; i < sizeof dirs / sizeof *dirs; i++) mkdir(at(dirs[i]), 0755);
	put("sys/class/drm/renderD128/device/profiling", "0\n");
	link_fd(3, "/dev/null");
	link_fd(5, "/dev/dri/renderD128");
	link_fd(6, "/dev/dri/renderD128");
	link_fd(7, "/dev/dri/card0");
	client(3, 90, 700, 0);     /* no file of the GPU's: not counted */
	client(5, 1, 0, 0);
	client(6, 1, 0, 0);
	client(7, 2, 0, 0);
	gpubusy_begin();
	check("the count is turned on", switch_is() == '1');
	check("a count that stands at nothing: not known", gpubusy_take() < 0 && gpubusy_take() < 0);
	client(5, 1, 100, 10); client(6, 1, 100, 10); client(7, 2, 20, 5);
	check("the first count: not known", gpubusy_take() < 0);
	client(5, 1, 400, 30); client(6, 1, 400, 30); client(7, 2, 25, 9);
	{
		const double us = gpubusy_take();

		check("the busiest engine, over the clients, one of two files", us > 304999 && us < 305001);
	}
	check("no work since: nothing", gpubusy_take() == 0.0);
	client(7, 2, 0, 0);
	check("a client gone: not known", gpubusy_take() < 0);
	gpubusy_end();
	check("the switch is put back", switch_is() == '0');
	put("sys/class/drm/renderD128/device/profiling", "1\n");
	gpubusy_begin();
	gpubusy_end();
	check("a switch that was on stays on", switch_is() == '1');
	printf(fails ? "gpubusy: %d failed\n" : "ok: the GPU's time, from the kernel's count\n", fails);
	return fails != 0;
}
