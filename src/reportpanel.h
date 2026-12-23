/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_REPORTPANEL_H
#define ZYPEROS_REPORTPANEL_H

#include <SDL.h>
#include <stdbool.h>

/* MENU > About > Report a Bug's screen (DESIGN.md 11.84), a panel with one
 * job, sized for the smallest panel ZyperOS runs on, the GKD Pixel 2's 2.4
 * inches: no heading, the QR code on a tile at its left (drawn as Wi-Fi File
 * Transfer's, src/hotpanel.h), and beside it a column lined up with the
 * code: the screen's name in **label** **text**, its capitals' top on the
 * code's first row, one line in **meta** **text-soft** that says what to do,
 * the Board's address in **meta** **text-dim**, and at the column's foot the
 * logs' status line, its last line on the code's last row; the button hints
 * at the foot. src/report_screen.c says what it shows, opens and closes it as
 * every panel; this draws it. */

#define REPORT_STEPS 3

typedef enum {
	REPORT_LOGS_NONE,      /* no line: no Wi-Fi, so nothing about logs */
	REPORT_LOGS_SENDING,   /* "Sending logs..." in **text-dim** */
	REPORT_LOGS_SENT,      /* a tick and "Logs sent" in **accent-ink** */
	REPORT_LOGS_FAILED,    /* "Logs not sent" in **text-dim** */
	REPORT_LOGS_LIMIT,     /* "Too many reports. Try again later." in **warning**: the
	                        * Board's five an hour from one network, reached */
	REPORT_LOGS_SAVED      /* the to-card mark and "Logs saved on the card." in
	                        * **text-soft**: no way out, so on the card instead */
} report_logs;

typedef struct {
	const char *qr;        /* the code's text: the link */
	const char *qr_most;   /* the longest link it can become (with a
	                        * ticket): the tile, the room beside the column,
	                        * is never smaller than its code */
	const char *title;     /* "Report a Bug" */
	const char *line;      /* "Scan it with your phone." */
	const char *addr;      /* "zyperos.com/board" */
	report_logs logs;
	const char *status;    /* the status line's words, by `logs` */
	const char *legend;    /* the key legend (src/keyhints.h) */
	/* Test This Build's steps (src/testbuild_screen.h), in place of `line`
	 * and `addr` (which still sets the column's width, so the code is as
	 * large as Report a Bug's): numbered, `step_now` lit, the ones before
	 * it ticked; 0 none */
	int nsteps, step_now;
	const char *step[REPORT_STEPS];
	/* With REPORT_LOGS_SENDING, the progress bar under the status line,
	 * `percent` of it filled (Test This Build's "Sending logs · N%") */
	bool bar;
	int percent;
	bool open;             /* the code has no logs' ticket: anybody may scan it
	                        * (src/private.h); false hides it from a recording */
	bool code_dim;         /* the code faded to a quarter while the logs go */
} reportpanel;

/* Where the panel is, at rest, in the canvas's units */
SDL_Rect reportpanel_rect(const reportpanel *p);

/* The panel at rest, its lift included: the caller's pass moves it */
void reportpanel_draw(SDL_Renderer *r, const reportpanel *p, bool lift);


#endif
