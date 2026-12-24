/* SPDX-License-Identifier: GPL-3.0-only */
#include "usb_mode_screen.h"

#include "aout_route.h"
#include "app.h"
#include "panel.h"
#include "platform.h"
#include "uisound.h"
#include "usbdrive_screen.h"
#include "usbpeer.h"
#include "usbport.h"
#include "zyperdraw.h"
#ifdef ZYPEROS_DESK
#include "device/desk.h"
#endif

#include <stdio.h>
#include <string.h>

/* MENU > USB File Transfer's question (DESIGN.md 11.18): Web Portal, the File
 * Transfer page in the computer's browser, or Flash Drive, the card as the
 * computer's USB drive. A list as What did you plug in? is (11.36): a row a
 * choice, its mark, its name and its small line. The cursor starts on Web
 * Portal, which is what the row opened before the question; B or MENU close
 * it to the shelf, and so does the cable coming out. Asked every time: A
 * never makes the card the computer's without a second press. (My picks in
 * the USB mode lab, 2026-12-08: the labels, Web Portal first, B to the
 * shelf, ask every time; and the globe for Web Portal.) */
enum { UM_PORTAL = USB_MODE_PORTAL, UM_DRIVE = USB_MODE_DRIVE, UM_ROWS };
static const int UM_MARKS[UM_ROWS] = { UI_GLYPH_GLOBE, UI_GLYPH_USB };

/* The question is due: set by MENU's row, asked once the menu has closed
 * (zyperos_menu_for) */
bool g_usb_mode_due;

bool usb_mode_offered(void)
{
	return usbport_drive_ask(usb_drive_offered(), plat_usb_peer() == USB_PEER_COMPUTER, xs_row_value() != NULL);
}

int usb_mode_rows(menu_row rows[UM_ROWS + 1])
{
	/* A row's value is the small line under its name (tiles_panel); Flash
	 * Drive's name is Computer Connected's tile's, in every language */
	rows[UM_PORTAL] = (menu_row){ T(S_XFER_MODE_PORTAL), T(S_XFER_MODE_PORTAL_LINE), true };
	rows[UM_DRIVE] = (menu_row){ T(S_XFER_TILE_USB_DRIVE), T(S_XFER_MODE_DRIVE_LINE), true };
	rows[UM_ROWS] = MENU_NOTE(list_hints(T(S_KEYHINT_CLOSE)));
	return UM_ROWS + 1;
}

void usb_mode_draw(app *a, int sel)
{
	menu_row rows[UM_ROWS + 1];
	int n = usb_mode_rows(rows);

	tiles_show(a, PANEL_LIST, XFER_NAME_CABLE, rows, n, UM_MARKS, UM_ROWS, sel);
#ifdef ZYPEROS_DESK
	/* the row under the cursor, for desk mode's walks */
	desk_note_focus(XFER_NAME_CABLE, sel, rows[sel].label);
#endif
}

int usb_mode_keys(app *a, int *sel)
{
	/* A list: Up and Down, round at the ends (each read once a frame:
	 * in_repeat_axis) */
	int v = in_repeat_axis(&a->in, IN_UP, IN_DOWN);

	if (v) {
		moved_sound(a, v < 0 ? IN_UP : IN_DOWN);
		*sel = (*sel + v + UM_ROWS) % UM_ROWS;
	}
	if (a->in.pressed[IN_ACCEPT]) {
		uisound_play(DS_SOUND_ACCEPT);
		return *sel;
	}
	return -1;
}

void usb_mode_said_asked(void)
{
	fprintf(stderr, "usb: USB File Transfer asks Web Portal or Flash Drive\n");
}

void usb_mode_said(int choice)
{
	fprintf(stderr, "usb: USB File Transfer: %s\n", choice == UM_PORTAL ? "Web Portal"
	        : choice == UM_DRIVE ? "Flash Drive" : "closed, nothing chosen");
}

void usb_mode_ask(app *a)
{
	int sel = UM_PORTAL, choice = -1, lv;
	float k;

	usb_mode_said_asked();
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	lv = panel_open();
	while (choice < 0) {
		plat_input_poll(&a->in);
		ui_sounds_follow();
		if (a->in.quit_requested) { a->running = false; break; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) { panel_close(a, lv, true); power_off(a); return; }
		if (menu_leaving(a)) choice = UM_ROWS;
		/* Unplugged: nothing to ask any more */
		if (plat_usb_peer() != USB_PEER_COMPUTER) choice = UM_ROWS;
		if (choice < 0) choice = usb_mode_keys(a, &sel);
		if (!panel_frame(a, lv, &k)) continue;
		tick_tint(a);
		tick_theme(a);
		draw_shelf(a);
		ui_scrim_k(a->r, 0, k);
		usb_mode_draw(a, sel);
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(8);
	}
	panel_close(a, lv, !a->running);
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	usb_mode_said(choice);
	if (!a->running) return;
	/* The File Transfer page over the cable: the question was about the
	 * computer on it, so never Wi-Fi's page, whatever the link says now */
	if (choice == UM_PORTAL) xfer_screen_way(a, 1);
	/* The card as the computer's drive: ZyperOS leaves, as from Computer
	 * Connected's tile (usb_drive; File Transfer is not on, or the row would
	 * have opened it) */
	else if (choice == UM_DRIVE) usb_drive(a);
}
