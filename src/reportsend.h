/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_REPORTSEND_H
#define ZYPEROS_REPORTSEND_H

/* The logs sent to the Board, for MENU > About > Report a Bug
 * (src/report_screen.h) and Test This Build (src/testbuild_screen.h): the
 * pack Wi-Fi File Transfer's Download logs makes (src/logpack.h, the names
 * in it masked), its contents gathered on the screens' thread and packed
 * into /tmp on a thread of its own, then sent to the Board's tickets
 * address by the device's curl on a slot of its own (net_post_file_async),
 * polled each frame, never waited for. The Board's answer, a ticket, is the
 * caller's to put in its link. One send at a time: leaving kills the curl
 * and removes the pack; a pack still being made is removed by its thread as
 * it ends, or taken over by a send started again before then.
 *
 * With no way out, Report a Bug saves the same pack on the card instead
 * (reportsend_save): REPORT_CARD_PACK in the card's top folder, one file,
 * replaced each time, and beside it in the handheld's own folder the link the
 * code had (REPORT_CARD_LINK), so File Transfer's page can send it through a
 * computer and open the same form (src/hare.c's /api/report). A save goes on
 * to the card when its screen is left before it ends. */
#include <stdbool.h>
#include <stddef.h>

typedef enum {
	RS_NONE,       /* nothing started */
	RS_PACKING,    /* the pack being made */
	RS_SENDING,    /* curl sending it */
	RS_SENT,       /* the Board has it: reportsend_ticket */
	RS_FAILED,     /* not made, not sent, or not taken */
	RS_LIMIT,      /* the Board's 429: five an hour from one network */
	RS_SAVED       /* on the card instead (reportsend_save) */
} rs_stage;

/* The pack on the card, in its top folder (P_CARD), and the link it goes
 * with, in the handheld's folder (P_USERDATA) */
#define REPORT_CARD_PACK "zyperos-logs.tar.gz"
#define REPORT_CARD_LINK "report-logs.txt"

/* The way out the logs may take: none, Wi-Fi (they go at once), or a
 * phone's USB tethering, its mobile data likely, on which nothing large
 * starts by itself (net_internet): they go there only on a yes */
typedef enum { RS_WAY_NONE, RS_WAY_FREE, RS_WAY_METERED } rs_way;

/* The Board's address (src/reportlink.h's ZYPEROS_BOARD_URL; a host's desk
 * build's $ZYPEROS_BOARD_URL) */
const char *report_board_base(void);
rs_way reportsend_way(void);

/* The pack started (RS_PACKING), or RS_FAILED where it cannot be */
void reportsend_start(void);
/* The pack started for the card (RS_PACKING, then RS_SAVED or RS_FAILED),
 * `link` the code's link, kept beside it */
void reportsend_save(const char *link);
/* Whether the pack under way, or the last one, is the card's */
bool reportsend_to_card(void);
/* The pack on the card and its link: false with none there. `when` its
 * time, `bytes` its size. */
bool reportsend_card_info(char *link, size_t ln, long *bytes, long long *when);
/* Its two files gone: sent, through File Transfer's page or Wi-Fi */
void reportsend_card_remove(void);
/* The pack's path on the card */
void reportsend_card_path(char *out, size_t n);
/* A frame's look: the pack made, the send started, the Board's answer
 * read. Never waits. The stage it comes to. */
rs_stage reportsend_step(void);
rs_stage reportsend_stage(void);
/* The Board's ticket once RS_SENT, "" before */
const char *reportsend_ticket(void);
/* The pack's size once sent */
long reportsend_bytes(void);
/* How far: 0 while the pack is made, then curl's 0 to 100 */
int reportsend_percent(void);
/* Leaving: the curl killed and its files gone; RS_NONE again */
void reportsend_end(void);
/* A host shot's state, nothing sent; then reportsend_pose_card for a pack
 * that is the card's */
void reportsend_pose(rs_stage st, long bytes, const char *ticket, int percent);
void reportsend_pose_card(void);

#endif
