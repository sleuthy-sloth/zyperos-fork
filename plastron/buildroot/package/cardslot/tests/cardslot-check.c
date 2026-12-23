/* SPDX-License-Identifier: GPL-3.0-or-later */
/* cardslot's rules (src/card.c) on the host:
 *   cardslot-check FIXTURES_DIR
 * FIXTURES_DIR holds the card images make-fixtures.sh made with the real
 * mkfs tools, unzipped (<name>.img), and expected.txt, what those tools say
 * of each. Then the dirty marks, other filesystems, the kernel's uevents,
 * the board's facts, the choice of partition, and the machine with stand-in
 * system calls: each event and request, in each state. */
#define _GNU_SOURCE
#include "../src/card.h"
#include "../src/cardslot.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int fails, checks;

static void ck(int ok, const char *what)
{
	checks++;
	if (!ok) {
		fails++;
		printf("FAIL %s\n", what);
	}
}

/* ---- an image in memory: reads past its kept bytes are zeros, as the
 * rest of a freshly made card is ---- */
typedef struct {
	unsigned char *b;
	size_t n;
} img;

static bool img_read(void *ctx, unsigned long long off, void *buf, size_t n)
{
	img *m = ctx;

	memset(buf, 0, n);
	if (off < m->n) memcpy(buf, m->b + off, off + n <= m->n ? n : m->n - off);
	return true;
}

static bool load(const char *dir, const char *name, img *m)
{
	char path[512];
	FILE *f;
	long n;

	snprintf(path, sizeof path, "%s/%s.img", dir, name);
	f = fopen(path, "rb");
	if (!f) return false;
	fseek(f, 0, SEEK_END);
	n = ftell(f);
	fseek(f, 0, SEEK_SET);
	m->b = malloc((size_t)n);
	m->n = (size_t)n;
	if (!m->b || fread(m->b, 1, m->n, f) != m->n) n = -1;
	fclose(f);
	return n >= 0;
}

static unsigned long long size_of(const char *name)
{
	return !strcmp(name, "exfat") || !strcmp(name, "fat32") ? 64ULL << 20 : 16ULL << 20;
}

static void field(const char *line, const char *key, char *out, size_t n)
{
	const char *p = strstr(line, key), *e;
	size_t len;

	out[0] = 0;
	if (!p) return;
	p += strlen(key);
	e = strstr(p, " serial=");
	if (!strcmp(key, "serial=")) e = p + strcspn(p, "\n");
	else if (!strcmp(key, "label=")) e = strstr(p, " serial=");
	else e = p + strcspn(p, " \n");
	len = (size_t)(e - p);
	if (len >= n) len = n - 1;
	memcpy(out, p, len);
	out[len] = 0;
}

