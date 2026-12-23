/* SPDX-License-Identifier: GPL-3.0-or-later */
/* See drive.h. */
#include "drive.h"

#include <stdio.h>
#include <string.h>

bool drv_may_export(bool mounted, int holders, bool taken)
{
	return !mounted && holders == 0 && !taken;
}

static void wait_start(drv_wait *w, unsigned now)
{
	if (w->started) return;
	w->started = true;
	w->start = now;
	w->had_file = false;
	w->configured = false;
	w->awake = false;
	w->unpowered = 0;
}

/* What ends a look whatever tells the cable: POWER, then the computer's
 * eject. DRV_STAY for neither. */
static drv_end wait_ends(drv_wait *w, bool lun_file, bool configured, bool power)
{
	if (power) return DRV_POWER;
	if (lun_file) w->had_file = true;
	if (configured) w->configured = true;
	/* Ejected: the file it had is gone (the computer's SCSI eject clears
	 * a removable LUN's file) */
	if (w->had_file && !lun_file) return DRV_EJECTED;
	return DRV_STAY;
}

/* Exported and nobody took it: a charger, or a cable that only charges */
static drv_end wait_nohost(const drv_wait *w, unsigned now)
{
	return !w->configured && now - w->start >= DRV_NOHOST_MS ? DRV_NOHOST : DRV_STAY;
}

drv_end drv_wait_step(drv_wait *w, bool vbus, bool lun_file, bool configured, bool power,
                      unsigned now)
{
	drv_end e;

	wait_start(w, now);
	if ((e = wait_ends(w, lun_file, configured, power)) != DRV_STAY) return e;
	/* The cable out: no power in, for a while (a moment's dip is not it) */
	if (!vbus) {
		if (!w->unpowered) w->unpowered = now ? now : 1;
		if (now - w->unpowered >= DRV_UNPLUG_MS) return DRV_UNPLUGGED;
	} else {
		w->unpowered = 0;
	}
	return wait_nohost(w, now);
}

drv_end drv_wait_bus(drv_wait *w, bool suspended, bool lun_file, bool configured, bool power,
                     unsigned now)
{
	drv_end e;

	wait_start(w, now);
	if ((e = wait_ends(w, lun_file, configured, power)) != DRV_STAY) return e;
	/* The computer has the drive and drives its bus */
	if (configured && !suspended) w->awake = true;
	/* and let it go since: the cable out, or the computer asleep */
	if (w->awake && suspended) return DRV_SUSPENDED;
	return wait_nohost(w, now);
}

bool drv_copying(bool sure, bool wrote, unsigned now, unsigned last_write, unsigned long dirty_kb)
{
	if (!sure) return true;
	if (dirty_kb > DRV_DIRTY_KB) return true;
	return wrote && now - last_write < DRV_ASK_MS;
}

bool drv_parse_dirty(const char *m, unsigned long *kb)
{
	const char *d = strstr(m, "\nDirty:");

	if (!d && !strncmp(m, "Dirty:", 6)) d = m - 1;
	return d && sscanf(d + 1, "Dirty: %lu", kb) == 1;
}

int drv_bright_line(char *out, size_t cap, int level, int max)
{
	return snprintf(out, cap, "level brightness %d %d", level, max);
}

drv_act drv_key(drv_keys *k, int key, bool down, bool copying)
{
	if (key == DRV_K_FN) {
		k->fn = down;
		return DRV_A_NONE;
	}
	if (!down) return DRV_A_NONE;
	switch (key) {
	case DRV_K_VOLUP:
	case DRV_K_VOLDN: {
		int to = k->level + (key == DRV_K_VOLUP ? 1 : -1);

		/* Volume alone does nothing here: there is no sound */
		if (!k->fn || to < 0 || to > k->max) return DRV_A_NONE;
		k->level = to;
		return DRV_A_BRIGHT;
	}
	case DRV_K_B:
		if (k->asking) {
			k->asking = false;
			return DRV_A_KEEP;
		}
		if (copying) {
			k->asking = true;
			return DRV_A_ASK;
		}
		return DRV_A_EJECT;
	case DRV_K_A:
		if (!k->asking) return DRV_A_NONE;
		k->asking = false;
		return DRV_A_EJECT;
	default:
		return DRV_A_NONE;
	}
}
