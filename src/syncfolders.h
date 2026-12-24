/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SYNCFOLDERS_H
#define ZYPEROS_SYNCFOLDERS_H

/* The folders Sync shares, as other devices see them (DESIGN.md 11.83; my
 * pick: A Folder per System). Each is a plain Syncthing
 * folder, so any Syncthing peer can take it: a phone, a computer, another
 * handheld's system that ships Syncthing, each putting a system's saves
 * where its own emulator looks.
 *
 *   Saves         a folder a system, <card>/Saves/<its Roms folder>
 *                 ("Game Boy Advance"), with each of its games' battery
 *                 saves (<game>.srm, .rtc); and each folder a core keeps
 *                 of its own in Saves/ (PSP's SAVEDATA is in Saves/PSP,
 *                 the PSP's own; fbneo, mame2003-plus, reicast, openbor),
 *                 as it is. A system's folder is made the first time Sync
 *                 has one of its saves; the save the card had in Saves/
 *                 itself stays there as it was (src/syncsaves.h).
 *   States        one folder, "ZyperOS States": the card's
 *                 .userdata/shared/.zyperos, a folder a system inside, as
 *                 it is. A state carries Diatom's header (DIATOMST, the
 *                 core and its version) and loads only in the core that
 *                 made it, so these are ZyperOS's; "ZyperOS Cores.txt"
 *                 beside them says which cores each system has. The
 *                 library's database and the undo slot are not in it.
 *   Lists         "ZyperOS Lists": each handheld's Favorites and Play Time
 *                 (src/synclists.h)
 *   Settings      "ZyperOS Settings": each handheld's settings of the
 *                 groups on (src/syncgroups.h)
 *   Cheats        "Cheats": the card's Cheats folder, with Game Options
 *   Private       "ZyperOS Wi-Fi and Accounts", only while that group is on
 *   BIOS          "Bios": the card's Bios/ folder, its own rules: no
 *                 delete from another device taken (ignoreDelete), and no
 *                 watcher or rescan of Syncthing's own, since Sync scans it
 *                 once its ignore lines are right (src/syncbios.h)
 *
 * Every one keeps older copies: Syncthing's Staggered File Versioning, 30
 * days (.stversions), since a delete or a change on one device is a delete
 * or a change on every one (my pick: Thinning Out, 30 Days). The card is
 * exFAT: no permissions, and times kept to 2 s.
 *
 * No SDL and no system calls: tools/sync-check.c holds the plan. */

#include <stdbool.h>
#include <stddef.h>

#include "syncgroups.h"

#define SYNCFOLDERS_MAX   96
#define SYNCFOLDERS_ID    96
#define SYNCFOLDERS_PATH  512
/* Thirty days of older copies, kept staggered */
#define SYNCFOLDERS_KEEP_S (30L * 24 * 3600)
/* The free space each folder keeps, and Syncthing's database (its
 * minDiskFree and minHomeDiskFree, in MB, never in percent): room for what
 * Sync writes, its database (index-v2, a few MB for a card's saves and
 * states) and the largest state a core makes coming in as a temporary file
 * (a PSP's or a Dreamcast's, tens of MB), with margin. Syncthing's own 1%
 * is 1.2 GB of a 118 GB card: on a full game card with 720 MB free it
 * refused to scan any folder at all. */
#define SYNCFOLDERS_MIN_FREE_MB 64
/* What Sync writes beside a file before it renames it in (src/syncfile.h):
 * never sent */
#define SYNCFOLDERS_IGNORE_TMP "*.zyperos-new"

typedef struct {
	char id[SYNCFOLDERS_ID];        /* "zyperos-saves-game-boy-advance" */
	char label[SYNCFOLDERS_ID];     /* what a peer shows: "Game Boy Advance" */
	char path[SYNCFOLDERS_PATH];
	sync_group group;
} sync_folder;

/* Where Sync's own folders are on the card */
typedef struct {
	const char *card;        /* P_CARD: Saves/ and Cheats/ */
	const char *shared;      /* P_SHARED: .zyperos/ and sync/ */
} syncfolders_card;

/* The folders the core keeps of its own in Saves/ (not a system's) */
extern const char *const SYNCFOLDERS_CORE_DIRS[];

/* A Roms folder's name as a folder ID's end: lower case, a dash for every
 * run of anything but a letter or a digit ("Game Boy Advance" ->
 * "game-boy-advance"); false when nothing is left */
bool syncfolders_slug(const char *name, char *out, size_t n);

/* The plan for the groups on in `mask`: `systems` the Roms folders that
 * have a folder in Saves/ (`nsys`), `cores` the core folders there
 * (`ncores`); how many, into `out` (SYNCFOLDERS_MAX) */
int syncfolders_plan(const syncfolders_card *c, unsigned mask, const char *const *systems, int nsys,
                     const char *const *cores, int ncores, sync_folder *out);

/* Which group a folder ID is Sync's for (SG_COUNT: not one of Sync's) */
sync_group syncfolders_group_of(const char *id);

/* The folder as Syncthing's REST API takes it (PUT /rest/config/folders/
 * <id>), shared with this handheld (`self`) and `peers`, JSON into `out`;
 * false when it does not fit */
bool syncfolders_json(const sync_folder *f, const char *self, const char *const *peers, int npeers,
                      char *out, size_t n);

/* What PPSSPP builds for the handheld it runs on, its shader caches, in the
 * folder it keeps the PSP's saves in: made again at any start, different on
 * every device, so two handhelds only made conflict copies of them */
#define SYNCFOLDERS_IGNORE_PSP "/SYSTEM/CACHE"

/* The folder's ignore lines (POST /rest/db/ignores), as JSON's
 * {"ignore": [...]} into `out`, before the other lines of `have` (the
 * .stignore there now, NULL with none), which stay; false for the BIOS
 * folder, whose lines Sync writes itself (src/syncbios.h) */
bool syncfolders_ignores_json(const sync_folder *f, const char *have, char *out, size_t n);

/* Whether `have` holds every ignore line the folder needs: a folder shared
 * by an older version lacks the ones added since. True for the BIOS folder */
bool syncfolders_ignores_right(const sync_folder *f, const char *have);

/* A JSON string's inside for `s`, quotes not included */
bool syncfolders_json_str(const char *s, char *out, size_t n);

#endif
