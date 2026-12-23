/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_IMMICHCACHE_H
#define ZYPEROS_IMMICHCACHE_H

/* Immich's pictures kept on the handheld (DESIGN.md 11.68, "The photos"):
 * each that Album has shown, small for its tile and larger for the viewer,
 * so one seen before shows at once and with no network. Files in one folder
 * of the handheld's userdata, album/immich/, never in a synced one:
 *
 *   <id>.jpg          the small one, IMC_SMALL a side
 *   <id>-l.jpg        the larger one, as the server gave it (1440 a side)
 *   <list>.list       what a list held when it was last read (src/immichpics.c)
 *
 * 200 MB in all: IMC_CAP for the pictures, and of it IMC_LARGE_CAP for the
 * larger ones, and the rest for IMC_LISTS lists of IMC_LIST_MAX photos. Past
 * either, the picture seen least recently goes first. And never the player's
 * own room: a card is left what a recording leaves it (src/recproto.h,
 * RECP_MIN_FREE), so with less free there is less kept, and where that is
 * under IMC_LEAST nothing is. A name is made from an id's
 * sixteen bytes and nothing else, so no server can choose where a file goes;
 * a file with any other name does not stay.
 *
 * Every call but imc_open, imc_put, imc_room, imc_clear and the lists' reads
 * memory alone, so a frame may ask. No SDL and no network: tools/immich-check.c holds it. */
#include "immich.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define IMC_CAP       (189LL * 1000 * 1000)
#define IMC_LARGE_CAP (60LL * 1000 * 1000)
#define IMC_SMALL     384
/* Under this there is no point: a page's pictures would push each other out
 * and be asked for again, for ever */
#define IMC_LEAST     (16LL * 1000 * 1000)
#define IMC_LISTS     32         /* the lists kept, the newest */
#define IMC_LIST_MAX  5000       /* the photos of one, its newest: 64 bytes each */

/* The folder read, and made if it is not there: a worker's, since it can
 * hold thousands of files. False when there can be no such folder. */
bool imc_open(const char *root, long long cap, long long large_cap);
bool imc_ready(void);
void imc_close(void);

bool imc_has(const uint8_t id[16], bool large);
/* Where its file is, or goes */
void imc_path(const uint8_t id[16], bool large, char *out, size_t n);
/* Before a file is asked for: whether the card has the room for any, the
 * least recently seen gone where it has less than it had */
bool imc_room(void);
/* tools/immich-check.c's card: how much is free at `dir`, -1 for not known,
 * and the least. NULL for the real one. */
void imc_card(long long (*left)(const char *dir), long long least);
/* Its file landed there: counted, and room made for it */
void imc_put(const uint8_t id[16], bool large);
/* It is on the screen. Told to the card once a day at most, as the file's
 * own time, when the page closes (imc_close). */
void imc_seen(const uint8_t id[16]);
/* What it all takes now, and how many small ones */
long long imc_bytes(int *smalls);

/* A list as it was last read: its name (letters, digits and "-"), and its
 * photos. imc_list_load's are the caller's to free; -1 for none. */
bool imc_list_save(const char *name, const imm_photo *p, int n);
int  imc_list_load(const char *name, imm_photo **out);
bool imc_albums_save(const imm_album *a, int n);
int  imc_albums_load(imm_album *out, int max);

/* Everything in the folder removed, and the folder: Disconnect */
void imc_clear(const char *root);

#endif