static void fixtures(const char *dir)
{
	char path[512], line[512], what[256];
	FILE *f;

	snprintf(path, sizeof path, "%s/expected.txt", dir);
	f = fopen(path, "r");
	ck(f != NULL, "the fixtures' expected.txt");
	while (f && fgets(line, sizeof line, f)) {
		char name[16], fs[16], kind[16], label[64], serial[64];
		img m;
		cs_fs got;

		if (sscanf(line, "%15s", name) != 1) continue;
		field(line, "fs=", fs, sizeof fs);
		field(line, "kind=", kind, sizeof kind);
		field(line, "label=", label, sizeof label);
		field(line, "serial=", serial, sizeof serial);
		snprintf(what, sizeof what, "%s: the image loads", name);
		ck(load(dir, name, &m), what);
		if (!m.b) continue;
		snprintf(what, sizeof what, "%s: read as %s (%s)", name, fs, kind);
		ck(cs_probe(img_read, &m, size_of(name), &got) && !strcmp(got.fs, fs) && !strcmp(got.kind, kind), what);
		snprintf(what, sizeof what, "%s: label \"%s\" as its tool wrote it (got \"%s\")", name, label, got.label);
		ck(!strcmp(got.label, label), what);
		snprintf(what, sizeof what, "%s: serial %s as its tool prints it (got %s)", name, serial, got.serial);
		ck(!strcmp(got.serial, serial), what);
		snprintf(what, sizeof what, "%s: clean as made", name);
		ck(!got.dirty, what);

		/* the marks a mount or a power cut leaves */
		if (!strcmp(name, "exfat")) {
			m.b[106] |= 2;   /* VolumeFlags' VolumeDirty */
			ck(cs_probe(img_read, &m, size_of(name), &got) && got.dirty, "exfat: VolumeDirty is dirty");
		} else if (!strcmp(name, "fat32")) {
			m.b[65] |= 1;    /* Linux's state byte, set while mounted */
			ck(cs_probe(img_read, &m, size_of(name), &got) && got.dirty, "fat32: the state byte's dirty bit is dirty");
			m.b[65] &= (unsigned char)~1;
			{
				unsigned rsvd = m.b[14] | m.b[15] << 8, bps = m.b[11] | m.b[12] << 8;

				m.b[rsvd * bps + 7] &= (unsigned char)~0x08;   /* FAT[1]'s clean-shutdown bit, cleared (Windows) */
			}
			ck(cs_probe(img_read, &m, size_of(name), &got) && got.dirty, "fat32: FAT[1] not clean is dirty");
		} else if (!strcmp(name, "fat16")) {
			m.b[37] |= 1;
			ck(cs_probe(img_read, &m, size_of(name), &got) && got.dirty, "fat16: the state byte's dirty bit is dirty");
		} else if (!strcmp(name, "ext4")) {
			m.b[1024 + 96] |= 4;   /* RECOVER: a journal to replay */
			ck(cs_probe(img_read, &m, size_of(name), &got) && got.dirty, "ext4: a journal to replay is dirty");
			m.b[1024 + 96] &= (unsigned char)~4;
			m.b[1024 + 58] = 0;    /* s_state not VALID */
			ck(cs_probe(img_read, &m, size_of(name), &got) && got.dirty, "ext4: not VALID is dirty");
			m.b[1024 + 58] = 3;    /* VALID | ERROR */
			ck(cs_probe(img_read, &m, size_of(name), &got) && got.dirty, "ext4: ERROR is dirty");
		} else if (!strcmp(name, "ext2")) {
			m.b[1024 + 96] |= 8;   /* JOURNAL_DEV: another one's journal, no filesystem */
			ck(!cs_probe(img_read, &m, size_of(name), &got), "an external journal is no card");
		}
		free(m.b);
	}
	if (f) fclose(f);

	/* what is none of the three */
	{
		static unsigned char zero[65536], ntfs[65536];
		img z = { zero, sizeof zero }, n = { ntfs, sizeof ntfs };
		cs_fs got;

		ck(!cs_probe(img_read, &z, 16ULL << 20, &got), "an empty card is no filesystem");
		memcpy(ntfs + 3, "NTFS    ", 8);
		ntfs[11] = 0; ntfs[12] = 2; ntfs[13] = 8; ntfs[21] = 0xf8; ntfs[510] = 0x55; ntfs[511] = 0xaa;
		ck(!cs_probe(img_read, &n, 16ULL << 20, &got), "NTFS is not read as FAT");
	}
	ck(!strcmp(cs_fsck_prog("exfat"), "fsck.exfat") && !strcmp(cs_fsck_prog("vfat"), "fsck.fat") &&
	   !strcmp(cs_fsck_prog("ext4"), "e2fsck"), "each filesystem's own check");
	/* read only: a repair changes a card ZyperOS did not make, and can
	 * cut or delete files (card.c); tests/live.sh runs the real tools on
	 * fixtures/damaged.img: -p changes the card, -n not a byte */
	ck(!strcmp(cs_fsck_opt("exfat"), "-n") && !strcmp(cs_fsck_opt("vfat"), "-n") &&
	   !strcmp(cs_fsck_opt("ext4"), "-n"), "each check read only (-n), never a repair");
	{
		img m;
		cs_fs got;

		ck(load(dir, "damaged", &m), "the damaged exFAT card (a folder's cluster free in the bitmap)");
		if (m.b) {
			ck(cs_probe(img_read, &m, 64ULL << 20, &got) && !strcmp(got.kind, "exFAT") &&
			   !strcmp(got.label, "DAMAGED") && !got.dirty,
			   "damaged: read as exFAT, its label, and not dirty (nothing says it was cut off)");
			free(m.b);
		}
	}
}

