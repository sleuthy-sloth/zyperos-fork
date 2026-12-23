/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_IMMICHUP_H
#define ZYPEROS_IMMICHUP_H

/* What of the card is in Immich, and what is not (DESIGN.md 11.68, "The
 * backup"): the list on the card, .album/backup.txt, and the screenshots and
 * recordings that are not in it. No network and no SDL: src/immichd.c sends,
 * and tools/immich-check.c holds this (make check-immich).
 *
 * The list's first line says whose it is: "immich <account id> <address>".
 * The account's id decides, since a home server's address can change under
 * it; the address is there to be read. Then a line a file, "<SHA-1>\t<its
 * size>.<its time>\t<path from the card's root>", once the server has it and
 * it is in its album. The queue is every screenshot and recording with no
 * line, so nothing has to be kept of what waits. A path can come again with
 * another picture in it (OpenBOR takes the first free number, and a clock can
 * go back), so a line is a file's only while its size and its time are the
 * file's too; one that only looks other is known by its SHA-1, and is not
 * sent twice.
 *
 * A line is written after the server said yes, and at the list's end. A
 * power-off before it leaves a file the server has and the list has not: the
 * next run asks the server by the file's SHA-1, is told that it has it, and
 * writes the line. A power-off in the middle of a line leaves half of one,
 * which is no line, and the next write takes it off first. */
#include <stdbool.h>
#include <stddef.h>

#define IMMUP_LIST ".album/backup.txt"

typedef struct immup_list immup_list;
typedef enum {
	IMMUP_NEW,        /* no list on this card */
	IMMUP_OURS,       /* this account's */
	IMMUP_OTHER,      /* another account's: left as it is, and not used */
	IMMUP_UNREAD      /* there is one, and the card would not give it: nothing is written over it */
} immup_whose;

/* The card's list, read for the account `user`; *l is the caller's to free
 * (immup_free), NULL with no memory. IMMUP_NEW gives an empty one. */
immup_whose immup_read(const char *card, const char *user, immup_list **l);
void immup_free(immup_list *l);
/* A list of this account's begun, in place of any other */
bool immup_begin(const char *card, const char *user, const char *url);

bool immup_has(const immup_list *l, const char *path);
/* A file of the same bytes is in the list, under whatever name */
bool immup_has_sha(const immup_list *l, const char *sha);
/* The lines of `n` files written at the list's end, on the card when it
 * returns; false when the card would not have them. immup_note puts one in
 * the list in memory, where a frame can ask for it at once. */
typedef struct {
	char path[256];       /* from the card's root, as src/album.h's */
	long when;            /* as src/shotname.h keeps a time */
	char sha[41];
	long size;            /* and its own time, in seconds: which file the path is */
	long mtime;
} immup_file;
bool immup_add(const char *card, const immup_file *f, int n);
void immup_note(immup_list *l, const immup_file *f);

/* A file the backup takes, by its path from the card's root: a screenshot
 * (Screenshots/<a folder>/<game> <time>.png) or a recording (the same name,
 * .mp4), or OpenBOR's own shot. Its game's part and its time (0 for
 * OpenBOR's, whose name has none); either may be NULL. */
bool immup_takes(const char *path, char *game, size_t n, long *when);
/* The folder it is in: "SNES"; "" for OpenBOR's */
void immup_folder(const char *path, char *out, size_t n);

/* Every file it takes that is not in `l`, the oldest first, into *out (the
 * caller's to free); how many, -1 with no memory. A path of the list with
 * another file in it now waits too, and immup_has says no to it after. */
int immup_waiting(const char *card, immup_list *l, immup_file **out);

/* A file's SHA-1, in hex; false when it cannot be read whole, or `stop`
 * says so */
bool immup_sha(const char *path, char out[41], bool (*stop)(void *), void *ctx);

#endif
