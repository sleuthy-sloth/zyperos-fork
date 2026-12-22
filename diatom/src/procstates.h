/* SPDX-License-Identifier: GPL-3.0-only OR MPL-2.0 */
/* Vendored from ZyperOS src/procstates.h, which is where it is changed: the
 * launcher shows the rows for a Java game's states where Diatom can take
 * them. Copy it back here whole; tools/check-copies.py compares. */
#ifndef ZYPEROS_PROCSTATES_H
#define ZYPEROS_PROCSTATES_H

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

/* Whether this handheld can save a game that is a process of its own, a
 * Java phone game's (diatom/src/procstate.h): it has CRIU, and a kernel with
 * process number spaces and checkpoints (/proc/PID/timers comes with
 * CONFIG_CHECKPOINT_RESTORE). A handheld without them, as those on a 4.9
 * kernel are, has none of those states. One answer for the two that ask:
 * Diatom, before it takes such a state, and the launcher (src/controls.c,
 * ctl_has_states), for the rows and hotkeys it shows. */

/* The program: package/zyperos-criu's, or another one a test names */
static inline const char *procstates_criu(void)
{
	const char *p = getenv("DIATOM_CRIU");

	return p && p[0] ? p : "/usr/sbin/criu";
}

/* With CRIU at `criu` and /proc at `proc` */
static inline bool procstates_at(const char *criu, const char *proc)
{
	char ns[512], timers[512];

	snprintf(ns, sizeof ns, "%s/self/ns/pid", proc);
	snprintf(timers, sizeof timers, "%s/self/timers", proc);
	return !access(criu, X_OK) && !access(ns, F_OK) && !access(timers, F_OK);
}

static inline bool procstates_here(void)
{
	return procstates_at(procstates_criu(), "/proc");
}

#endif