/* ---- uevents and the board's facts ---- */
static void uevents(void)
{
	static const char add[] = "add@/devices/platform/ff380000.mmc/mmc_host/mmc1/mmc1:aaaa/block/mmcblk1\0"
		"ACTION=add\0DEVPATH=/devices/platform/ff380000.mmc/mmc_host/mmc1/mmc1:aaaa/block/mmcblk1\0"
		"SUBSYSTEM=block\0MAJOR=179\0MINOR=32\0DEVNAME=mmcblk1\0DEVTYPE=disk\0DISKSEQ=9\0SEQNUM=2210";
	static const char part[] = "add@/devices/.../mmcblk1/mmcblk1p1\0ACTION=add\0SUBSYSTEM=block\0"
		"DEVNAME=mmcblk1p1\0DEVTYPE=partition\0PARTN=1";
	static const char rm[] = "remove@/devices/.../block/mmcblk1\0ACTION=remove\0SUBSYSTEM=block\0"
		"DEVNAME=mmcblk1\0DEVTYPE=disk";
	static const char other[] = "add@/devices/.../block/mmcblk10\0ACTION=add\0SUBSYSTEM=block\0"
		"DEVNAME=mmcblk10\0DEVTYPE=disk";
	static const char mmc[] = "remove@/devices/.../mmc1/mmc1:aaaa\0ACTION=remove\0SUBSYSTEM=mmc\0"
		"MMC_TYPE=SD";
	static const char udev[] = "libudev\0\xfe\xed\xca\xfe" "ACTION=add";
	cs_uevent e;
	cs_config c;

	ck(cs_uevent_parse(add, sizeof add, &e) && cs_uevent_for(&e, "mmcblk1") == 1, "the disk's add is the card in");
	ck(cs_uevent_parse(rm, sizeof rm, &e) && cs_uevent_for(&e, "mmcblk1") == -1, "the disk's remove is the card out");
	ck(cs_uevent_parse(part, sizeof part, &e) && cs_uevent_for(&e, "mmcblk1") == 0, "a partition's event is not the disk's");
	ck(cs_uevent_parse(other, sizeof other, &e) && cs_uevent_for(&e, "mmcblk1") == 0, "mmcblk10 is not mmcblk1");
	ck(cs_uevent_parse(mmc, sizeof mmc, &e) && cs_uevent_for(&e, "mmcblk1") == 0, "the MMC bus's event is not the disk's");
	ck(!cs_uevent_parse(udev, sizeof udev, &e), "udev's own messages are not the kernel's");

	ck(cs_config_parse("# R36S\nDISK=mmcblk1\nSLOT=TF2\nCHECK_LOG=/mnt/SDCARD/x.txt\n", &c) &&
	   !strcmp(c.disk, "mmcblk1") && !strcmp(c.slot, "TF2") && !strcmp(c.check_log, "/mnt/SDCARD/x.txt"),
	   "the board's facts");
	ck(cs_config_parse("DISK=\"mmcblk1\"\nSLOT='TF2'\n", &c) && !strcmp(c.disk, "mmcblk1") && !strcmp(c.slot, "TF2"),
	   "values in quotes, as a shell file has them");
	ck(!cs_config_parse("SLOT=TF2\n", &c), "no DISK= is no start");
	ck(!cs_config_parse("DISK=../sda\nSLOT=TF2\n", &c), "a disk name is a name, never a path");
}

