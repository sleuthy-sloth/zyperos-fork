/* SPDX-License-Identifier: GPL-3.0-only */
/* The log pack's hardware report: see hwreport.h. */
#include "hwreport.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __linux__
#include <dirent.h>
#include <sys/klog.h>
#endif

/* `s` into out, "-" when it is empty */
static const char *or_dash(const char *s)
{
	return s && *s ? s : "-";
}

size_t hwreport_build(const hw_facts *f, char *out, size_t n)
{
	size_t at = 0;
	int i;

#define PUT(...) do { \
		int k_ = snprintf(out + at, n - at, __VA_ARGS__); \
		if (k_ > 0) at += (size_t)k_ < n - at ? (size_t)k_ : n - at - 1; \
	} while (0)
	if (!n) return 0;
	out[0] = 0;
	PUT("Hardware:\n");
	PUT("  Panel: %s\n", or_dash(f->panel));
	PUT("  Inputs: ");
	for (i = 0; i < f->n_inputs; i++) PUT("%s%s", i ? ", " : "", f->inputs[i]);
	PUT("%s\n", f->n_inputs ? "" : "-");
	PUT("  GPU driver: %s\n", or_dash(f->gpu_kernel));
	PUT("  Graphics: %s\n", or_dash(f->gpu_user));
	PUT("  Wi-Fi: %s\n", or_dash(f->wifi));
	if (f->memory[0]) PUT("  Memory: %s\n", f->memory);
	if (f->memory_rate[0]) PUT("  Memory rate: %s\n", f->memory_rate);
	if (f->closed_total >= 0)
		PUT("  Closed files: %d of %d\n", f->closed_present, f->closed_total);
	if (f->leds[0]) PUT("  LEDs: %s\n", f->leds);
	if (f->motor_rail[0]) PUT("  Motor rail: %s\n", f->motor_rail);
#ifdef ZYPEROS_KIT_BUILD
	if (f->led_facts[0]) {
		const char *p = f->led_facts;

		/* A test kit's: the lights' facts, a line each, under the LEDs */
		PUT("  LED facts:\n");
		while (*p) {
			size_t len = strcspn(p, "\n");

			if (len) PUT("    %.*s\n", (int)len, p);
			p += len;
			if (*p == '\n') p++;
		}
	}
	if (f->pmic_regs[0]) {
		const char *p = f->pmic_regs;

		/* A test kit's (src/kit.h): eight registers a line, as the regmap
		 * gives them */
		PUT("  PMIC registers:");
		for (int k = 0; *p; k++) {
			size_t len = strcspn(p, "\n");

			if (len) PUT("%s%.*s", k % 8 ? "  " : "\n    ", (int)len, p);
			else k--;
			p += len;
			if (*p == '\n') p++;
		}
		PUT("\n");
	}
#endif
	PUT("Boot times:\n");
	if (f->boot_times[0]) {
		const char *p = f->boot_times;

		while (*p) {
			size_t len = strcspn(p, "\n");

			if (len) PUT("  %.*s\n", (int)len, p);
			p += len;
			if (*p == '\n') p++;
		}
	} else {
		PUT("  -\n");
	}
#undef PUT
	return at;
}

/* kB as MB, rounded */
static long long kb_mb(long long kb)
{
	return (kb + 512) / 1024;
}

/* The number after `key` at the start of a line of `text`, -1 without one */
static long long field_after(const char *text, const char *key)
{
	const char *p = text;
	size_t k = strlen(key);
	long long v;

	while (p && *p) {
		if (!strncmp(p, key, k) && sscanf(p + k, "%lld", &v) == 1) return v;
		p = strchr(p, '\n');
		if (p) p++;
	}
	return -1;
}

void hw_memory_from(const char *meminfo, const char *swaps, const char *zcomp,
                    const char *zmm, char *out, size_t n)
{
	long long total = field_after(meminfo ? meminfo : "", "MemTotal:");
	long long avail = field_after(meminfo ? meminfo : "", "MemAvailable:");
	long long size, used, ram = -1, mm[3];
	const char *p = swaps ? swaps : "", *b, *e;
	char name[128], type[32], comp[32] = "";
	size_t at = 0;
	int prio, any = 0;

#define PUT(...) do { \
		int k_ = snprintf(out + at, n - at, __VA_ARGS__); \
		if (k_ > 0) at += (size_t)k_ < n - at ? (size_t)k_ : n - at - 1; \
	} while (0)
	if (!n) return;
	out[0] = 0;
	if (total < 0) return;
	/* zram0's compressor, the one in brackets, and its pages' RAM */
	if (zcomp && (b = strchr(zcomp, '[')) && (e = strchr(b, ']')) && e - b - 1 < (int)sizeof comp)
		snprintf(comp, sizeof comp, "%.*s", (int)(e - b - 1), b + 1);
	if (zmm && sscanf(zmm, "%lld %lld %lld", &mm[0], &mm[1], &mm[2]) == 3) ram = mm[2];
	PUT("%lld MB", kb_mb(total));
	if (avail >= 0) PUT(", %lld MB available", kb_mb(avail));
	/* /proc/swaps: a line of names, then a swap a line */
	if ((p = strchr(p, '\n'))) p++;
	while (p && *p) {
		if (sscanf(p, "%127s %31s %lld %lld %d", name, type, &size, &used, &prio) == 5) {
			PUT("; swap %s %lld MB, %lld MB used", name, kb_mb(size), kb_mb(used));
			if (!strcmp(name, "/dev/zram0") && (ram >= 0 || comp[0])) {
				PUT(" (");
				if (ram >= 0) PUT("%lld MB in RAM%s", (ram + (1 << 19)) >> 20, comp[0] ? ", " : "");
				if (comp[0]) PUT("%s", comp);
				PUT(")");
			}
			PUT(", priority %d", prio);
			any = 1;
		}
		if ((p = strchr(p, '\n'))) p++;
	}
	if (!any) PUT("; no swap");
