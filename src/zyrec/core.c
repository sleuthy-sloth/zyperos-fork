/* SPDX-License-Identifier: GPL-3.0-only */
/* See core.h. */
#include "core.h"

int core_pick(const int *load, int n, int at)
{
	int best = 0;

	if (n < 1) return -1;
	for (int i = 1; i < n; i++)
		if (load[i] < load[best]) best = i;
	return at >= 0 && at < n && load[best] + CORE_BETTER > load[at] ? at : best;
}

#ifdef __linux__
#include <sched.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define LOOK_MS 2000

/* What each core did and had, in ticks; how many cores there are */
static int look(long long *busy, long long *all)
{
	FILE *f = fopen("/proc/stat", "r");
	char line[256];
	int n = 0;

	if (!f) return 0;
	while (fgets(line, sizeof line, f)) {
		long long v[8] = { 0 };
		int i;

		if (sscanf(line, "cpu%d %lld %lld %lld %lld %lld %lld %lld %lld", &i, v, v + 1, v + 2, v + 3, v + 4, v + 5, v + 6, v + 7) < 5) continue;
		/* In their order; one that is off has no line */
		if (i != n) break;
		all[n] = 0;
		for (int k = 0; k < 8; k++) all[n] += v[k];
		busy[n] = all[n] - v[3] - v[4];
		if (++n == CORE_MOST) break;
	}
	fclose(f);
	return n;
}

static long long own(void)
{
	struct timespec t;

	clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t);
	return (t.tv_sec * 1000ll + t.tv_nsec / 1000000) * sysconf(_SC_CLK_TCK) / 1000;
}

void core_turn(long ms)
{
	static long long was_busy[CORE_MOST], was_all[CORE_MOST], was_own;
	static int at = -1, had;
	static long next;
	long long busy[CORE_MOST], all[CORE_MOST];
	int load[CORE_MOST], n, to;
	const long long mine = own();
	cpu_set_t set;

	if (had && ms < next) return;
	next = ms + (had ? LOOK_MS : LOOK_MS / 4);       /* the first look is only what to count from */
	n = look(busy, all);
	if (n > 1 && n == had) {
		for (int i = 0; i < n; i++) {
			const long long t = all[i] - was_all[i], b = busy[i] - was_busy[i] - (i == at ? mine - was_own : 0);

			load[i] = t <= 0 || b <= 0 ? 0 : b >= t ? 100 : (int)(b * 100 / t);
		}
		if ((to = core_pick(load, n, at)) != at) {
			CPU_ZERO(&set);
			CPU_SET(to, &set);
			if (sched_setaffinity(0, sizeof set, &set) == 0) {
				fprintf(stderr, "zyrec: on core %d (others took %d%% of it)\n", to, load[to]);
				at = to;
			}
		}
	}
	had = n;
	was_own = mine;
	memcpy(was_busy, busy, sizeof was_busy);
	memcpy(was_all, all, sizeof was_all);
}
#else
void core_turn(long ms) { (void)ms; }
#endif
