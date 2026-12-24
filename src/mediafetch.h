/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_MEDIAFETCH_H
#define ZYPEROS_MEDIAFETCH_H

#include <stdbool.h>
#include <sys/stat.h>

#include "artsrc.h"

/* What the sources offer for one game, for its Cover and Video page
 * (DESIGN.md 11.34), fetched without blocking a frame: one mf_step a frame,
 * each starting a request or polling the one in flight, as art_step does.
 *
 * THE ORDER, my call on 2026-11-09: libretro first, because it needs no
 * account and answers at once, so the page has pictures in a second; then
 * ScreenScraper, whose lookup can take most of a minute; then SteamGridDB.
 * Every source is asked once a page; each one's answers are appended in its
 * own order (art_of's regions for ScreenScraper), so a tile never moves.
 *
 * ONE REQUEST AT A TIME: net.c has one async slot. Between the sources'
 * requests, and after them, what the page asks for comes first: the whole
 * picture for Look Closer or Use as Cover, then a video, then the small
 * copies of the tiles on screen (mf_want). Nothing is aborted to make room;
 * the request in flight finishes first.
 *
 * SCREENSCRAPER'S QUOTA: the lookup is one request, and each picture of
 * theirs is one more, so only the tiles the page shows are fetched small
 * (mf_want), and a whole picture only when it is looked at. libretro's
 * pictures need no account and come whole with the source's answer.
 *
 * Every file lands in MF_DIR, in RAM on the handheld, and goes with
 * mf_end; Use as Cover copies one onto the card (mf_use). */

#ifndef MF_DIR
#define MF_DIR "/tmp/zyperos-media"
#endif

#define MF_MAX       14        /* the most tiles one game is offered */
#define MF_THUMB_PX  256       /* ScreenScraper's small copy, at most */
#define MF_FULL_PX   512       /* and the whole, at the shelf's largest (artshrink.c) */
#define MF_SG_MAX    3         /* SteamGridDB's covers taken */
#define MF_URL       640
#define MF_PATH      600

/* A source's state, for the Found heading's "Asking ..." and the lines
 * under "Nothing found." */
typedef enum {
	MFQ_WAIT,       /* not asked yet */
	MFQ_ASKING,
	MFQ_DONE,       /* answered with pictures */
	MFQ_NONE,       /* answered with none: no match */
	MFQ_UNKNOWN,    /* ScreenScraper: not a game they know */
	MFQ_OFF,        /* no account or no key: one to link */
	MFQ_NOT_HERE,   /* it has nothing for this system, whoever asks: ports */
	MFQ_NO_ANSWER,  /* no answer, or refused */
} mf_qstate;

typedef enum { MFT_NONE, MFT_COMING, MFT_HAVE, MFT_FAILED } mf_tstate;

typedef struct {
	art_source as;              /* where it is from, what it is */
	char       thumb_url[MF_URL], full_url[MF_URL];   /* credentials: never logged */
	char       thumb[MF_PATH], full[MF_PATH];         /* the files, once they are here */
	mf_tstate  thumb_st, full_st;
} mf_cand;

typedef struct {
	mf_cand   c[MF_MAX];
	int       n;
	mf_qstate q[AS_SOURCES];
	bool      offline;          /* begun with no network: nothing is asked */
	/* ScreenScraper's video snap for the game, once its lookup is in */
	bool      video_offer;
	long      video_size;       /* bytes, 0 when their reply did not say */
	/* A video coming: its bytes so far; done 1 when it arrived, -1 not */
	bool      video_coming;
	long      video_got;
	int       video_done;
} mf_state;

/* The game: its console's folder, its file as the shelf names it, its name
 * as its cover is named, the shelf's extensions, and where its folder is.
 * `net` false begins it offline, asking nothing. */
void mf_begin(const char *folder, const char *file, const char *stem, const char *exts,
              const char *roms, bool net);
/* One unit of work. True when something changed that the page shows. */
bool mf_step(void);
const mf_state *mf_get(void);
/* The source being asked, or AS_NONE */
as_source mf_asking(void);

