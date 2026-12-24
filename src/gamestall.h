/* SPDX-License-Identifier: GPL-3.0-only */
/* A game whose emulator stopped, recorded where it stopped.
 *
 * A TrimUI Brick on 1.1.2 froze twice in a game on the GPU's path
 * (2026-12-20, Board #225): the picture and the sound stood still while
 * the system ran on (plastron's hwdog petted the watchdog to the end), and
 * POWER held until the power chip's cut was the way out, which took the
 * log's last lines with it and left the card for its check to repair. The
 * launcher's own watchdog (src/wdog.h) and hwdog watch the launcher's loop,
 * which came round all along: a stuck Diatom was nobody's to see, and
 * nothing said where it was stuck.
 *
 * A game that runs takes CPU every frame. So while the launcher waits on
 * one (plat_resident_wait), it looks at Diatom's CPU time once a second
 * (/proc/<pid>/stat's utime and stime, every thread's), and when that has
 * not moved for GAMESTALL_MS it says once, in its log: each of Diatom's
 * threads, its state, where in the kernel it waits (wchan) and its kernel
 * stack; it asks the kernel for every blocked task's (sysrq w, into the
 * kernel's log, which the log follows); and it writes its log to the card
 * (fsync), so a power cut after it no longer takes it. Nothing is done to
 * the game: a record of the fault, not a cure. A game the player stops,
 * or POWER's own way out, is not looked at (sent_stop).
 *
 * The looks are a read of one small file a second. Plain C, no SDL:
 * tools/gamestall-check.c holds it against a /proc of its own. */
#ifndef ZYPEROS_GAMESTALL_H
#define ZYPEROS_GAMESTALL_H

#include <stdbool.h>

#define GAMESTALL_MS   10000u
#define GAMESTALL_LOOK 1000u     /* between two looks */

typedef struct {
	unsigned long long ticks;    /* the CPU time at its last change */
	unsigned since;              /* when it last changed (ms) */
	unsigned looked;             /* the last look, 0 none yet */
	bool     known, said;
} gamestall;

/* A new wait on a game: nothing known */
void gamestall_begin(gamestall *g);

/* A look at `now` (ms) that read the CPU time `ticks`, or could not (`ok`
 * false: the watch starts again from the next read): true once, at the
 * first look that finds it unchanged for GAMESTALL_MS */
bool gamestall_step(gamestall *g, bool ok, unsigned long long ticks, unsigned now);

/* Every thread's utime and stime of process `pid`, from `proc` ("/proc") */
bool gamestall_ticks(const char *proc, int pid, unsigned long long *ticks);

/* The record into `fd`: each thread of `pid`, its state, wchan and kernel
 * stack, then sysrq w (`proc`/sysrq-trigger) and an fsync of `fd` */
void gamestall_record(const char *proc, int pid, int fd);

/* plat_resident_wait's look, a second apart: true when it recorded */
bool gamestall_watch(gamestall *g, int pid, unsigned now);

#endif
