/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_MP4SONGS_H
#define ZYPEROS_MP4SONGS_H

#include <stdbool.h>

#include "mp4index.h"
#include "mp4lib.h"

/* MP4's music as its pages browse it (DESIGN.md 11.92): the songs, the
 * artists and each album's songs in the order they play, from the card's
 * folders (src/mp4lib.h) and what the tags say (src/mp4index.h).
 *
 * THE FOLDERS ARE THE LIBRARY AND THE TAGS DRESS IT. An album is still a
 * folder, as on the shelf, and a song still a file in it; the index gives a
 * song its title, its number and its length, an album its year, and says who
 * an album is by. A song the index does not have (not read yet, or a file
 * with no tags) keeps its file's name and its folder's artist, so a card
 * with no tags at all browses as it always did, and no page waits for the
 * index.
 *
 * Who an album is by: the album artist its songs' tags agree on; failing
 * that the artist they agree on; failing that the folder it is in. Singles
 * is no record, so each of its songs is by its own tag's artist, and an
 * artist can have songs and no album.
 *
 * Music only: books and videos keep their shelves. Pure: built from the two
 * structures and nothing else, so tools/mp4songs-check.c can hand it a
 * library and look. Its strings are the library's and the index's: build it
 * again when either is read again. */

typedef struct {
	int         track;     /* its place in ml_lib.tracks */
	int         album;     /* its album there */
	const char *title;     /* the tag's, else the file's name */
	const char *artist;    /* who it is by: its tag's, else its album's artist; "" none */
	int         ms;        /* how long it plays; 0 not known */
	int         no, disc;  /* 0 none */
} ms_song;

typedef struct {
	int  artist;           /* the artist it is filed under; -1 for one that is not music's */
	int  year;             /* 0 not known */
	int  ms;               /* its songs together; 0 unless every one's is known */
	int  first, n;         /* its songs: ms_lib.order[first..], in the order they play */
} ms_album;

typedef struct {
	const char *name;
	int  first, n;         /* its albums: ms_lib.albums_of[first..], oldest first */
	int  nsongs;           /* its albums' songs, and Singles' that are by it */
} ms_artist;

typedef struct {
	ms_song   *songs;    int nsongs;      /* music's songs, album by album */
	int       *az;                        /* nsongs: songs by title */
	int       *order;                     /* nsongs: songs in each album's playing order */
	ms_album  *albums;   int nalbums;     /* one for each of ml_lib.albums */
	ms_artist *artists;  int nartists;    /* by name */
	int       *albums_of;                 /* the artists' albums, ml_lib album each */
	long long  total_ms;                  /* every song's length that is known: past an int's on a card of some 9,000 songs */
	char      *names;                     /* the artists' names */
} ms_lib;

/* Build `out` from the library and the index (`ix` may be NULL or empty).
 * False when there was no memory; `out` is then empty. */
bool ms_build(const ml_lib *l, const mi_index *ix, ms_lib *out);
void ms_free(ms_lib *m);

/* The songs by `artist`, into `out` (at most `max`): its albums' in order,
 * then Singles' by it, by title. Returns how many. */
int ms_songs_by(const ml_lib *l, const ms_lib *m, int artist, int *out, int max);

/* The letter a name is filed under, for L1 and R1's jump: its first letter
 * as a capital, "#" for a digit or a sign, and a character past ASCII as it
 * is. `out` takes 5 bytes. */
void ms_initial(const char *name, char out[5]);

#endif