/* The tiles on screen, by index, lo to hi: their small copies are wanted */
void mf_want(int lo, int hi);
/* The whole of candidate `i`, for Look Closer and Use as Cover: true once it
 * is here (c[i].full), and asked for otherwise */
bool mf_want_full(int i);
/* Download the video snap to <roms>/<folder>/.media/<stem>.mp4, over the one
 * there is once it has arrived whole and starts as an MP4 does */
bool mf_get_video(void);

/* Candidate `i` becomes the game's cover: the one there was goes to
 * .media/.before/<stem>.png, and the records with them (artsrc_records). The
 * shelf's art_shrink is the caller's, as the page knows when. False with
 * nothing changed when it could not be copied. */
bool mf_use(int i, char *dest, int destn);
/* Before's cover and the shelf's change places, records and all: Put Back */
bool mf_put_back(void);

void mf_end(void);

/* ---- pure, for tools/media-check.c ---------------------------------------- */

/* No network to ask, whatever said there was one: begun offline, or every
 * source asked has answered "no answer" (curl could not resolve or reach it)
 * with nothing found. The page then says "Connect to Wi-Fi first." and not
 * "Nothing found.": on a Pixel 2 with no Wi-Fi adapter the USB cable's
 * network is up, so an interface being up proves nothing (2026-11-09). */
bool mf_unreachable(const mf_state *st);

/* An MP4's length in whole seconds, from its moov's mvhd; -1 when it is not
 * one or does not say */
int mf_mp4_seconds(const char *path);
/* <roms>/<folder>/.media/<stem><suffix>, and in .media/.before; false if cut */
bool mf_media_path(const char *roms, const char *folder, const char *stem,
                   const char *suffix, char *out, int n);
bool mf_before_path(const char *roms, const char *folder, const char *stem,
                    char *out, int n);
/* Use as Cover and Put Back on the card, which mf_use and mf_put_back are
 * for the page's game: `from` copied in as <stem>.png, the cover there was
 * to .before, the records with them (src/mediafile.c). But a cover of the
 * player's own that is there stays there while the one replaced can be had
 * again, from its source or from Screenshots: no source has the player's. */
bool mf_file_use(const char *roms, const char *folder, const char *stem, const char *from,
                 const art_source *as, char *dest, int destn);
bool mf_file_put_back(const char *roms, const char *folder, const char *stem);
/* One of the game's own screenshots as its cover. One that takes the place of
 * another screenshot leaves Before alone, so Before is the cover from before
 * the screenshots however many are tried; the screenshot it replaces is still
 * in Screenshots. mf_file_use over a screenshot leaves it alone too, when
 * there is one. `when` is the shot's time, which the record keeps. */
bool mf_file_use_own(const char *roms, const char *folder, const char *stem, const char *from,
                     long when, char *dest, int destn);
/* The time (shot_secs) of the screenshot that is the cover, -1 when it is
 * none: the record's, while the cover is still the file that was recorded
 * (one put there by hand since has another size) */
long mf_file_own_when(const char *roms, const char *folder, const char *stem);
/* The game had no cover before the screenshot: it has none again. False when
 * the cover is no screenshot. */
bool mf_file_own_off(const char *roms, const char *folder, const char *stem);
/* A cover fetched by a run, at `path` already: where it came from, with the
 * file's size, before or after art_shrink had it */
void mf_file_record(const char *folder, const char *stem, const char *path, const art_source *as);
/* The two records go with the covers they are of, by the files' sizes: after a
 * power cut in the middle of a change, or a cover put there by hand, one may
 * be of the other's file or of none. Before they are read to be shown. */
void mf_file_settle(const char *roms, const char *folder, const char *stem);
/* art_shrink's last step, on its own thread: `tmp`, made of the file `was`
 * at `path`, takes its place, its size in the record before it does. False,
 * nothing changed, when `path` is another file by now: a cover picked, or put
 * back, while that one was made smaller. */
bool mf_file_shrunk(const char *path, const char *tmp, const struct stat *was);

#endif
