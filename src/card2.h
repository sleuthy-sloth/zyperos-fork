/* SPDX-License-Identifier: GPL-3.0-only */
/* The second card: the launcher's half of plastron's cardslot.
 *
 * On a handheld with a second card slot (the profile's card_slots, 2 on the
 * R36S: TF2), plastron's cardslot alone finds the card, checks it after a
 * power cut and mounts it at /mnt/SDCARD2 (package/cardslot/src/cardslot.h
 * has the files and their words). The launcher reads cardslot's state file,
 * watches it for changes, and asks it for Eject; it never mounts anything.
 * What the launcher keeps itself is whether each card's games are used, by
 * the card's filesystem serial, in the device database.
 *
 * The parsing, the paths, the games root and the setting are here, apart
 * from SDL, so a host check reaches them. ZYPEROS_CARDSLOT_STATE,
 * ZYPEROS_CARDSLOT_CTL and ZYPEROS_CARD2 stand for the state file, the FIFO
 * and the mount on the host, in desk mode and in the checks. */
#ifndef CARD2_H
#define CARD2_H

#include <stdbool.h>
#include <stddef.h>

struct db;

/* cardslot's state words (cardslot.h's CS_STATE_*), and NONE when there is
 * no state file to read: a handheld with one slot, a system from before
 * cardslot, or cardslot not started yet. */
typedef enum {
	CARD2_NONE,
	CARD2_ABSENT,      /* "absent": no card in the slot */
	CARD2_READING,     /* "reading" */
	CARD2_CHECKING,    /* "checking": its check after a power cut */
	CARD2_MOUNTED,     /* "mounted": ready at `mount` */
	CARD2_EJECTED,     /* "ejected": still in the slot, safe to pull */
	CARD2_HELD,        /* "held": lent to Flash Drive */
	CARD2_UNREADABLE,  /* "unreadable": no exFAT, FAT or ext partition */
	CARD2_FAILED,      /* "failed": the mount failed */
	CARD2_REPAIRING,   /* "repairing": the asked repair and its check run */
} card2_word;

typedef struct {
	card2_word state;
	unsigned long seq;
	char slot[16];       /* "TF2" */
	char dev[64];        /* "/dev/mmcblk1p1" */
	char fs[8];          /* "exfat", "vfat", "ext4" */
	char kind[8];        /* "exFAT", "FAT32", "ext4": what a person reads */
	char label[64];      /* the filesystem's label, UTF-8; "" for none */
	char serial[40];     /* "1A2B-3C4D", or an ext UUID */
	char mount[128];     /* where it is mounted, while it is */
	unsigned long long size;   /* bytes */
	bool checked;        /* a check ran at its last read */
	int status;          /* the check's exit status */
	long check_ms, mount_ms;
	/* The asked repair (card2_request("repair")): its status, and the
	 * read-only check's right after it (0: nothing wrong now); -1 for
	 * none since the card was read */
	int repaired, left;
	char refused[64];    /* "eject busy": the last request that could not be done */
} card2_state;

/* One state file's text into *out; false for text with no state line. A
 * line it does not know is skipped; a word it does not know reads as
 * CARD2_NONE. */
bool card2_parse(const char *text, card2_state *out);
/* The state file at `path` (card2_state_path() for the handheld's); false,
 * with out->state CARD2_NONE, where there is none to read. */
bool card2_read(const char *path, card2_state *out);

/* The files: ZYPEROS_CARDSLOT_STATE, ZYPEROS_CARDSLOT_CTL and ZYPEROS_CARD2
 * when set, else cardslot's own (/run/cardslot/state, /run/cardslot/ctl,
 * /mnt/SDCARD2). */
const char *card2_state_path(void);
const char *card2_ctl_path(void);
const char *card2_mount_path(void);

/* A request to cardslot: "eject", "hold", "release" or "repair" (cardslot.h's
 * CS_REQ_*), one write on its FIFO. False when nothing reads the FIFO (no
 * cardslot) or the write failed; the answer comes in the state file. */
bool card2_request(const char *word);

/* cardslot is there to finish what its state file says: running, with its
 * FIFO open to read. The open card2_request makes, with nothing written:
 * the kernel takes the reading end away with the process however it ends
 * (killed, crashed, stopped by init), so a cardslot that is gone says no at
 * once. Its fsck runs without the FIFO (CLOEXEC), so a check left behind by
 * a dead cardslot says no too: nobody will ever report it. */
bool card2_alive(void);

/* cardslot at work on the card - reading it, checking it after a power cut,
 * or the asked repair - and alive to finish it: what holds Auto Off for it
 * (src/taskhold.h). A state file that still says "checking" after cardslot
 * died holds nothing. */
bool card2_working(const card2_state *st);

/* Changes to the state file, without polling: an inotify watch on the
 * file's folder (cardslot replaces the file with a rename). card2_watch()
 * starts it and gives its file descriptor (non-blocking) for a caller that
 * waits on descriptors, or -1; card2_changed() reads what is waiting and is
 * true when the file was replaced since the last call (on a host with no
 * inotify, when its modification time moved). */
int card2_watch(void);
bool card2_changed(void);

/* Where a mounted second card keeps its games: the folder at its top named
 * "Roms" (ZyperOS's, MinUI's) or "roms" (ROCKNIX's, Batocera's, Knulli's),
 * any case, "Roms" first where an ext4 card has more than one; else the
 * card's top itself, which holds the system folders (ArkOS's second card).
 * A link named roms is never it. Writes the path into out; false only if it
 * does not fit. Every write or delete under it goes through src/pathat.h. */
bool card2_games_root(const char *mount, char *out, size_t n);

/* Whether a card's games are in the library, by its serial, in the device
 * database ("card2.<serial>"): CARD2_USE_UNASKED until the person answered
 * the question for that card once, then on or off (Storage changes it). */
enum { CARD2_USE_UNASKED = -1, CARD2_USE_OFF = 0, CARD2_USE_ON = 1 };
int card2_use(struct db *d, const char *serial);
bool card2_use_set(struct db *d, const char *serial, bool on);

/* Whether PortMaster keeps its ports on this card, by its serial
 * ("card2pm.<serial>"): off until someone turns it on, on Storage's Second
 * Card tab or PortMaster's details page, which show the one answer. */
bool card2_pm(struct db *d, const char *serial);
bool card2_pm_set(struct db *d, const char *serial, bool on);
/* The Ports folder PortMaster is started on for the card `st` says is in the
 * slot, `mount` its mount: the "ports" folder of its games root in any case,
 * "ports" itself first, the name every port's script says, and that name
 * for a card that has none yet (launch.sh makes it). False, `out` empty,
 * for the system card's: no card mounted, its games or its PortMaster
 * switch off, or something there that is no folder (a link can point off
 * the card). */
bool card2_pm_dir(struct db *d, const card2_state *st, const char *mount, char *out, size_t n);

/* The device database key for a serial, "card2.<serial>" */
void card2_use_key(const char *serial, char *out, size_t n);
/* How many times card2_use_set changed a card's answer since the start:
 * the library reads the card again (or lets it go) when it moved */
unsigned card2_use_changes(void);

/* Letting go of the card before Eject or Flash Drive takes it: each part of
 * the launcher that keeps files open on it (the library's scan, Storage's
 * walk, the Web Portal) registers what stops it, once; card2_let_go() runs
 * them all, then the caller sends the request. At most CARD2_LET_GO_MAX. */
#define CARD2_LET_GO_MAX 8
bool card2_on_let_go(void (*stop)(void));
void card2_let_go(void);

#endif
