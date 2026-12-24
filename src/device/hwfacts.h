/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_HWFACTS_H
#define ZYPEROS_HWFACTS_H

/* What every device's plat_hw_facts (src/device/<id>_hw.c) reads the same
 * way on Linux: the input devices, the Wi-Fi chip's driver, the start's
 * marks, the kernel's log. Static, as each device file includes it once. */

#include "../hwreport.h"
#include "profile.h"     /* plat_profile: the handheld worn */

#include <stdio.h>
#include <string.h>
#ifdef __linux__
#include <unistd.h>
#endif

/* A small file's text into out, "" without it */
/* `src` into `dst` of `n` bytes, cut to fit: a report's line is as long as
 * its field (no format, so nothing for a compiler to warn of) */
static inline void hwf_copy(char *dst, size_t n, const char *src)
{
	size_t k = strlen(src);

	if (!n) return;
	if (k >= n) k = n - 1;
	memcpy(dst, src, k);
	dst[k] = 0;
}

static inline void hwf_text(const char *path, char *out, size_t n)
{
	FILE *f = fopen(path, "r");
	size_t got = 0;

	if (f) {
		got = fread(out, 1, n - 1, f);
		fclose(f);
	}
	out[got] = 0;
}

static inline void hwf_common(hw_facts *f)
{
	snprintf(f->gpu_user, sizeof f->gpu_user, "%s", hw_gl());
	hw_memory_text(f->memory, sizeof f->memory);
	hw_memory_rate_text(f->memory_rate, sizeof f->memory_rate);
#ifdef __linux__
	{
		static char devices[16384];
		char link[256];
		ssize_t n;

		hwf_text("/proc/bus/input/devices", devices, sizeof devices);
		f->n_inputs = hw_inputs_from(devices, f->inputs, HW_INPUTS);
		n = readlink("/sys/class/net/wlan0/device/driver", link, sizeof link - 1);
		if (n > 0) {
			link[n] = 0;
			hwf_copy(f->wifi, sizeof f->wifi, strrchr(link, '/') ? strrchr(link, '/') + 1 : link);
		}
		hwf_text("/tmp/boot-times", f->boot_times, sizeof f->boot_times);
	}
#endif
}

/* "built-in, WxH" for a panel of the handheld's own, its size the worn
 * profile's panel as it scans (src/device/profile.h), " turned" where the
 * launcher turns it, and `more` after a colon when given: a handheld another
 * image carries (the R36S Plus on the R36S's) names its own panel, not its
 * image's */
static inline void hwf_builtin_panel(hw_facts *f, const char *more)
{
	const device_profile *p = plat_profile();

	snprintf(f->panel, sizeof f->panel, "built-in, %dx%d%s%s%.70s", p ? p->screen.panel_w : 0,
	         p ? p->screen.panel_h : 0, p && p->screen.turn ? " turned" : "", more ? ": " : "",
	         more ? more : "");
}

/* The kernel's log as it is now, into out */
static inline void hwf_klog(char *out, size_t n)
{
	hw_klog_text(out, n);
}

#endif
