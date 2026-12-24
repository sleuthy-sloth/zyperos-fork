/* SPDX-License-Identifier: GPL-3.0-or-later */
/* See card.h. The on-disk places are the filesystems' own specifications:
 * exFAT, Microsoft's exFAT File System Specification (the main boot sector,
 * 3.1; the volume label directory entry, 7.3); FAT, Microsoft's FAT
 * specification (the BPB, 3.1-3.3; the cluster count that tells FAT12, 16
 * and 32 apart, 3.5; FAT[1]'s clean bit, 4.2) and Linux's fs/fat/inode.c
 * (the boot sector's state byte, FAT_STATE_DIRTY, set while mounted);
 * ext2/3/4, the kernel's Documentation/filesystems/ext4/super.rst. */
#include "card.h"
#include "cardslot.h"

#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static unsigned le16(const unsigned char *p) { return p[0] | (unsigned)p[1] << 8; }
static uint32_t le32(const unsigned char *p)
{
	return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* One code point as UTF-8 into out at *at, if it fits whole */
static void utf8_put(char *out, size_t n, size_t *at, uint32_t c)
{
	char b[4];
	size_t k;

	if (c < 0x20 || c == 0x7f) return;   /* control characters left out */
	if (c < 0x80) { b[0] = (char)c; k = 1; }
	else if (c < 0x800) { b[0] = (char)(0xc0 | c >> 6); b[1] = (char)(0x80 | (c & 0x3f)); k = 2; }
	else { b[0] = (char)(0xe0 | c >> 12); b[1] = (char)(0x80 | (c >> 6 & 0x3f)); b[2] = (char)(0x80 | (c & 0x3f)); k = 3; }
	if (*at + k >= n) return;
	memcpy(out + *at, b, k);
	*at += k;
	out[*at] = 0;
}

/* A label of `len` single bytes, trailing spaces taken off; ASCII kept, a
 * byte over 0x7f (a code page's letter) left out, as it says nothing sure */
static void label_bytes(char *out, size_t n, const unsigned char *p, size_t len)
{
	size_t at = 0;

	out[0] = 0;
	while (len && (p[len - 1] == ' ' || !p[len - 1])) len--;
	for (size_t i = 0; i < len; i++)
		if (p[i] < 0x80) utf8_put(out, n, &at, p[i]);
}

/* exFAT's: the main boot sector, then the volume label entry (type 0x83)
 * among the root directory's first entries */
static bool probe_exfat(cs_read_fn rd, void *ctx, const unsigned char *b, cs_fs *o)
{
	unsigned bps = b[108], spc = b[109];
	uint32_t heap = le32(b + 88), root = le32(b + 96), serial = le32(b + 100);
	unsigned char dir[4096];
	unsigned long long at;

	if (memcmp(b + 3, "EXFAT   ", 8) || le16(b + 510) != 0xaa55) return false;
	if (bps < 9 || bps > 12 || spc > 25 - bps || root < 2) return false;
	snprintf(o->fs, sizeof o->fs, "exfat");
	snprintf(o->kind, sizeof o->kind, "exFAT");
	snprintf(o->serial, sizeof o->serial, "%04X-%04X", serial >> 16, serial & 0xffff);
	o->dirty = (le16(b + 106) & 2) != 0;   /* VolumeFlags' VolumeDirty */
	at = ((unsigned long long)heap + ((unsigned long long)(root - 2) << spc)) << bps;
	if (rd(ctx, at, dir, sizeof dir)) {
		size_t at8 = 0;

		for (size_t e = 0; e < sizeof dir; e += 32) {
			if (!dir[e]) break;                 /* the directory's end */
			if (dir[e] != 0x83) continue;       /* the volume label, in use */
			for (unsigned i = 0; i < dir[e + 1] && i < 11; i++) {
				uint32_t c = le16(dir + e + 2 + 2 * i);

				if (c >= 0xd800 && c < 0xdc00 && i + 1 < dir[e + 1] && i + 1 < 11) {
					uint32_t lo = le16(dir + e + 4 + 2 * i);

					if (lo >= 0xdc00 && lo < 0xe000) {
						c = 0x10000 + ((c - 0xd800) << 10) + (lo - 0xdc00);
						i++;
						{
							char b4[4] = { (char)(0xf0 | c >> 18), (char)(0x80 | (c >> 12 & 0x3f)),
							               (char)(0x80 | (c >> 6 & 0x3f)), (char)(0x80 | (c & 0x3f)) };

							if (at8 + 4 < sizeof o->label) {
								memcpy(o->label + at8, b4, 4);
								at8 += 4;
								o->label[at8] = 0;
							}
						}
						continue;
					}
				}
				if (c >= 0xd800 && c < 0xe000) continue;   /* half a pair alone */
				utf8_put(o->label, sizeof o->label, &at8, c);
			}
			break;
		}
	}
	return true;
}

/* FAT12/16/32's: the BPB, the type by the cluster count, the label from the
 * root directory's volume entry (what Windows changes) or else the BPB's */
static bool probe_fat(cs_read_fn rd, void *ctx, const unsigned char *b, unsigned long long size, cs_fs *o)
{
	unsigned bps = le16(b + 11), spc = b[13], rsvd = le16(b + 14), nfats = b[16];
	unsigned rootent = le16(b + 17), media = b[21];
	uint32_t fatsz = le16(b + 22) ? le16(b + 22) : le32(b + 36);
	uint32_t tot = le16(b + 19) ? le16(b + 19) : le32(b + 32);
	uint32_t rootsec, meta, clusters;
	const unsigned char *ext;
	unsigned char fat1[8], dir[4096];
	unsigned long long dir_at;
	int bits;

	if (le16(b + 510) != 0xaa55 || !memcmp(b + 3, "EXFAT   ", 8)) return false;
	if (bps != 512 && bps != 1024 && bps != 2048 && bps != 4096) return false;
	if (!spc || (spc & (spc - 1)) || !rsvd || !nfats || !fatsz || !tot) return false;
	if (media != 0xf0 && media < 0xf8) return false;
	if ((unsigned long long)tot * bps > size) return false;
	rootsec = (rootent * 32 + bps - 1) / bps;
	meta = rsvd + nfats * fatsz + rootsec;
	if (meta >= tot) return false;
	clusters = (tot - meta) / spc;
	bits = clusters < 4085 ? 12 : clusters < 65525 ? 16 : 32;
	if ((bits == 32) != (le16(b + 22) == 0 && rootent == 0)) return false;
	ext = b + (bits == 32 ? 64 : 36);   /* drive number, state, signature, serial, label */
	snprintf(o->fs, sizeof o->fs, "vfat");
	snprintf(o->kind, sizeof o->kind, "FAT%d", bits);
	if (ext[2] == 0x29 || ext[2] == 0x28) {
		uint32_t serial = le32(ext + 3);

		snprintf(o->serial, sizeof o->serial, "%04X-%04X", serial >> 16, serial & 0xffff);
		if (ext[2] == 0x29) {
			label_bytes(o->label, sizeof o->label, ext + 7, 11);
			if (!strcmp(o->label, "NO NAME")) o->label[0] = 0;
		}
	}
	/* Linux marks the boot sector while mounted (bit 0 of the state byte);
	 * Windows clears FAT[1]'s clean-shutdown bit (FAT16 0x8000, FAT32
	 * 0x08000000); FAT12 has no such bit */
	o->dirty = (ext[1] & 1) != 0;
	if (bits != 12 && rd(ctx, (unsigned long long)rsvd * bps, fat1, sizeof fat1)) {
		if (bits == 16 && !(le16(fat1 + 2) & 0x8000)) o->dirty = true;
		if (bits == 32 && !(le32(fat1 + 4) & 0x08000000u)) o->dirty = true;
	}
	if (bits == 32)
		dir_at = ((unsigned long long)(rsvd + nfats * fatsz) + (unsigned long long)(le32(b + 44) - 2) * spc) * bps;
	else
		dir_at = (unsigned long long)(rsvd + nfats * fatsz) * bps;
	if (rd(ctx, dir_at, dir, sizeof dir)) {
		for (size_t e = 0; e < sizeof dir; e += 32) {
			if (!dir[e]) break;
			if (dir[e] == 0xe5 || (dir[e + 11] & 0x3f) == 0x0f) continue;   /* deleted, a long name */
			if ((dir[e + 11] & 0x18) == 0x08) {   /* the volume label, not a folder */
				label_bytes(o->label, sizeof o->label, dir + e, 11);
				break;
			}
		}
	}
	return true;
}

/* ext2/3/4's superblock, 1024 bytes in */
static bool probe_ext(cs_read_fn rd, void *ctx, cs_fs *o)
{
	unsigned char s[256];
	uint32_t compat, incompat, ro;
	unsigned state;
	static const char hex[] = "0123456789abcdef";
	size_t at = 0;

	if (!rd(ctx, 1024, s, sizeof s) || le16(s + 56) != 0xef53) return false;
	compat = le32(s + 92);
	incompat = le32(s + 96);
	ro = le32(s + 100);
	if (incompat & 0x8) return false;   /* JOURNAL_DEV: another one's journal */
	state = le16(s + 58);
	snprintf(o->fs, sizeof o->fs, "ext4");   /* ext4 mounts all three */
	/* as blkid tells them: ext4's features, else a journal is ext3 */
	if ((incompat & (0x40 | 0x80 | 0x200)) || (ro & (0x8 | 0x10 | 0x20 | 0x40 | 0x400)))
		snprintf(o->kind, sizeof o->kind, "ext4");
	else
		snprintf(o->kind, sizeof o->kind, (compat & 0x4) ? "ext3" : "ext2");
	for (int i = 0; i < 16; i++) {
		if (i == 4 || i == 6 || i == 8 || i == 10) o->serial[at++] = '-';
		o->serial[at++] = hex[s[104 + i] >> 4];
		o->serial[at++] = hex[s[104 + i] & 15];
	}
	o->serial[at] = 0;
	{
		size_t len = strnlen((const char *)s + 120, 16), k = 0;

		/* UTF-8 as it is, control characters left out */
		for (size_t i = 0; i < len && k + 1 < sizeof o->label; i++)
			if (s[120 + i] >= 0x20 && s[120 + i] != 0x7f) o->label[k++] = (char)s[120 + i];
		o->label[k] = 0;
	}
	/* not VALID, ERROR, or a journal to replay (RECOVER, set while mounted) */
	o->dirty = !(state & 1) || (state & 2) || (incompat & 0x4);
	return true;
}

bool cs_probe(cs_read_fn rd, void *ctx, unsigned long long size, cs_fs *o)
{
	unsigned char b[512];

	memset(o, 0, sizeof *o);
	if (size < 4096 || !rd(ctx, 0, b, sizeof b)) return false;
	if (probe_exfat(rd, ctx, b, o)) return true;
	memset(o, 0, sizeof *o);
	if (probe_fat(rd, ctx, b, size, o)) return true;
	memset(o, 0, sizeof *o);
	if (probe_ext(rd, ctx, o)) return true;
	memset(o, 0, sizeof *o);
	return false;
}

const char *cs_fsck_prog(const char *fs)
{
	return !strcmp(fs, "exfat") ? "fsck.exfat" : !strcmp(fs, "vfat") ? "fsck.fat" : "e2fsck";
}

/* Read only, for all three: the second card is another system's or a
 * computer's, and the person decides what is changed on it, not a start.
 * A repair can cost files: on a stock R36S card (2026-12-11) fsck.exfat -n
 * found, besides folders whose clusters the bitmap calls free (which -p
 * mends in the bitmap alone, tests/live.sh), a file sharing its clusters
 * with another, which -p cuts to 0 bytes (exfatprogs' repair.c,
 * ER_FILE_DUPLICATED_CLUS), and entries it deletes (ER_DE_UNKNOWN); fsck.fat
 * -a and e2fsck -p cut and delete in the same way. So the check only says
 * what it finds (the report on the system card), the kernel replays an ext
 * journal at the mount itself, and a repair is a step the person asks for. */
const char *cs_fsck_opt(const char *fs)
{
	(void)fs;
	return "-n";
}

const char *cs_fsck_repair_opt(const char *fs)
{
	return !strcmp(fs, "vfat") ? "-a" : "-p";
}

const char *cs_mount_data(const char *fs)
{
	return !strcmp(fs, "exfat") ? "iocharset=utf8" : !strcmp(fs, "vfat") ? "utf8" : "";
}

bool cs_uevent_parse(const char *buf, size_t n, cs_uevent *e)
{
	size_t at;

	memset(e, 0, sizeof *e);
	if (n < 8 || !memcmp(buf, "libudev", 7) || !memchr(buf, '@', n)) return false;
	at = strnlen(buf, n) + 1;
	while (at < n) {
		const char *kv = buf + at;
		size_t len = strnlen(kv, n - at);
		const char *eq = memchr(kv, '=', len);

		if (eq) {
			size_t kl = (size_t)(eq - kv), vl = len - kl - 1;
			char *dst = NULL;
			size_t cap = 0;

			if (kl == 6 && !memcmp(kv, "ACTION", 6)) { dst = e->action; cap = sizeof e->action; }
			else if (kl == 9 && !memcmp(kv, "SUBSYSTEM", 9)) { dst = e->subsystem; cap = sizeof e->subsystem; }
			else if (kl == 7 && !memcmp(kv, "DEVNAME", 7)) { dst = e->devname; cap = sizeof e->devname; }
			else if (kl == 7 && !memcmp(kv, "DEVTYPE", 7)) { dst = e->devtype; cap = sizeof e->devtype; }
			if (dst && vl < cap) {
				memcpy(dst, eq + 1, vl);
				dst[vl] = 0;
			}
		}
		at += len + 1;
	}
	return *e->action != 0;
}

int cs_uevent_for(const cs_uevent *e, const char *disk)
{
	if (strcmp(e->subsystem, "block") || strcmp(e->devtype, "disk") || strcmp(e->devname, disk)) return 0;
	if (!strcmp(e->action, "add")) return 1;
	if (!strcmp(e->action, "remove")) return -1;
	return 0;
}

bool cs_config_parse(const char *text, cs_config *c)
{
	memset(c, 0, sizeof *c);
	while (text && *text) {
		const char *eol = strchr(text, '\n');
		size_t len = eol ? (size_t)(eol - text) : strlen(text);
		const char *eq = memchr(text, '=', len);

		if (*text != '#' && eq) {
			size_t kl = (size_t)(eq - text), vl = len - kl - 1;
			const char *v = eq + 1;
			char *dst = NULL;
			size_t cap = 0;

			/* a value in quotes, as a shell file has it */
			if (vl >= 2 && (v[0] == '"' || v[0] == '\'') && v[vl - 1] == v[0]) { v++; vl -= 2; }
			if (kl == 4 && !memcmp(text, "DISK", 4)) { dst = c->disk; cap = sizeof c->disk; }
			else if (kl == 4 && !memcmp(text, "SLOT", 4)) { dst = c->slot; cap = sizeof c->slot; }
			else if (kl == 9 && !memcmp(text, "CHECK_LOG", 9)) { dst = c->check_log; cap = sizeof c->check_log; }
			if (dst && vl < cap) {
				memcpy(dst, v, vl);
				dst[vl] = 0;
			}
		}
		text = eol ? eol + 1 : text + len;
	}
	/* a disk's name only: it goes into /dev and /sys paths */
	for (const char *p = c->disk; *p; p++)
		if (!((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9'))) return false;
	return *c->disk && *c->slot;
}

bool cs_disk_there(const char *sys, const char *dev)
{
	int fd;

	if (access(sys, F_OK)) return false;
	fd = open(dev, O_RDONLY | O_CLOEXEC);
	if (fd < 0) return errno != ENXIO && errno != ENOENT;
	close(fd);
	return true;
}

int cs_pick(const cs_part *c, const bool *ok, int n)
{
	int best = -1;

	for (int i = 0; i < n; i++)
		if (ok[i] && (best < 0 || c[i].size > c[best].size)) best = i;
	return best;
}

const char *cs_state_name(cs_state_word w)
{
	static const char *const names[] = { CS_STATE_ABSENT, CS_STATE_READING, CS_STATE_CHECKING,
	                                     CS_STATE_MOUNTED, CS_STATE_EJECTED, CS_STATE_HELD,
	                                     CS_STATE_UNREADABLE, CS_STATE_FAILED, CS_STATE_REPAIRING };

	return (unsigned)w < sizeof names / sizeof names[0] ? names[w] : CS_STATE_ABSENT;
}

int cs_state_text(const cs_machine *m, char *out, size_t n)
{
	const cs_part *p = &m->part;
	bool card = m->have_part && m->state != CS_ABSENT;
	int w = snprintf(out, n,
		"seq %lu\nstate %s\nslot %s\ndisk %s\ndev %s\nfs %s\nkind %s\nlabel %s\nserial %s\n"
		"size %llu\nmount %s\nchecked %d\nstatus %d\ncheck_ms %ld\nmount_ms %ld\n",
		m->seq, cs_state_name(m->state), m->cfg.slot, m->cfg.disk,
		card ? p->dev : "", card ? p->fs.fs : "", card ? p->fs.kind : "",
		card ? p->fs.label : "", card ? p->fs.serial : "", card ? p->size : 0ULL,
		m->state == CS_MOUNTED ? CS_MOUNT : "", m->checked, m->status, m->check_ms, m->mount_ms);

	if (w >= 0 && (size_t)w < n && m->repaired >= 0)
		w += snprintf(out + w, n - (size_t)w, "repaired %d\nleft %d\n", m->repaired, m->left);
	if (w >= 0 && (size_t)w < n && *m->refused)
		w += snprintf(out + w, n - (size_t)w, "refused %s\n", m->refused);
	return w;
}

static void say(cs_machine *m, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void say(cs_machine *m, const char *fmt, ...)
{
	char line[192];
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(line, sizeof line, fmt, ap);
	va_end(ap);
	m->ops->log(m->ops->ctx, line);
}

static void publish(cs_machine *m)
{
	char text[1024];

	m->seq++;
	cs_state_text(m, text, sizeof text);
	m->ops->write(m->ops->ctx, text);
}

static void mount_now(cs_machine *m)
{
	long t0 = m->ops->now_ms(m->ops->ctx);
	int err = m->ops->mount(m->ops->ctx, &m->part);

	m->mount_ms = m->ops->now_ms(m->ops->ctx) - t0;
	if (err) {
		m->state = CS_FAILED;
		snprintf(m->refused, sizeof m->refused, "mount %s", strerror(err));
		say(m, "mount of %s failed: %s", m->part.dev, strerror(err));
	} else {
		m->state = CS_MOUNTED;
		say(m, "%s mounted in %ld ms", m->part.dev, m->mount_ms);
	}
}

/* The card read now: its partition, its check if it needs one, its mount */
static void read_card(cs_machine *m)
{
	m->want_eject = m->want_hold = false;
	m->checked = false;
	m->status = 0;
	m->check_ms = m->mount_ms = 0;
	m->refused[0] = 0;
	m->repaired = m->left = -1;
	m->repair_pid = 0;
	m->repair_checking = false;
	m->state = CS_READING;
	m->have_part = false;
	publish(m);
	if (!m->ops->find(m->ops->ctx, &m->part)) {
		m->state = CS_UNREADABLE;
		say(m, "no exFAT, FAT or ext filesystem on %s", m->cfg.disk);
		publish(m);
		return;
	}
	m->have_part = true;
	say(m, "%s found: %s", m->part.dev, m->part.fs.kind);
	if (m->part.fs.dirty) {
		m->check_t0 = m->ops->now_ms(m->ops->ctx);
		m->check_pid = m->ops->check_start(m->ops->ctx, &m->part);
		if (m->check_pid > 0) {
			m->state = CS_CHECKING;
			say(m, "%s was not unmounted cleanly; checking it (process %d)", m->part.dev, m->check_pid);
			publish(m);
			return;
		}
		/* no fsck could start: the kernel's own reading of it, as a card
		 * from before the check is read */
		say(m, "the check of %s could not start", m->part.dev);
	}
	mount_now(m);
	publish(m);
}

void cs_start(cs_machine *m, const cs_ops *ops, const cs_config *cfg, bool present)
{
	memset(m, 0, sizeof *m);
	m->ops = ops;
	m->cfg = *cfg;
	m->state = CS_ABSENT;
	m->repaired = m->left = -1;
	if (present) read_card(m);
	else publish(m);
}

void cs_added(cs_machine *m)
{
	if (m->state != CS_ABSENT) return;   /* already read (the start's look saw it) */
	read_card(m);
}

void cs_removed(cs_machine *m)
{
	if (m->state == CS_ABSENT) return;
	if (m->state == CS_CHECKING && m->check_pid > 0) m->ops->check_stop(m->ops->ctx, m->check_pid);
	if (m->state == CS_REPAIRING && m->repair_pid > 0) m->ops->check_stop(m->ops->ctx, m->repair_pid);
	m->check_pid = m->repair_pid = 0;
	m->repair_checking = false;
	m->repaired = m->left = -1;
	/* the device is gone: the mount comes off now, and its last user's
	 * close ends it (the kernel's way for a removed disk) */
	if (m->state == CS_MOUNTED) m->ops->umount(m->ops->ctx, true);
	say(m, "%s out", m->cfg.slot);
	memset(&m->part, 0, sizeof m->part);
	m->have_part = false;
	m->want_eject = m->want_hold = false;
	m->checked = false;
	m->status = 0;
	m->check_ms = m->mount_ms = 0;
	m->refused[0] = 0;
	m->state = CS_ABSENT;
	publish(m);
}

/* The asked repair's process ended: its follow-up read-only check, then the
 * mount */
static void repair_done(cs_machine *m, int pid, int status)
{
	if (!m->repair_checking) {
		m->repaired = status;
		m->repair_pid = 0;
		say(m, "repair of %s finished with status %d; checking what is left", m->part.dev, status);
		m->check_t0 = m->ops->now_ms(m->ops->ctx);
		m->check_pid = m->ops->check_start(m->ops->ctx, &m->part);
		if (m->check_pid > 0) {
			m->repair_checking = true;
			return;
		}
		m->left = -1;
	} else {
		if (pid != m->check_pid) return;
		m->check_pid = 0;
		m->left = status;
		m->repair_checking = false;
		say(m, "after the repair, the check says %d", status);
	}
	mount_now(m);
	publish(m);
}

void cs_check_done(cs_machine *m, int pid, int status)
{
	if (m->state == CS_REPAIRING) {
		if ((!m->repair_checking && pid == m->repair_pid) || (m->repair_checking && pid == m->check_pid))
			repair_done(m, pid, status);
		return;
	}
	if (m->state != CS_CHECKING || pid != m->check_pid) return;
	m->check_pid = 0;
	m->checked = true;
	m->status = status;
	m->check_ms = m->ops->now_ms(m->ops->ctx) - m->check_t0;
	say(m, "check finished with status %d after %ld ms", status, m->check_ms);
	if (m->want_hold) m->state = CS_HELD;
	else if (m->want_eject) m->state = CS_EJECTED;
	else mount_now(m);
	m->want_eject = m->want_hold = false;
	publish(m);
}

/* Unmount for eject or hold: the new state, or the refusal */
static void let_go(cs_machine *m, cs_state_word to, const char *req)
{
	m->refused[0] = 0;
	if (m->state == CS_MOUNTED) {
		int err = m->ops->umount(m->ops->ctx, false);

		if (err) {
			snprintf(m->refused, sizeof m->refused, "%s %s", req, err == EBUSY ? "busy" : strerror(err));
			say(m, "%s refused: %s", req, m->refused);
			publish(m);
			return;
		}
	}
	m->state = to;
	say(m, "%s done", req);
	publish(m);
}

void cs_request(cs_machine *m, const char *word)
{
	if (m->state == CS_REPAIRING &&
	    (!strcmp(word, CS_REQ_EJECT) || !strcmp(word, CS_REQ_HOLD) || !strcmp(word, CS_REQ_REPAIR))) {
		/* the person waits for the repair they asked for: nothing else
		 * takes the card meanwhile */
		snprintf(m->refused, sizeof m->refused, "%s repairing", word);
		publish(m);
		return;
	}
	if (!strcmp(word, CS_REQ_REPAIR)) {
		if (!m->have_part || (m->state != CS_MOUNTED && m->state != CS_EJECTED && m->state != CS_FAILED)) {
			snprintf(m->refused, sizeof m->refused, "repair %s", cs_state_name(m->state));
			publish(m);
			return;
		}
		m->refused[0] = 0;
		if (m->state == CS_MOUNTED) {
			int err = m->ops->umount(m->ops->ctx, false);

			if (err) {
				snprintf(m->refused, sizeof m->refused, "repair %s", err == EBUSY ? "busy" : strerror(err));
				say(m, "repair refused: %s", m->refused);
				publish(m);
				return;
			}
		}
		m->repaired = m->left = -1;
		m->repair_checking = false;
		m->check_t0 = m->ops->now_ms(m->ops->ctx);
		m->repair_pid = m->ops->repair_start(m->ops->ctx, &m->part);
		if (m->repair_pid <= 0) {
			m->repair_pid = 0;
			snprintf(m->refused, sizeof m->refused, "repair could not start");
			mount_now(m);
			publish(m);
			return;
		}
		m->state = CS_REPAIRING;
		say(m, "repair of %s asked; %s %s", m->part.dev, cs_fsck_prog(m->part.fs.fs),
		    cs_fsck_repair_opt(m->part.fs.fs));
		publish(m);
		return;
	}
	if (!strcmp(word, CS_REQ_EJECT)) {
		if (m->state == CS_CHECKING) { m->want_eject = true; return; }
		if (m->state == CS_MOUNTED) let_go(m, CS_EJECTED, word);
		else if (m->state == CS_EJECTED) publish(m);
		return;
	}
	if (!strcmp(word, CS_REQ_HOLD)) {
		if (m->state == CS_CHECKING) { m->want_hold = true; return; }
		/* a card the handheld cannot read can still go to a computer */
		if (m->state == CS_MOUNTED || m->state == CS_EJECTED || m->state == CS_UNREADABLE ||
		    m->state == CS_FAILED || m->state == CS_HELD)
			let_go(m, CS_HELD, word);
		else {
			snprintf(m->refused, sizeof m->refused, "hold %s", cs_state_name(m->state));
			publish(m);
		}
		return;
	}
	if (!strcmp(word, CS_REQ_RELEASE)) {
		if (m->state == CS_HELD) read_card(m);
		return;
	}
	say(m, "unknown request \"%s\"", word);
}

void cs_stop(cs_machine *m)
{
	if (m->state == CS_MOUNTED && m->ops->umount(m->ops->ctx, false))
		m->ops->umount(m->ops->ctx, true);
}
