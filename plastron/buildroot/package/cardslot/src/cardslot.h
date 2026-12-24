/* SPDX-License-Identifier: GPL-3.0-or-later */
/* cardslot: the second card slot's one owner (the R36S's TF2).
 *
 * A handheld with a second card slot runs cardslot from init, with respawn.
 * It alone finds the card, checks it after a power cut, mounts it, unmounts
 * it when it is pulled out or ejected, and lends it to usbdrive. ZyperOS
 * reads what it did from one file and asks it for Eject on a FIFO; usbdrive
 * holds the card the same way. Nothing else mounts or unmounts the slot.
 *
 * The board's facts are in /etc/default/cardslot, one "KEY=value" a line
 * (the board's rootfs overlay):
 *   DISK=mmcblk1          the slot's disk, as the kernel names it (the
 *                         device tree's mmc1 alias fixes the number)
 *   SLOT=TF2              the slot's name as printed on the handheld; the
 *                         launcher's profile says the same (slot2_name)
 *   CHECK_LOG=...         where a check's report goes, on the system card
 *
 * The card's events are the kernel's own: the slot's card-detect pin makes
 * the MMC core add or remove the disk, and the block layer sends "add" for
 * the disk only once its partitions are in sysfs, then one for each
 * partition (block/genhd.c's device_add_disk), and "remove" when it goes.
 * cardslot listens on NETLINK_KOBJECT_UEVENT and looks at sysfs once at its
 * start, for a card that was in before it ran; that look opens the disk, so
 * a partition table still being read is waited for (card.h's cs_disk_there).
 *
 * The card: the largest partition (or the whole disk, with no partition
 * table) whose filesystem is exFAT, FAT (12, 16 or 32) or ext2/3/4, read
 * from its own first bytes. It is checked first when it was not unmounted
 * cleanly (exFAT's VolumeDirty, FAT's dirty bit, ext's state or a journal
 * to replay): fsck.exfat -n, fsck.fat -n or e2fsck -n, read only, at the
 * lowest CPU and I/O priority, never holding the start. The second card is
 * never repaired here: its check only reports (card.c says why). Then it is mounted at
 * CS_MOUNT with noatime (exFAT and FAT as UTF-8 names), and nodev and
 * nosuid: an ext4 card from another system can hold device nodes (one with
 * the system card's numbers would be the system card, raw) and set-user-ID
 * programs, and nothing on it is ever either here. Its programs run, as the
 * system card's do: a port on it starts its own game (with noexec, a port
 * there ended at once with 126, "cannot execute").
 */
#ifndef CARDSLOT_H
#define CARDSLOT_H

/* Where the card is mounted, on every handheld with a second slot */
#define CS_MOUNT "/mnt/SDCARD2"
/* cardslot's folder (0700, root's), its state file and its FIFO */
#define CS_RUN   "/run/cardslot"
#define CS_STATE CS_RUN "/state"
#define CS_CTL   CS_RUN "/ctl"
#define CS_DEFAULT "/etc/default/cardslot"

/* The state file: written whole (state.new, then a rename), so a reader
 * never sees half of it, and an inotify watch on CS_RUN sees one IN_MOVED_TO
 * for each change. One "key value" a line, the value to the line's end;
 * a key a reader does not know is skipped, and one it knows but does not
 * find has its empty value:
 *
 *   seq 12                one more at each write since cardslot started
 *   state mounted         one of the CS_STATE_* words below
 *   slot TF2              SLOT= of the board's facts
 *   disk mmcblk1
 *   dev /dev/mmcblk1p1    the partition it uses (absent: empty)
 *   fs exfat              exfat, vfat or ext4 (what mount(2) is given)
 *   kind exFAT            what a person reads: exFAT, FAT32, FAT16, FAT12,
 *                         ext2, ext3, ext4
 *   label GAMES           the filesystem's label, UTF-8, control
 *                         characters left out; empty for none
 *   serial 1A2B-3C4D      the filesystem's serial (exFAT and FAT: the
 *                         volume serial as blkid prints it; ext: the UUID),
 *                         which tells one card from another
 *   size 255869321216     the partition's size in bytes
 *   mount /mnt/SDCARD2    while mounted
 *   checked 1             a check ran at this card's last read
 *   status 0              the check's exit status (fsck's own numbers)
 *   check_ms 2410         how long the check took
 *   mount_ms 41           how long the mount took
 *   repaired 1            the asked repair's exit status (fsck's own
 *                         numbers), after a "repair" request; absent before
 *   left 0                the read-only check's status right after that
 *                         repair: 0, nothing is wrong now; above 0, some is
 *   refused eject busy    only after a request that could not be done:
 *                         the request and why (busy: a program has a file
 *                         open on the card)
 */
#define CS_STATE_ABSENT     "absent"     /* no card in the slot */
#define CS_STATE_READING    "reading"    /* a card in, its first bytes being read */
#define CS_STATE_CHECKING   "checking"   /* its check after a power cut runs */
#define CS_STATE_MOUNTED    "mounted"    /* at CS_MOUNT, ready */
#define CS_STATE_EJECTED    "ejected"    /* unmounted by Eject; still in the slot */
#define CS_STATE_HELD       "held"       /* unmounted and lent to usbdrive */
#define CS_STATE_UNREADABLE "unreadable" /* no exFAT, FAT or ext partition on it */
#define CS_STATE_FAILED     "failed"     /* the mount failed (the kernel's error in `refused`) */
#define CS_STATE_REPAIRING  "repairing"  /* unmounted, the asked repair and its check run */

/* The FIFO: a request is one word and a newline, written in one write(2).
 * The answer is the state file.
 *   eject     unmount it, so it can leave the slot safely: "ejected", or
 *             "refused eject busy" if a program still has a file open on it
 *             (ZyperOS lets go of the card first). An eject during a check
 *             waits for the check's end, and the card is then not mounted.
 *   hold      the same, for usbdrive: "held". Nothing mounts it until
 *   release   usbdrive gives it back: it is read again (and checked, if the
 *             computer left it dirty) and mounted.
 *   repair    the person's asked repair (never a start's): unmount it
 *             ("refused repair busy" if a file is open on it), run
 *             fsck.exfat -p, fsck.fat -a or e2fsck -p, then a read-only
 *             check of what is left, then mount it again: "repairing", then
 *             "mounted" with `repaired` and `left`. Only for a card it has
 *             a filesystem for (mounted, ejected or failed).
 * A card pulled out and put back in is read again whatever was asked. */
#define CS_REQ_EJECT   "eject"
#define CS_REQ_HOLD    "hold"
#define CS_REQ_RELEASE "release"
#define CS_REQ_REPAIR  "repair"

#endif
