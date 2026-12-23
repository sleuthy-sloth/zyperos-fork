/* SPDX-License-Identifier: GPL-3.0-only */
/* MENU > System Update: what its page says, from what the update program
 * (update/, docs/updates.md) last wrote and what the device knows. Like
 * sys_menu.c, nothing here touches SDL, a device or a file: main.c reads the
 * status file and the folders, and asks this for the page, so `make check`
 * can hold every state's words (tools/sysupdate-check.c). */
#ifndef ZYPEROS_SYSUPDATE_H
#define ZYPEROS_SYSUPDATE_H

#include <stdbool.h>
#include <stddef.h>

typedef enum {
	SU_IDLE, SU_UNSUPPORTED, SU_CHECKING, SU_UPTODATE, SU_AVAILABLE,
	SU_NEEDS_SYSTEM, SU_COPYING, SU_DOWNLOADING, SU_VERIFYING, SU_INSTALLING, SU_READY,
	SU_STOPPED, SU_ERROR, SU_BATTERY, SU_SPACE, SU_ROLLBACK,
	SU_TOO_BIG,              /* a system bigger than this card's slots */
	SU_NO_ROLLBACK           /* Roll Back to the other slot refused: this
	                          * ZyperOS folder does not run on its system */
} su_state;

/* Roll Back to the other slot's system, what becomes of the ZyperOS folder
 * (zyperos-update's rollback-folder, docs/updates.md): it goes back with
 * that system, it stays, or there is no Roll Back */
typedef enum { SU_RB_UNSAID, SU_RB_BACK, SU_RB_STAYS, SU_RB_REFUSED } su_rb_folder;

/* The status file, as update/status.c writes it */
typedef struct {
	su_state state;
	char installed[32], version[32];
	unsigned long long download, done, total;
	unsigned long long size;  /* the new folder, every file */
	unsigned long long need;  /* state space: the free room the update needs */
	int files_done, files_total;
	char message[160];
	bool system;              /* a system update (kind system): the root and
	                           * kernel for the other slot, docs/updates.md */
	char other[32];           /* the version in the other system slot */
	su_rb_folder rb_folder;   /* and Roll Back there, the folder's part */
	long long time;           /* when it was written, unix seconds */
	long pid;                 /* the program that wrote it, for Cancel (SUA_CANCEL) */
	bool drive;               /* source drive: the release is the one ZyperOS
	                           * Installer put on the card over Flash Drive */
} su_status;

/* The text of the status file; a missing or empty one is SU_IDLE. */
void su_status_parse(const char *text, su_status *out);

/* Everything the screen shows */
typedef struct {
	su_status st;
	bool running;             /* the program is at work now */
	bool wifi;                /* a network to look with */
	bool metered;             /* and it is a phone's mobile data, likely */
	char installed[32];       /* ZyperOS/VERSION */
	char system[32];          /* /etc/zyperos/system's version, the system that
	                           * runs; "" where there is none */
	char prev[32];            /* the version Roll Back goes to; "" for none */
	char result[80];          /* update/result: "updated A B", "failed V", "rolled-back V" */
	bool notes;               /* the release has a What's New */
	int battery;              /* percent */
	bool charging;
	char checked[16];         /* when it last looked, "9:41"; "" for never */
	unsigned long long card_free; /* the card's free room, read while it says space */
	/* The system carries a newer ZyperOS than the card and its start found
	 * no room for it (SU_ROOM_FILE), so the card's own goes on: that
	 * version, "" for none, and the free room it needs */
	char room_version[32];
	unsigned long long room_need;
	bool test;                /* MENU > Update Channel is Test (docs/updates.md, "Channels") */
	/* Over Flash Drive (docs/updates.md): ZyperOS Installer put a release's
	 * files in update/drive/, the source of every look and install while
	 * it is there, so they need no network */
	bool drive;               /* drive/ holds this device's list */
	bool drive_looked;        /* and the launcher started a look on it */
	bool drive_refused;       /* a folder refused, its files not right:
	                           * said once on the page (update/drive-refused) */
} su_view;

/* What a button does on the page. SUA_OPEN is the Install PortMaster page's
 * (src/pminstall.h), which is this page with its own words: open what was
 * installed. */