static void pick(void)
{
	cs_part c[3];
	bool ok[3] = { true, false, true };

	memset(c, 0, sizeof c);
	c[0].size = 100; c[1].size = 900; c[2].size = 500;
	ck(cs_pick(c, ok, 3) == 2, "the largest partition with a filesystem");
	ok[0] = ok[2] = false;
	ck(cs_pick(c, ok, 3) == -1, "none with a filesystem: no card to use");
}

/* The start's look: the disk's folder in sysfs is there before the disk can
 * be opened, and only an open says its partitions are read */
static void there(void)
{
	char dir[] = "/tmp/cardslot-check.XXXXXX", sys[64], dev[64];
	int fd;

	ck(mkdtemp(dir) != NULL, "a folder for the start's look");
	snprintf(sys, sizeof sys, "%s/sys", dir);
	snprintf(dev, sizeof dev, "%s/dev", dir);
	ck(!cs_disk_there(sys, dev), "no disk: no card");
	mkdir(sys, 0700);
	ck(!cs_disk_there(sys, dev), "a disk the kernel still adds: no card yet, its add is to come");
	fd = open(dev, O_CREAT | O_WRONLY | O_CLOEXEC, 0600);
	if (fd >= 0) close(fd);
	ck(cs_disk_there(sys, dev), "a disk that opens: a card, its partitions read");
	rmdir(sys);
	ck(!cs_disk_there(sys, dev), "the disk gone from sysfs: no card");
	unlink(dev);
	rmdir(dir);
}

/* ---- the machine, with stand-in system calls ---- */
static struct {
	bool find_ok, dirty;
	int mount_err, umount_err, pid;
	int checks_started, stopped, mounts, umounts, detached, repairs, rpid;
	char state[1024];
	int writes;
	long now;
} F;

static bool f_find(void *ctx, cs_part *out)
{
	(void)ctx;
	if (!F.find_ok) return false;
	memset(out, 0, sizeof *out);
	snprintf(out->dev, sizeof out->dev, "/dev/mmcblk1p1");
	out->size = 255869321216ULL;
	snprintf(out->fs.fs, sizeof out->fs.fs, "exfat");
	snprintf(out->fs.kind, sizeof out->fs.kind, "exFAT");
	snprintf(out->fs.label, sizeof out->fs.label, "GAMES");
	snprintf(out->fs.serial, sizeof out->fs.serial, "1A2B-3C4D");
	out->fs.dirty = F.dirty;
	return true;
}
static int f_check_start(void *ctx, const cs_part *p) { (void)ctx; (void)p; F.checks_started++; return F.pid; }
static int f_repair_start(void *ctx, const cs_part *p) { (void)ctx; (void)p; F.repairs++; return F.rpid; }
static void f_check_stop(void *ctx, int pid) { (void)ctx; (void)pid; F.stopped++; }
static int f_mount(void *ctx, const cs_part *p) { (void)ctx; (void)p; F.now += 40; if (!F.mount_err) F.mounts++; return F.mount_err; }
static int f_umount(void *ctx, bool detach) { (void)ctx; if (detach) { F.detached++; return 0; } if (!F.umount_err) F.umounts++; return F.umount_err; }
static void f_write(void *ctx, const char *text) { (void)ctx; snprintf(F.state, sizeof F.state, "%s", text); F.writes++; }
static long f_now(void *ctx) { (void)ctx; return F.now; }
static void f_log(void *ctx, const char *line) { (void)ctx; (void)line; }

static const cs_ops ops = { .find = f_find, .check_start = f_check_start, .repair_start = f_repair_start,
	.check_stop = f_check_stop, .mount = f_mount, .umount = f_umount, .write = f_write, .now_ms = f_now, .log = f_log };

