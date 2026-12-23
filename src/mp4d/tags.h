/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef MP4D_TAGS_H
#define MP4D_TAGS_H

#include <stddef.h>

/* Who a folder of tracks is by, from their tags, for the launcher to file an
 * album that sits straight in Music/ under its artist (Eric's call,
 * 2026-10-05).
 *
 * The album artist when the tracks that carry one all agree, which is how a
 * rip is tagged (TPE2 filled, TPE1 empty - see snapshot in mp4d.c); failing
 * that, the artist when every track has one and they all agree, so a mix of
 * many artists answers nothing rather than its first track's. "" when there
 * is no clear answer, and the album stays where it is.
 *
 * Here because FFmpeg already reads ID3, MP4 atoms, FLAC blocks and Vorbis
 * comments, as cover.c says. A file counts when FFmpeg finds an audio stream
 * in it, so a cover.jpg beside the tracks has no say.
 *
 * Returns how many tracks were read, or -1 when the folder could not be. */
int tags_folder_artist(const char *dir, char *out, size_t n);

/* How long the tracks in a folder play together, in seconds, from their
 * headers (FFmpeg's duration, its stream probed where the header has none):
 * MP4's tape shows the album's length as a C-cassette's number, 46, 60 or
 * 90 (src/mp4look.h, mp4t_tape_no). 0 when none could be read. */
double tags_folder_length(const char *dir);

/* One song's tags, for the music index (index.h, src/mp4index.h): what its
 * file says of itself, "" and 0 where it says nothing. `date` is the tag as
 * written ("2021-03-05"); `lyrics` whether the file carries its words (an
 * ID3 USLT frame, an MP4 lyrics atom, a Vorbis LYRICS or UNSYNCEDLYRICS
 * comment). `ms` from the header, the stream probed where the header has
 * none, as tags_folder_length. */
typedef struct {
	char title[256], artist[256], album_artist[256], album[256], genre[128];
	char track[32], disc[32], date[64];
	int  ms;
	int  lyrics;
} tags_song;

/* 1 read; 0 the file has no sound in it, so it is no song; -1 it could not
 * be opened */
int tags_of_song(const char *path, tags_song *out);

/* The words a song carries in its tags (what tags_song's `lyrics` says is
 * there), written to `file` as they are, for MP4's Lyrics page
 * (src/lyrics.h reads them): through a temporary name and a rename, so the
 * launcher never reads half of them. 1 written, 0 the song carries none, -1
 * the song could not be read or the file not written. */
int tags_lyrics_to(const char *path, const char *file);

#endif