#undef PUT
}

#ifdef __linux__
/* A small file's text into out, "" without it */
static void text_of(const char *path, char *out, size_t n)
{
	FILE *f = fopen(path, "r");
	size_t got = 0;

	if (f) {
		got = fread(out, 1, n - 1, f);
		fclose(f);
	}
	out[got] = 0;
}
#endif

void hw_memory_text(char *out, size_t n)
{
	if (!n) return;
	out[0] = 0;
#ifdef __linux__
	{
		char meminfo[4096], swaps[2048], zcomp[256], zmm[256];

		text_of("/proc/meminfo", meminfo, sizeof meminfo);
		text_of("/proc/swaps", swaps, sizeof swaps);
		text_of("/sys/block/zram0/comp_algorithm", zcomp, sizeof zcomp);
		text_of("/sys/block/zram0/mm_stat", zmm, sizeof zmm);
		hw_memory_from(meminfo, swaps, zcomp, zmm, out, n);
	}
#endif
}

void hw_memory_rate_from(const char *cur, const char *steps, const char *governor,
                         char *out, size_t n)
{
	long long now = cur ? strtoll(cur, NULL, 10) : 0, top = 0, hz;
	const char *p = steps ? steps : "";
	char *end, list[64] = "";
	size_t at = 0;

	if (!n) return;
	out[0] = 0;
	if (now <= 0) {
		snprintf(out, n, "as the loader set it, no driver moves it");
		return;
	}
	for (; (hz = strtoll(p, &end, 10)) > 0 && end != p; p = end) {
		int k = snprintf(list + at, sizeof list - at, " %lld", (hz + 500000) / 1000000);

		if (k > 0 && (size_t)k < sizeof list - at) at += (size_t)k;
		if (hz > top) top = hz;
	}
	at = (size_t)snprintf(out, n, "%lld MHz", (now + 500000) / 1000000);
	if (at < n && top && now / 1000000 < top / 1000000)
		at += (size_t)snprintf(out + at, n - at, ", NOT at its top step, %lld MHz",
		                       (top + 500000) / 1000000);
	if (at < n && list[0])
		snprintf(out + at, n - at, " (steps%s, %.*s)", list,
		         governor && *governor ? (int)strcspn(governor, "\n") : 1,
		         governor && *governor ? governor : "-");
}

void hw_memory_rate_text(char *out, size_t n)
{
	if (!n) return;
	out[0] = 0;
#ifdef __linux__
	{
		char path[320], cur[32] = "", steps[256] = "", governor[32] = "";
		DIR *d = opendir("/sys/class/devfreq");
		struct dirent *e;

		while (d && (e = readdir(d)))
			if (strstr(e->d_name, "dmc") || strstr(e->d_name, "mbus")) {
				snprintf(path, sizeof path, "/sys/class/devfreq/%s/cur_freq", e->d_name);
				text_of(path, cur, sizeof cur);
				snprintf(path, sizeof path, "/sys/class/devfreq/%s/available_frequencies", e->d_name);
				text_of(path, steps, sizeof steps);
				snprintf(path, sizeof path, "/sys/class/devfreq/%s/governor", e->d_name);
				text_of(path, governor, sizeof governor);
				break;
			}
		if (d) closedir(d);
		hw_memory_rate_from(cur, steps, governor, out, n);
	}
#endif
}

int hw_inputs_from(const char *devices, char (*out)[64], int max)
{
	const char *p = devices;
	int n = 0;

	/* A device's name: N: Name="brick-pad" */
	while (p && n < max && (p = strstr(p, "N: Name=\""))) {
		const char *s = p + 9, *e = strchr(s, '"');

		if (!e) break;
		snprintf(out[n++], 64, "%.*s", (int)(e - s), s);
		p = e;
	}
	return n;
}

bool hw_klog_line(const char *klog, const char *needle, char *out, size_t n)
{
	const char *p = klog, *last = NULL;

	while (p && (p = strstr(p, needle))) {
		last = p;
		p += strlen(needle);
	}
	if (!last || !n) return false;
	snprintf(out, n, "%.*s", (int)strcspn(last, "\n"), last);
	return true;
}

void hw_klog_text(char *out, size_t n)
{
	if (!n) return;
	out[0] = 0;
#ifdef __linux__
	{
		int got = klogctl(3 /* SYSLOG_ACTION_READ_ALL */, out, (int)n - 1);

		out[got > 0 ? got : 0] = 0;
	}
#endif
}