static bool has(const char *line) { return strstr(F.state, line) != NULL; }

static void machine(void)
{
	cs_machine m;
	cs_config c;
	unsigned long seq;

	cs_config_parse("DISK=mmcblk1\nSLOT=TF2\n", &c);
	memset(&F, 0, sizeof F);
	F.find_ok = true;
	F.pid = 321;

	cs_start(&m, &ops, &c, false);
	ck(m.state == CS_ABSENT && has("state absent\n") && has("slot TF2\n") && has("dev \n"),
	   "a start with no card: absent, the slot named");
	cs_removed(&m);
	ck(F.writes == 1, "out when already out: nothing written");

	cs_added(&m);
	ck(m.state == CS_MOUNTED && F.mounts == 1 && !F.checks_started, "a clean card: mounted, not checked");
	ck(has("state mounted\n") && has("dev /dev/mmcblk1p1\n") && has("fs exfat\n") && has("kind exFAT\n") &&
	   has("label GAMES\n") && has("serial 1A2B-3C4D\n") && has("size 255869321216\n") && has("mount " CS_MOUNT "\n") &&
	   has("checked 0\n") && has("mount_ms 40\n"), "the state file says the card and its mount");
	seq = m.seq;
	cs_added(&m);
	ck(m.seq == seq && F.mounts == 1, "an add while it is in: nothing again");

	cs_request(&m, CS_REQ_EJECT);
	ck(m.state == CS_EJECTED && F.umounts == 1 && has("state ejected\n") && has("mount \n"), "Eject: unmounted, ejected");
	cs_removed(&m);
	ck(m.state == CS_ABSENT && F.detached == 0 && has("state absent\n") && has("serial \n"),
	   "pulled after Eject: absent, nothing left to unmount");

	F.dirty = true;
	cs_added(&m);
	ck(m.state == CS_CHECKING && F.checks_started == 1 && F.mounts == 1 && has("state checking\n"),
	   "a card not unmounted cleanly: checked first, not mounted");
	F.now += 2000;
	cs_check_done(&m, 999, 0);
	ck(m.state == CS_CHECKING, "another process's end is not the check's");
	cs_check_done(&m, 321, 1);
	ck(m.state == CS_MOUNTED && F.mounts == 2 && has("checked 1\n") && has("status 1\n") && has("check_ms 2000\n"),
	   "the check's end: mounted, its status and time said");

	cs_removed(&m);
	ck(m.state == CS_ABSENT && F.detached == 1 && has("state absent\n"), "pulled while mounted: the mount comes off at once");

	cs_added(&m);
	ck(m.state == CS_CHECKING, "checked again");
	cs_removed(&m);
	ck(m.state == CS_ABSENT && F.stopped == 1 && F.detached == 1, "pulled during its check: the check stopped");
	cs_check_done(&m, 321, 143);
	ck(m.state == CS_ABSENT, "...and its end changes nothing");

	cs_added(&m);
	cs_request(&m, CS_REQ_EJECT);
	ck(m.state == CS_CHECKING, "Eject during the check waits for its end");
	cs_check_done(&m, 321, 0);
	ck(m.state == CS_EJECTED && F.mounts == 2 && has("state ejected\n"), "...then the card is ejected, never mounted");
	cs_removed(&m);

	F.dirty = false;
	cs_added(&m);
	F.umount_err = EBUSY;
	cs_request(&m, CS_REQ_EJECT);
	ck(m.state == CS_MOUNTED && has("refused eject busy\n"), "Eject while a file is open: refused, busy, still mounted");
	F.umount_err = 0;
	cs_request(&m, CS_REQ_EJECT);
	ck(m.state == CS_EJECTED && !has("refused"), "Eject again once let go: ejected, the refusal gone");

	cs_request(&m, CS_REQ_HOLD);
	ck(m.state == CS_HELD && has("state held\n") && has("dev /dev/mmcblk1p1\n"), "Flash Drive's hold of an ejected card: held, its partition said");
	cs_request(&m, CS_REQ_RELEASE);
	ck(m.state == CS_MOUNTED && has("state mounted\n"), "its release: read again and mounted");
	cs_request(&m, CS_REQ_HOLD);
	ck(m.state == CS_HELD && F.umounts == 3, "a hold of a mounted card unmounts it");
	F.dirty = true;
	cs_request(&m, CS_REQ_RELEASE);
	ck(m.state == CS_CHECKING, "a card the computer left dirty is checked at its release");
	cs_check_done(&m, 321, 0);
	ck(m.state == CS_MOUNTED, "...then mounted");
	cs_request(&m, CS_REQ_RELEASE);
	ck(m.state == CS_MOUNTED, "a release of a card not held does nothing");
	cs_removed(&m);

	F.find_ok = false;
	cs_added(&m);
	ck(m.state == CS_UNREADABLE && has("state unreadable\n"), "a card with no exFAT, FAT or ext: unreadable");
	cs_request(&m, CS_REQ_HOLD);
	ck(m.state == CS_HELD, "...which Flash Drive can still lend to a computer");
	cs_removed(&m);
	cs_request(&m, CS_REQ_HOLD);
	ck(m.state == CS_ABSENT && has("refused hold absent\n"), "a hold with no card: refused");

	F.find_ok = true;
	F.dirty = false;
	F.mount_err = EINVAL;
	cs_added(&m);
	ck(m.state == CS_FAILED && has("state failed\n") && has("refused mount "), "a failed mount: failed, the kernel's reason said");
	F.mount_err = 0;
	cs_removed(&m);

	/* the asked repair */
	F.rpid = 555;
	cs_added(&m);
	ck(m.state == CS_MOUNTED && !has("repaired"), "a card read: no repair said");
	F.umount_err = EBUSY;
	cs_request(&m, CS_REQ_REPAIR);
	ck(m.state == CS_MOUNTED && has("refused repair busy\n") && !F.repairs, "a repair while a file is open: refused, nothing run");
	F.umount_err = 0;
	{
		int um = F.umounts, mo = F.mounts, ch = F.checks_started;

		cs_request(&m, CS_REQ_REPAIR);
		ck(m.state == CS_REPAIRING && F.repairs == 1 && F.umounts == um + 1 && has("state repairing\n"),
		   "a repair asked: unmounted first, then the repair runs");
		cs_request(&m, CS_REQ_EJECT);
		ck(m.state == CS_REPAIRING && has("refused eject repairing\n"), "Eject during the repair: refused");
		cs_check_done(&m, 999, 0);
		ck(m.state == CS_REPAIRING, "another process's end is not the repair's");
		cs_check_done(&m, 555, 1);
		ck(m.state == CS_REPAIRING && F.checks_started == ch + 1 && F.mounts == mo,
		   "the repair's end: a read-only check of what is left, still unmounted");
		cs_check_done(&m, 321, 0);
		ck(m.state == CS_MOUNTED && F.mounts == mo + 1 && has("repaired 1\nleft 0\n"),
		   "then mounted again, the repair's status and what is left said");
	}
	cs_request(&m, CS_REQ_REPAIR);
	cs_removed(&m);
	ck(m.state == CS_ABSENT && !has("repaired"), "pulled during a repair: the repair stopped, nothing said of it");
	F.find_ok = false;
	cs_added(&m);
	cs_request(&m, CS_REQ_REPAIR);
	ck(m.state == CS_UNREADABLE && has("refused repair unreadable\n") && F.repairs == 2,
	   "no filesystem it knows: no repair");
	cs_removed(&m);
	F.find_ok = true;
	F.mount_err = EINVAL;
	cs_added(&m);
	F.mount_err = 0;
	cs_request(&m, CS_REQ_REPAIR);
	ck(m.state == CS_REPAIRING, "a card whose mount failed can be repaired");
	cs_check_done(&m, 555, 0);
	cs_check_done(&m, 321, 0);
	ck(m.state == CS_MOUNTED && has("repaired 0\nleft 0\n"), "...and mounts after it");
	cs_removed(&m);

	/* A card a Mac indexed (2026-12-17, the stock R36S card): exFAT read
	 * from its first bytes, its mount refused by the kernel with EIO
	 * ("failed to load alloc-bitmap"). The state file says its filesystem
	 * with the failure, which is what the launcher offers Repair by; the
	 * repair from there unmounts nothing, runs, checks, mounts. */
	F.mount_err = EIO;
	cs_added(&m);
	ck(m.state == CS_FAILED && has("state failed\n") && has("fs exfat\n") && has("kind exFAT\n") &&
	   has("serial 1A2B-3C4D\n") && has("dev /dev/mmcblk1p1\n") && has("mount \n") &&
	   has("refused mount Input/output error\n") && !has("repaired"),
	   "a mount refused with EIO: failed, its filesystem and the kernel's error said");
	{
		int um = F.umounts, rp = F.repairs, ch = F.checks_started;

		cs_request(&m, CS_REQ_REPAIR);
		ck(m.state == CS_REPAIRING && F.umounts == um && F.repairs == rp + 1 && has("state repairing\n") &&
		   has("fs exfat\n"), "repair asked of it: nothing to unmount, the repair runs");
		cs_check_done(&m, 555, 1);
		ck(m.state == CS_REPAIRING && F.checks_started == ch + 1, "its end: the read-only check of what is left");
		cs_check_done(&m, 321, 4);
		ck(m.state == CS_FAILED && has("state failed\n") && has("repaired 1\nleft 4\n") &&
		   has("refused mount Input/output error\n"),
		   "its mount refused again after it: failed, both statuses and the kernel's error said");
		cs_request(&m, CS_REQ_REPAIR);
		ck(m.state == CS_REPAIRING && F.repairs == rp + 2, "...and it can be asked again");
		F.mount_err = 0;
		cs_check_done(&m, 555, 1);
		cs_check_done(&m, 321, 0);
		ck(m.state == CS_MOUNTED && has("state mounted\n") && has("repaired 1\nleft 0\n") && !has("refused"),
		   "mended: mounted, nothing left, no refusal");
	}
	cs_removed(&m);
	F.mount_err = EIO;
	cs_added(&m);
	F.rpid = -1;
	cs_request(&m, CS_REQ_REPAIR);
	ck(m.state == CS_FAILED && !has("repaired"), "a repair that cannot start: still failed, no repair said");
	F.rpid = 555;
	F.mount_err = 0;
	cs_removed(&m);
	ck(!strcmp(cs_fsck_repair_opt("exfat"), "-p") && !strcmp(cs_fsck_repair_opt("vfat"), "-a") &&
	   !strcmp(cs_fsck_repair_opt("ext4"), "-p"), "the asked repair's options, never a question");

	seq = m.seq;
	cs_added(&m);
	ck(m.seq == seq + 2, "each write counts one more (reading, then mounted)");
	cs_request(&m, "format");
	ck(m.state == CS_MOUNTED, "an unknown request changes nothing");
	{
		int was = F.umounts;

		cs_stop(&m);
		ck(F.umounts == was + 1, "a stop unmounts the card");
	}
	{
		int was = F.detached;

		F.umount_err = EBUSY;
		cs_stop(&m);
		ck(F.detached == was + 1, "...and detaches it when a file is still open");
	}
}

int main(int argc, char **argv)
{
	if (argc != 2) {
		fprintf(stderr, "usage: cardslot-check FIXTURES_DIR\n");
		return 2;
	}
	fixtures(argv[1]);
	uevents();
	pick();
	there();
	machine();
	printf("cardslot: %d checks, %d failed\n", checks, fails);
	return fails ? 1 : 0;
}