typedef enum { SUA_NONE, SUA_BACK, SUA_CHECK, SUA_DOWNLOAD, SUA_RESTART, SUA_ROLLBACK,
               SUA_OPEN,
               SUA_CANCEL   /* stop the download or the check of its files, and
                             * remove what it staged: Y, only while it is at
                             * that and not yet staged or being installed */
} su_action;

#define SU_MIN_BATTERY 25
#define SU_MAX_KEYS 3

typedef struct {
	char button[8];          /* "A", "B", "Y" */
	char label[48];          /* room for a language longer than English */
	su_action act;
} su_key;

/* The full page (the update lab's pick, 2026-11-05; DESIGN.md 11.17): the
 * versions in big type, a line under them, What's New, one bar or one line
 * where the bar goes, and the buttons at the foot. */
typedef struct {
	char from[32], to[32];   /* to "": only the installed version */
	char sub[256];
	bool sub_warn;           /* the line under the versions in **warning** */
	bool notes;              /* What's New under it */
	bool bar;
	float frac;
	char bar_left[32], bar_right[48];
	char line[256];          /* where the bar goes, when there is none */
	bool line_warn;
	/* A problem, said in full where What's New goes (which steps aside):
	 * big enough to read at arm's length, not a cut line in **meta** */
	char warn[256];
	bool refused_said;       /* warn says the folder from the computer was
	                          * refused (su_view's drive_refused) */
	su_key keys[SU_MAX_KEYS];
	int nkeys;
} su_page;

void su_page_build(const su_view *v, su_page *p);

/* What the system's start says when the image's newer ZyperOS has no room on
 * the card (plastron's zyperos.init, no_room): "1.1.3 NEED HAS", in KB. It is
 * the page's news while nothing newer than that is found or at work. */
#define SU_ROOM_FILE "/tmp/zyperos-no-room"
void su_room_parse(const char *text, su_view *v);
bool su_no_room(const su_view *v);

/* What the launcher starts by itself, from every screen's loop and a
 * game's tick (2026-11-11, my first update over slow Wi-Fi):
 * - a look at a folder ZyperOS Installer put on the card over Flash Drive,
 *   once, as soon as it is there (its install waits for the player's A);
 * - a look each time Wi-Fi connects (the adapter at boot, a network joined
 *   by hand), unless one came in the last 5 minutes, and once a day;
 * - a download cut short (Wi-Fi gone, the handheld off) going on, from the
 *   byte it stopped at: as Wi-Fi connects, and then after 2, 4, 8 ... up to
 *   32 minutes while it keeps stopping.
 * Nothing while the program is at work, with no network and no such folder,
 * or on an image without updates. Over a phone's USB tethering (metered: its
 * mobile data, likely) a look still goes, as it is small, but a download cut
 * short waits for the player's A (2026-11-13); from the folder on the card
 * it goes on as over Wi-Fi. */
typedef enum { SU_AUTO_NONE, SU_AUTO_CHECK, SU_AUTO_RESUME } su_auto_do;

typedef struct {
	bool     wifi_was;
	unsigned resumed_at;      /* 0 for not since the last cut was over */
	unsigned backoff;
} su_auto;

su_auto_do su_auto_step(su_auto *a, const su_view *v, unsigned now_ms, long long now_s);
/* MENU > Update Channel turned over (DESIGN.md 11.17): the channel it is on
 * after, true for Test. Test is asked first (CQ_UPDATE_TEST, src/confirmq.h),
 * and only its right answer, Switch to Test, takes it there: Cancel, B, MENU
 * and POWER (CQ_LEFT, CQ_NONE) keep Stable. Back to Stable asks nothing. */
bool su_channel_next(bool test, int answer);
/* The value of MENU's System Update row: the installed version, or the news. */
const char *su_menu_value(const su_view *v, char *buf, size_t n);
/* 0.10.0 > 0.9.2; 0.2.0-beta.1 < 0.2.0, as the update program compares */
int su_version_cmp(const char *a, const char *b);
/* 14 MB, 6.1 MB, 950 KB: one decimal under 10. */
void su_size(unsigned long long bytes, char *buf, size_t n);
#endif
