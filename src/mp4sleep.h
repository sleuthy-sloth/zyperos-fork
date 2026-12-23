/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_MP4SLEEP_H
#define ZYPEROS_MP4SLEEP_H

#include <stdbool.h>

/* MP4's Sleep Timer (DESIGN.md 11.92, the Music Player lab): the music
 * pauses by itself after 15, 30 or 60 minutes, or where the song that plays
 * ends. Paused, not stopped: the song is where it was the next day, and
 * Auto Off turns the handheld off from there as it does with any paused
 * music.
 *
 * A timed one counts on the clock from when it is set, whatever plays or
 * does not. End of Song waits for the song that plays: it is due in the
 * song's last SLP_TAIL_S, so the next one is never heard, and a song
 * changed by hand (Next, another one played) is the song it waits for from
 * then on. Either is off once it is due, and is not kept across a restart.
 *
 * Pure, the clock and the song given: tools/mp4sleep-check.c holds it. */

typedef enum { SLP_OFF, SLP_15, SLP_30, SLP_60, SLP_SONG, SLP_KINDS } slp_kind;

/* How near its end a song is paused by End of Song: more than the time
 * between two looks at it, less than anyone hears as cut */
#define SLP_TAIL_S 0.35

typedef struct {
	slp_kind kind;
	unsigned until_ms;     /* a timed one: when it is due */
} slp_timer;

/* The minutes of a kind: 0 for Off and End of Song */
int  slp_minutes(slp_kind k);
void slp_set(slp_timer *s, slp_kind k, unsigned now_ms);
/* True once, when the music is to pause: `playing` with the song `at_s` of
 * `len_s` seconds in (0 length: not known, so no end to wait for). The
 * timer is off from then on. A timed one due with nothing playing just
 * goes off. */
bool slp_due(slp_timer *s, unsigned now_ms, bool playing, double at_s, double len_s);
/* The whole minutes a timed one has left, rounded up; 0 for the others */
int  slp_left_min(const slp_timer *s, unsigned now_ms);

#endif
