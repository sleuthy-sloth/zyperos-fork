/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_REPORT_SCREEN_H
#define ZYPEROS_REPORT_SCREEN_H

/* MENU > About > Report a Bug (DESIGN.md 11.84): a screen with one job, a
 * QR code a phone scans to open the Board's bug form filled in with what
 * About already shows (src/reportlink.h), as large as the panel allows on
 * the smallest screen ZyperOS runs on (src/reportpanel.h).
 *
 * With Wi-Fi on, the logs go too, always, as soon as it opens: the pack
 * Wi-Fi File Transfer's Download logs makes (src/logpack.h, the names in it
 * masked), its contents gathered on the screens' thread and packed into
 * /tmp on a thread of its own, then sent to the Board's tickets address by
 * the device's curl on a slot of its own (net_post_file_async), polled each
 * frame, never waited for. The Board's answer, a ticket, goes into the link,
 * and the code is drawn again with it: the form the phone opens then has the
 * logs. Leaving the screen kills the curl and removes the pack; a pack still
 * being made is removed by its thread as it ends, or taken over by the
 * screen opened again before then. Online through a phone's USB tethering
 * (its mobile data, likely) the screen asks first, Send Logs or Not Now
 * (CQ_REPORT_METERED, A sends). With Wi-Fi off on a handheld that has it,
 * it asks to turn it on (CQ_REPORT_WIFI): the saved network joined, or MENU
 * > Wi-Fi's list with none saved, and the logs go. The Board's 429 (five an
 * hour from one network) says so: "Too many reports. Try again later."
 *
 * Where they cannot go (no radio, Not Now, no network joined), the same pack
 * is saved on the card, zyperos-logs.tar.gz in its top folder, and the line
 * says so (src/reportsend.h's reportsend_save). X then turns Wi-Fi on, or on
 * a handheld with no radio opens USB File Transfer, whose page sends the
 * pack through the computer and opens the same form (src/hare.c's
 * /api/report); its copy on the card goes once the Board has it.
 *
 * Y opens What It Sends: the handheld, the board (the R36S family's, from
 * the kernel's line), the version, the Last Restart code, and the logs with
 * their size once sent, or once on the card with where the file is. B goes
 * back. */
#include "app.h"
#include "menu.h"
#include "menumotion.h"

void report_screen(app *a);
/* MENU > About > Suggest an Idea (DESIGN.md 11.86): the same screen, its
 * name Suggest an Idea, "Scan it: the Board opens on an idea.", the code
 * the Board's form on an idea (&k=i), with no restart code; no logs, no
 * What It Sends, B alone */
void idea_screen(app *a);

/* The screen's panel from its rows (report_rows' order), as panel_show and
 * the panel's copy draw it (PANEL_REPORT), at `pose` */
void report_panel(app *a, const menu_row *rows, int n, mm_pose pose);

/* A host shot of it (--report STATE): "off" (nothing started), "sending",
 * "sent", "failed", "limit" (the Board's 429), "saving", "saved" (on the
 * card, no radio, X for USB File Transfer), "saved-wifi" (on the card, Wi-Fi
 * off, X to turn it on), "not-saved", "what" (What It Sends with the logs
 * sent) or "what-card" (with them on the card); "idea", Suggest an Idea's;
 * false for none. The questions are --ask report-metered and report-wifi. */
bool report_shot(app *a, const char *state);

#endif
