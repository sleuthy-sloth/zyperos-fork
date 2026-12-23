/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_MUSIC_SCREEN_H
#define ZYPEROS_MUSIC_SCREEN_H

#include "lyrrun.h"
#include "app.h"

/* MP4's music pages (src/music_screen.c, DESIGN.md 11.92) */

/* The Library, MP4's first page on a card with music: `now` opens straight
 * onto Now Playing when something plays or is paused. How MP4 was left. */
mp4_exit music_library(app *a, bool now);

/* Album `al`'s page: its cover and its songs, in the order they play */
mp4_exit music_album_page(app *a, int al);

/* Up Next, under Now Playing's tape (Down there): the songs that will
 * play, to jump in and to take out of */
mp4_exit music_up_next(app *a);
/* The details of the song playing, over what `under` draws (X on Now
 * Playing) */
mp4_exit music_more_now(app *a, void (*under)(app *a, void *ctx), void *ctx);

/* Lyrics, over Now Playing's tape (Up there): the song's words, the line
 * that is sung in the middle where they have times */
mp4_exit music_lyrics(app *a);
/* MENU > Get Lyrics: the words of the songs that have none, asked of LRCLIB
 * and written beside each song (src/lyrrun.h), behind a panel that counts
 * them; B stops it */
void music_lyrics_get(app *a);
/* Get Lyrics' three halves for a run that is not that screen's (Downloads'
 * music lane, src/musicdl.h): the songs to ask about (the caller's to
 * free; NULL none), with the list of the songs asked about lately opened;
 * what a step settled (a song with no words remembered, the Lyrics page
 * told of words that came); and the end, the list kept and let go */
lyrrun_job *music_lyrics_jobs(int *count);
void music_lyrics_took(const lyrrun_status *st);
void music_lyrics_end(bool asked_any);
/* Get Lyrics' own panel is open, with its run or about to start it: the lane
 * starts no run of its own under it (there is one run, src/lyrrun.h) */
bool music_lyrics_panel(void);
/* MENU > Downloads' Music row: Album Art and Get Lyrics in a list, each
 * its own run (DESIGN.md 11.53) */
void music_downloads(app *a);
/* Each poll (mp4_poll): a song that started is put in the record of what was
 * played, for Recently Played and Most Played (src/mp4plays.h) */
void music_heard(void);
/* The Sleep Timer (src/mp4sleep.h): its step, each frame from mp4_poll,
 * which pauses what plays when it is due; a turn of its row, round either
 * way; and the row's value: Off, the minutes left, End of Song */
void music_sleep_step(void);
void music_sleep_turn(int d);
const char *music_sleep_text(void);

/* For --shot: one frame of the page `page` ("library", "artists", "songs",
 * "artist", "album"), `arg` its artist or album, the cursor on `row` */
void music_shot(app *a, const char *page, int arg, int row);

#endif
