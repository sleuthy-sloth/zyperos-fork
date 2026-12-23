/* SPDX-License-Identifier: GPL-3.0-only */
/* A game whose emulator stopped, recorded where it stopped (src/gamestall.h),
 * on this computer, against a /proc of its own:
 *
 *   - the watch: CPU time that moves is a game that runs; unchanged for
 *     GAMESTALL_MS is a stop, said once, at that look and no other; an
 *     unreadable look starts it again; a new wait starts it again;
 *   - the CPU time read past a name with spaces and parentheses in it,
 *     utime and stime added;
 *   - the record: each thread, its state, where it waits and its kernel
 *     stack, then "w" into sysrq-trigger, the file it went to written out.
 *
 *   build-native/gamestall-check */
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../src/gamestall.h"

static int failures, checks;

#define CHECK(c, ...) do { \
	checks++; \
	if (!(c)) { \
		failures++; \
		fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
		fprintf(stderr, __VA_ARGS__); \
		fputc('\n', stderr); \
	} \
} while (0)

static char root[256];

static void put(const char *rel, const char *text)
{
	char path[512];
	FILE *f;

	snprintf(path, sizeof path, "%s/%s", root, rel);
	f = fopen(path, "w");
	if (!f) return;
	fputs(text, f);
	fclose(f);
}

static void dir(const char *rel)
{
	char path[512];

	snprintf(path, sizeof path, "%s/%s", root, rel);
	mkdir(path, 0755);
}

/* A thread's stat: its name, its state and its CPU time where the kernel
 * puts them (fields 2, 3, 14 and 15) */
static void task(int pid, int tid, const char *comm, char state, unsigned ut, unsigned st,
                 const char *wchan, const char *stack)
{
	char rel[128], text[512];

	snprintf(rel, sizeof rel, "%d/task/%d", pid, tid);
	dir(rel);
	snprintf(text, sizeof text, "%d (%s) %c 1 1 1 0 -1 4194560 100 0 0 0 %u %u 0 0 20 0 3 0\n", tid, comm, state,
	         ut, st);
	snprintf(rel, sizeof rel, "%d/task/%d/stat", pid, tid);
	put(rel, text);
	snprintf(rel, sizeof rel, "%d/task/%d/comm", pid, tid);
	snprintf(text, sizeof text, "%s\n", comm);
	put(rel, text);
	snprintf(rel, sizeof rel, "%d/task/%d/wchan", pid, tid);
	put(rel, wchan);
	snprintf(rel, sizeof rel, "%d/task/%d/stack", pid, tid);
	put(rel, stack);
}

int main(void)
{
	gamestall g;
	unsigned long long ticks = 0;
	unsigned t;
	int said, fd;
	char log[512], text[8192];
	FILE *f;
	size_t n;

	/* The watch */
	gamestall_begin(&g);
	CHECK(!gamestall_step(&g, true, 100, 1000), "the first look knows nothing yet");
	for (t = 2000, said = 0; t <= 30000; t += 1000) said += gamestall_step(&g, true, 100 + t, t);
	CHECK(!said, "a game whose CPU time moves every second: never said");
	for (said = 0, t = 31000; t <= 41000; t += 1000) said += gamestall_step(&g, true, 30100, t);
	CHECK(said == 1 && g.said, "unchanged from 30 s: said once, at 40 s");
	gamestall_begin(&g);
	CHECK(!gamestall_step(&g, true, 5, 0) && !gamestall_step(&g, true, 5, GAMESTALL_MS - 1),
	      "unchanged a moment short of the time: not yet");
	CHECK(gamestall_step(&g, true, 5, GAMESTALL_MS), "...and at it: said");
	CHECK(!gamestall_step(&g, true, 5, GAMESTALL_MS * 3), "and never again in that wait");
	gamestall_begin(&g);
	gamestall_step(&g, true, 7, 0);
	CHECK(!gamestall_step(&g, false, 0, 5000), "an unreadable look: nothing said");
	CHECK(!gamestall_step(&g, true, 7, GAMESTALL_MS), "...and the count starts again from the next read");
	CHECK(gamestall_step(&g, true, 7, GAMESTALL_MS * 2), "...which then counts on");
	gamestall_begin(&g);
	CHECK(!gamestall_step(&g, true, 9, 4000000000u) &&
	      gamestall_step(&g, true, 9, 4000000000u + GAMESTALL_MS),
	      "the clock's value high, its sums past it");

	/* /proc of its own */
	snprintf(root, sizeof root, "/tmp/zyperos-gamestall-check-XXXXXX");
	if (!mkdtemp(root)) return 2;
	dir("42");
	dir("42/task");
	put("42/stat", "42 (diatom (main) x) S 1 42 42 0 -1 4194560 2000 0 0 0 1234 567 0 0 20 0 3 0 100\n");
	CHECK(gamestall_ticks(root, 42, &ticks) && ticks == 1801, "utime and stime past the name, got %llu", ticks);
	CHECK(!gamestall_ticks(root, 43, &ticks), "no such process: not read");
	CHECK(!gamestall_ticks(root, 0, &ticks), "no pid: not read");

	task(42, 42, "diatom", 'D', 1000, 200, "pvr_fence_wait",
	     "[<0>] __switch_to+0x9c/0xd8\n[<0>] pvr_fence_wait+0x80/0x110 [pvrsrvkm]\n");
	task(42, 44, "audio", 'S', 50, 10, "0", "[<0>] snd_pcm_lib_write1+0x2f0/0x3a8\n");
	put("sysrq-trigger", "");
	snprintf(log, sizeof log, "%s/zyperos.log", root);
	fd = open(log, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	gamestall_record(root, 42, fd);
	close(fd);
	f = fopen(log, "r");
	n = f ? fread(text, 1, sizeof text - 1, f) : 0;
	if (f) fclose(f);
	text[n] = '\0';
	CHECK(strstr(text, "game: Diatom (pid 42) has used no CPU for 10 s while its game runs"),
	      "the record says what it is: %s", text);
	CHECK(strstr(text, "thread 42 (diatom), state D, waiting in pvr_fence_wait"),
	      "the main thread, its state and where it waits");
	CHECK(strstr(text, "game:     [<0>] pvr_fence_wait+0x80/0x110 [pvrsrvkm]"), "its kernel stack, line by line");
	CHECK(strstr(text, "thread 44 (audio), state S, waiting in -"), "a thread with no wchan: a dash");
	CHECK(strstr(text, "snd_pcm_lib_write1"), "every thread's stack");
	snprintf(log, sizeof log, "%s/sysrq-trigger", root);
	f = fopen(log, "r");
	n = f ? fread(text, 1, sizeof text - 1, f) : 0;
	if (f) fclose(f);
	text[n] = '\0';
	CHECK(!strcmp(text, "w"), "sysrq w for the kernel's blocked tasks, got \"%s\"", text);

	{
		char cmd[300];

		snprintf(cmd, sizeof cmd, "rm -rf '%s'", root);
		if (system(cmd)) { }
	}
	if (failures) {
		fprintf(stderr, "gamestall-check: %d of %d failed\n", failures, checks);
		return 1;
	}
	printf("gamestall-check: %d checks passed\n", checks);
	return 0;
}
