/* SPDX-License-Identifier: GPL-3.0-or-later */
/* cardslot's rules, apart from the system calls, so tests/cardslot-check.c
 * runs them on the host: what a filesystem's first bytes say, a kernel
 * uevent, the board's facts, the state file's text, and what to do at each
 * event (the machine). cardslot.c gives the machine its system calls. */
#ifndef CARDSLOT_CARD_H
#define CARDSLOT_CARD_H

#include <stdbool.h>
#include <stddef.h>

/* What a partition's first bytes say */
typedef struct {
	char fs[8];          /* for mount(2): "exfat", "vfat", "ext4" */
	char kind[8];        /* "exFAT", "FAT32", "FAT16", "FAT12", "ext2", "ext3", "ext4" */
	char label[64];      /* UTF-8, control characters left out */
	char serial[40];
	bool dirty;          /* not unmounted cleanly: check it before the mount */
} cs_fs;

/* Reads n bytes at byte `off` of the partition; false on a short read */
typedef bool (*cs_read_fn)(void *ctx, unsigned long long off, void *buf, size_t n);

/* The filesystem on a partition of `size` bytes: exFAT, FAT or ext2/3/4.
 * False for anything else (NTFS, an empty card, an external journal). */
bool cs_probe(cs_read_fn rd, void *ctx, unsigned long long size, cs_fs *out);

/* The fsck that checks it ("fsck.exfat", "fsck.fat", "e2fsck") and its
 * option: "-n", read only, for all three (card.c says why); it never asks
 * a question and never changes the card */
const char *cs_fsck_prog(const char *fs);
const char *cs_fsck_opt(const char *fs);
/* The asked repair's option: fsck.exfat -p, fsck.fat -a, e2fsck -p, which
 * never ask a question; only on the person's "repair" */
const char *cs_fsck_repair_opt(const char *fs);
/* mount(2)'s data for it: names as UTF-8 on exFAT and FAT */
const char *cs_mount_data(const char *fs);

/* One kernel uevent (NETLINK_KOBJECT_UEVENT's "add@/devices/..\0KEY=value\0
 * ..."): its action, subsystem, kernel name and type. False for a message
 * that is not one (udev's own, "libudev" first). */
typedef struct {
	char action[16], subsystem[16], devname[32], devtype[16];
} cs_uevent;
bool cs_uevent_parse(const char *buf, size_t n, cs_uevent *out);
/* Whether it says the slot's disk came (1), went (-1), or neither (0) */
int cs_uevent_for(const cs_uevent *e, const char *disk);

/* The board's facts, /etc/default/cardslot's KEY=value lines */
typedef struct {
	char disk[32];        /* DISK= "mmcblk1" */
	char slot[16];        /* SLOT= "TF2" */
	char check_log[256];  /* CHECK_LOG= a path on the system card, or "" */
} cs_config;
/* False without a DISK= and a SLOT= */
bool cs_config_parse(const char *text, cs_config *out);

/* The card the machine has chosen: a partition (or the whole disk) */
typedef struct {
	char dev[64];               /* "/dev/mmcblk1p1" */
	unsigned long long size;    /* bytes */
	cs_fs fs;
} cs_part;

/* The slot's disk is there with its partitions, from its sysfs folder and
 * its device. The folder alone comes before the partitions do: the block
 * layer makes it, then reads the partition table, then sends the disk's
 * "add" (block/genhd.c's __add_disk). A look in between found no partition,
 * read the partition table as a filesystem and called the card unreadable,
 * and the "add" after it was taken for a card already read (an R36S,
 * 2026-12-21: the card's SDR104 tuning failed once and its table took
 * 220 ms). Opening the disk waits for the table: the kernel reads it inside
 * the first open and holds every other open until it is done (block/bdev.c,
 * GD_NEED_PART_SCAN and open_mutex). ENXIO or no device yet: not there, and
 * its "add" is still to come. */
bool cs_disk_there(const char *sys, const char *dev);

/* The best of a card's candidates: the largest with a filesystem. -1 for
 * none. `ok[i]` says candidate i was read. */
int cs_pick(const cs_part *c, const bool *ok, int n);

typedef enum {
	CS_ABSENT, CS_READING, CS_CHECKING, CS_MOUNTED, CS_EJECTED, CS_HELD,
	CS_UNREADABLE, CS_FAILED, CS_REPAIRING,
} cs_state_word;
/* cardslot.h's CS_STATE_* word for it */
const char *cs_state_name(cs_state_word w);

/* The machine's system calls, from cardslot.c (and fakes in the check) */
typedef struct {
	void *ctx;
	/* The card's partition with a filesystem, read now; false for none */
	bool (*find)(void *ctx, cs_part *out);
	/* Starts its check in the background: the process's id, or -1 */
	int (*check_start)(void *ctx, const cs_part *p);
	/* Starts the asked repair the same way: the process's id, or -1 */
	int (*repair_start)(void *ctx, const cs_part *p);
	/* Stops a running check (the card went) */
	void (*check_stop)(void *ctx, int pid);
	/* mount(2) at CS_MOUNT: 0, or the errno */
	int (*mount)(void *ctx, const cs_part *p);
	/* umount2(2) of CS_MOUNT, MNT_DETACH when `detach`: 0, or the errno */
	int (*umount)(void *ctx, bool detach);
	/* The state file's text, written whole */
	void (*write)(void *ctx, const char *text);
	long (*now_ms)(void *ctx);
	/* A line for the kernel's log, "cardslot: " before it */
	void (*log)(void *ctx, const char *line);
} cs_ops;

typedef struct {
	cs_state_word state;
	const cs_ops *ops;
	cs_config cfg;
	cs_part part;
	bool have_part;
	int check_pid;
	bool checked;
	int status;
	long check_ms, mount_ms, check_t0;
	/* a request that came during a check, done at its end */
	bool want_eject, want_hold;
	/* the asked repair: its process, its status (-1: none since the card
	 * was read), and the read-only check's status after it */
	int repair_pid, repaired, left;
	bool repair_checking;
	unsigned long seq;
	char refused[64];
} cs_machine;

/* The state file's text for the machine as it is now (seq not counted) */
int cs_state_text(const cs_machine *m, char *out, size_t n);

/* The events. cs_start: cardslot started, with the disk there or not. */
void cs_start(cs_machine *m, const cs_ops *ops, const cs_config *cfg, bool present);
void cs_added(cs_machine *m);
void cs_removed(cs_machine *m);
/* A check's process ended with `status` (fsck's exit status) */
void cs_check_done(cs_machine *m, int pid, int status);
/* A request word from the FIFO (cardslot.h's CS_REQ_*); others are logged
 * and left */
void cs_request(cs_machine *m, const char *word);
/* cardslot is stopping (the power-off): unmount */
void cs_stop(cs_machine *m);

#endif
