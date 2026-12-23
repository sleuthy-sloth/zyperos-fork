/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_TASKHOLD_H
#define ZYPEROS_TASKHOLD_H

#include <stdbool.h>

/* Long tasks, and Auto Off waiting for them.
 *
 * ONE RULE, in one place. A job running in the background (the Downloads
 * lanes, System Update's download and install, PortMaster's installer, the
 * library read again, the second card read, checked, repaired or listed,
 * Storage's walk of a card, File Transfer's copies, MP4's cover fetch, Sync
 * at work (files moving, a scan, a pairing, a start waiting on a save), a
 * Developer Mode SSH session over Wi-Fi) holds Auto Off's clock the way the
 * charger does: the countdown does not run while the job does, and a whole
 * fresh one starts when it ends. Nobody has to be pressing buttons for a
 * download to be work somebody is waiting for, and a handheld that powers
 * itself off in the middle of one throws the work away (2026-11-11: a System
 * Update, which was the first to be held). System Update's look for a release
 * is not one: a request of a second, made again if it is cut off, which
 * would otherwise start a whole fresh countdown each time Wi-Fi connects.
 *
 * Before this, each job held the clock its own way or not at all: System
 * Update inside idle_due, File Transfer and the cover fetch by resetting the
 * clock from their own loops, and the scraper, PortMaster and Storage by a
 * comment saying they did not. The rule is long_task_busy (src/zyperdraw.c),
 * asked by idle_due for every screen and by the game's SETIDLE: it gathers
 * what the asked jobs say (task_asked) and this file decides (task_holding),
 * so the decision, and the notes a loop says, are what a check can hold
 * without a device.
 *
 * Two ways for a job to be known, and a job picks the one that cannot leak:
 *   - a job that is a process or a state of its own (the update program at
 *     work, the PortMaster installer's lock, a download lane's run, the
 *     library read's thread) is ASKED: long_task_busy looks, task_holding
 *     decides. Its state ends with the job by itself (a lock goes with its
 *     process, a thread's count with the thread), so it cannot be left set.
 *   - a job that is a loop of the launcher says so each pass it works,
 *     task_note, and the note is good for TASK_HOLD_MS. A loop that ends
 *     without telling anybody, by any road out, stops holding by itself: a
 *     flag set and never cleared would keep a handheld on until the battery
 *     ran flat, which is the one failure worse than the one this prevents.
 *
 * The battery running flat is not a task's to hold: battery_empty still ends
 * everything, before the clock is even looked at (idle_due).
 *
 * No SDL, no device: tools/taskhold-check.c holds it. Times are milliseconds
 * from any monotonic clock and every comparison is of a difference, so the
 * clock may wrap. */

typedef enum {
	TASK_TRANSFER,      /* File Transfer: bytes moving, a browser, an SSH session, a phone */
	TASK_COVERS,        /* MP4's album covers coming */
	TASK_LYRICS,        /* MP4's lyrics coming (Get Lyrics) */
	TASK_STORAGE,       /* Storage's walk of a card, and a repair of the second */
	TASK_SSH,           /* Developer Mode's SSH: somebody signed in, over Wi-Fi above all */
	TASK_CARD2,         /* the second card read, checked or repaired, or its games listed */
	TASK_SYNC,          /* Sync: files moving, a folder scanned, a pairing open, a newer save or a
	                     * BIOS file awaited at a game's start (src/syncd.h, syncd_tick) */
	TASK_COUNT
} task_id;

/* How long a note holds. Longer than a screen's longest wait between passes
 * (a few hundred ms) and shorter than anyone would call "still going". */
#define TASK_HOLD_MS 2000u

/* The loop for `t` is working now. Cheap: a store. */
void task_note(task_id t, unsigned now_ms);

/* Whether any task was noted within TASK_HOLD_MS, and which was noted last in
 * *which (may be NULL). */
bool task_noted(unsigned now_ms, task_id *which);

/* Its name, as the log says it. */
const char *task_name(task_id t);

/* Forget every note: a check's fresh start. */
void task_reset(void);

/* What the asked jobs say this moment, each from its own state, gathered by
 * long_task_busy (src/zyperdraw.c). */
typedef struct {
	bool update;        /* the update program downloading, checking its files or installing */
	bool scraper;       /* the Downloads lane of covers, videos, names and details */
	bool achievements;  /* the Downloads lane of achievement sets and their badges */
	bool cheats;        /* the Downloads lane of cheats */
	bool portmaster;    /* PortMaster's installer: an install or an update */
	bool library;       /* the card read again, "Updating the library" */
	bool in_game;       /* a game runs: the Downloads lanes wait (src/dlq.h) */
} task_asked;

/* The job that holds Auto Off now, by its name for the log, or NULL for
 * none: an asked one first, else the newest note. The Downloads lanes do not
 * hold it while a game runs, because they wait then: a run paused there is
 * no work, and holding the clock for it kept a game left alone switched on
 * until the battery ran flat. `asked` may be NULL (notes only). */
const char *task_holding(const task_asked *asked, unsigned now_ms);

#endif
