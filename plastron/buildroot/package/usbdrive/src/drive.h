/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * usbdrive's rules: the GKD Pixel 2's card as a USB drive (ZyperOS's
 * Computer Connected > USB Drive), so any computer opens it with no driver
 * (a Windows 10 player met File Transfer's "no driver" hint, 2026-11-11).
 *
 * The games partition is where ZyperOS itself lives, and two that write it
 * at once - the handheld and the computer - wreck it. So it is never
 * exported while mounted, and never mounted while exported:
 *
 *   prepare  ZyperOS has left (launch.sh hands over to usbdrive). What
 *            still holds the card is stopped, the card is synced and
 *            unmounted. Still mounted after that, or the kernel still has it
 *            in use: FAILED, nothing exported, and the card stays as it was
 *            (fail closed).
 *   exported The partition is the computer's (configfs f_mass_storage,
 *            in NCM's place in the gadget), and with a second card lent its
 *            partition too, a second LUN (luns.h). It ends when the computer
 *            has ejected every drive (a LUN's file goes empty at its eject,
 *            and none has one any more), the cable comes
 *            out (no power in for DRV_UNPLUG_MS; on a port that reads no
 *            power coming in, the gadget's bus suspended after the computer
 *            had it awake: drv_wait_bus), or POWER is pressed.
 *   return   Un-exported; checked if the computer left it dirty (datapart's
 *            repair) and mounted again; ZyperOS starts again (launch.sh), or
 *            for POWER the handheld turns off, the card un-exported first.
 *
 * Pure: no files, no clock of its own. tests/drive-check.c holds it.
 */
#ifndef USBDRIVE_DRIVE_H
#define USBDRIVE_DRIVE_H

#include <stdbool.h>
#include <stddef.h>

#define DRV_UNPLUG_MS 1500u    /* no power in this long: the cable is out */
#define DRV_NOHOST_MS 60000u   /* exported, and no computer took it: given up */

/* May the partition be exported now: unmounted, nothing holds it, and the
 * kernel says no file system has it, in any mount namespace (`taken`: an
 * exclusive open of it was refused) */
bool drv_may_export(bool mounted, int holders, bool taken);

/* Why the export ended */
typedef enum {
	DRV_STAY,        /* still the computer's */
	DRV_EJECTED,     /* the computer ejected it */
	DRV_UNPLUGGED,   /* the cable came out */
	DRV_POWER,       /* POWER: un-export, then off */
	DRV_NOHOST,      /* no computer took it (a charger, a cable for power only) */
	DRV_PIXEL,       /* ejected from the handheld (B): the medium taken away first */
	DRV_SUSPENDED,   /* the computer let the bus go: the cable out, or the computer asleep */
} drv_end;

typedef struct {
	bool     started;
	unsigned start;       /* exported at */
	bool     had_file;    /* the LUN had the partition: what an eject clears */
	bool     configured;  /* a computer configured the gadget */
	bool     awake;       /* and drove its bus, not suspended (drv_wait_bus) */
	unsigned unpowered;   /* since when no power comes in, 0 for power */
} drv_wait;

/* One look while exported: power in (VBUS), a LUN's file still set (any
 * LUN's: luns_any_file), the gadget configured by a computer, POWER pressed */
drv_end drv_wait_step(drv_wait *w, bool vbus, bool lun_file, bool configured, bool power,
                      unsigned now);

/* The same look on a port that reads no power coming in (the R36S's, a USB
 * host by default: hostport.h), where the cable's end is the gadget's bus
 * suspended (its "suspended") in place of power: the controller says so 3 ms
 * after the bus goes idle, which a cable pulled out leaves it. Once the
 * computer configured the drive and drove the bus (not suspended), a
 * suspended bus ends it at once, DRV_SUSPENDED. No wait: the gadget is told
 * of the suspend once, and nothing it can read tells a cable pulled out from
 * a computer gone to sleep, which ends it too. A bus suspended before the
 * computer had it awake is not it. */
drv_end drv_wait_bus(drv_wait *w, bool suspended, bool lun_file, bool configured, bool power,
                     unsigned now);

/* The handheld's own buttons on the page (2026-11-11). The brightness chord
 * is the launcher's: FUNCTION (MENU) held, a volume key, one rung of the
 * same ladder a press. B ejects from the handheld, as the computer's eject
 * would end it; if the computer wrote to the card in the last DRV_ASK_MS
 * (it may still be copying, its cache not yet on the card) it asks first,
 * A to eject anyway, B to keep it; and whenever it cannot tell, it asks. POWER is not here: it is the computer's
 * end of the export, drv_wait_step's. */
#define DRV_ASK_MS 5000u

enum { DRV_K_FN, DRV_K_VOLUP, DRV_K_VOLDN, DRV_K_A, DRV_K_B };
typedef enum {
	DRV_A_NONE,
	DRV_A_BRIGHT,   /* the level changed: set it and show the bar */
	DRV_A_ASK,      /* show the question */
	DRV_A_KEEP,     /* the question answered no: back to the page */
	DRV_A_EJECT,    /* eject from the handheld */
} drv_act;

typedef struct {
	bool fn;        /* FUNCTION held */
	bool asking;    /* the question is up */
	int  level;     /* the brightness rung */
	int  max;       /* the top rung */
} drv_keys;

/* A button down or up; `copying` whether the computer may still be copying
 * (drv_copying) */
drv_act drv_key(drv_keys *k, int key, bool down, bool copying);

/* A new rung on the side lights too (plastron's gauge, package/gauge/src/
 * lights.h), as ZyperOS shows its own brightness chord there (its
 * src/sidelights.c, side_lights_level_line): "level brightness RUNG TOP".
 * snprintf's answer. */
int drv_bright_line(char *out, size_t cap, int level, int max);

/* May the computer still be copying, so B asks first. Fails safe: whenever
 * the handheld cannot tell (`sure` false: the gadget thread's own counters
 * could not be read), it may be. Else: it wrote in the last DRV_ASK_MS, or
 * more than DRV_DIRTY_KB of what it wrote is not on the card yet (the
 * kernel's page cache, /proc/meminfo's Dirty). */
#define DRV_DIRTY_KB 1024u
bool drv_copying(bool sure, bool wrote, unsigned now, unsigned last_write, unsigned long dirty_kb);

/* /proc/meminfo's Dirty, in kB; false when it is not there */
bool drv_parse_dirty(const char *meminfo, unsigned long *kb);

#endif
