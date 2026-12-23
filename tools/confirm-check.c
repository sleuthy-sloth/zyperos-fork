/* SPDX-License-Identifier: GPL-3.0-only */
/* check-confirm, without a screen (src/confirmq.h): every question with two
 * answers, in every language.
 *
 *   - The 38 questions of the confirm panels lab's inventory (2026-11-22),
 *     Bluetooth's Forget, which asks since (my call, 2026-11-23), Storage's
 *     Unpacked DS Games (src/dscache.h, 2026-11-23), the Link Cable's
 *     Restart on Gambatte on mGBA (my call, 2026-11-27) and Reset Sticks
 *     (the stick calibration lab's, 2026-12-01), and Sync's two (2026-12-12:
 *     Stop Syncing, which loses nothing, both devices keep their saves, and
 *     Delete Game with Sync on), each named once.
 *   - The answer that loses something marked on exactly the 36 that lose
 *     something (the inventory's 32, Bluetooth's Forget, Unpacked DS Games,
 *     the Link Cable's restart and Reset Sticks), and on no other.
 *   - B: the safe answer (the left) everywhere but the four where it leaves
 *     with nothing done: the two whose answers both go on, the USB offer
 *     (whose Keep Asking is kept for good) and PICO-8's new buttons (whose
 *     Later closes the menu). B never gives the right answer.
 *   - A second card not seen yet (2026-12-10), whose question alone starts
 *     on its right answer (CQ_START_RIGHT: Add Its Games, which loses
 *     nothing) and whose heading names the slot (CQ_HEAD_SLOT2, "TF2").
 *   - The keys: the cursor on the left answer at the start; Left and Right
 *     move and go round on a press, stop at the end held (and say the edge);
 *     Up and Down only say the edge; A takes the answer under the cursor and
 *     presses it; B presses the left answer or none; MENU and POWER leave.
 *   - The words, in each language: a heading (the action) that is no
 *     question, every answer and the question's words there; the question
 *     formatted whole with its words in it; Reset Hotkeys' yes the reset
 *     word Reset Buttons' is (not the game's restart); Storage's question
 *     for a system's video snaps naming the system. */
#include "../src/confirmq.h"
#include "../src/i18n.h"

#include <stdio.h>
#include <string.h>

static int fails;

static void check(int ok, const char *what, const char *more)
{
	if (!ok) {
		fails++;
		printf("FAIL %s%s%s\n", what, more ? ": " : "", more ? more : "");
	}
}

static const char *const LOSES[] = {
	"wifi-forget", "wifi-forget-joined", "pico8-restart-display", "pico8-restart-buttons",
	"pico8-reset", "game-reset", "hotkeys-reset-game", "hotkeys-reset-system", "hotkeys-reset-every",
	"storage-unused-art", "storage-old-states", "storage-system-snaps", "storage-media-folder",
	"storage-media-file", "storage-orphan-port", "game-delete", "port-delete", "collection-delete",
	"album-forever", "media-video-delete", "sgdb-unlink", "ss-unlink", "snaps-delete-all",
	"reset-buttons-game", "reset-buttons-all", "dl-sign-out", "dl-delete-videos", "dl-delete-cheats",
	"dl-delete-sets", "dl-sys-videos", "dl-sys-sets", "dl-sys-cheats", "bt-forget", "storage-ds-copies",
	"link-gambatte", "sticks-reset", "storage-both-cards", "storage-repair", "coreopts-reset",
	"coreopts-reset-shelf", "coreopts-start",
	/* Sync on, Delete Game still deletes the game (its saves stay) */
	"game-delete-sync",
	/* the sign-in is to do again */
	"immich-disconnect",
};
static const char *const B_NONE[] = { "pico8-restart-buttons", "splore-wifi", "cheats-crash", "usb-offer" };

static bool listed(const char *const *list, size_t n, const char *name)
{
	size_t i;

	for (i = 0; i < n; i++)
		if (!strcmp(list[i], name)) return true;
	return false;
}

static bool ends_in_question(const char *s)
{
	size_t n = strlen(s);

	return (n >= 1 && s[n - 1] == '?') || (n >= 3 && !strcmp(s + n - 3, "\xef\xbc\x9f"));
}

/* The question's words with every conversion given a word of its own */
static void sample(cq_id q, char *out, size_t n)
{
	if (cq_of(q)->flags & CQ_COUNTED) cq_text(q, out, n, 14, "860 MB");
	else cq_text(q, out, n, "PlayStation", "Tobu Tobu Girl", "Faster", "SELECT+L1");
}

static void keys(void)
{
	const cq_def *yes = cq_of(CQ_GAME_DELETE), *none = cq_of(CQ_USB_OFFER);
	cq_state s = cq_start(yes, true), t = cq_start(yes, false);
	cq_step r;

	check(s.sel == 0 && t.sel == 0, "the cursor starts on the left answer", NULL);
	r = cq_press(yes, s, CQK_RIGHT, true);
	check(r.sel == 1 && r.moved && !r.done, "Right moves to the right answer", NULL);
	s.sel = 1;
	r = cq_press(yes, s, CQK_RIGHT, true);
	check(r.sel == 0 && r.moved, "a press of Right on the last goes round to the first", NULL);
	r = cq_press(yes, s, CQK_RIGHT, false);
	check(r.sel == 1 && !r.moved && r.edge, "a held Right stops at the end and says the edge", NULL);
	s.sel = 0;
	r = cq_press(yes, s, CQK_LEFT, true);
	check(r.sel == 1 && r.moved, "a press of Left on the first goes round to the last", NULL);
	r = cq_press(yes, s, CQK_LEFT, false);
	check(r.sel == 0 && r.edge, "a held Left stops at the start", NULL);
	r = cq_press(yes, s, CQK_UP, true);
	check(r.sel == 0 && !r.moved && r.edge && !r.done, "Up on the answers side by side: the edge, nothing else", NULL);
	r = cq_press(yes, s, CQK_DOWN, false);
	check(r.sel == 0 && !r.moved && !r.edge && !r.done, "a held Down there: nothing", NULL);
	r = cq_press(yes, t, CQK_DOWN, true);
	check(r.sel == 1 && r.moved, "stacked, Down moves", NULL);
	r = cq_press(yes, t, CQK_RIGHT, true);
	check(r.sel == 0 && !r.moved && r.edge, "stacked, Right only says the edge", NULL);
	s.sel = 1;
	r = cq_press(yes, s, CQK_A, true);
	check(r.done && r.answer == CQ_RIGHT && r.press == 1, "A takes the answer under the cursor and presses it", NULL);
	r = cq_press(yes, s, CQK_B, true);
	check(r.done && r.answer == CQ_LEFT && r.press == 0, "B gives Cancel, pressed, wherever the cursor is", NULL);
	r = cq_press(none, s, CQK_B, true);
	check(r.done && r.answer == CQ_NONE && r.press < 0, "B on the USB offer leaves with nothing kept", NULL);
	r = cq_press(yes, s, CQK_MENU, true);
	check(r.done && r.answer == CQ_NONE && r.press < 0, "MENU leaves with nothing done", NULL);
	r = cq_press(yes, s, CQK_POWER, true);
	check(r.done && r.answer == CQ_NONE, "POWER leaves with nothing done", NULL);
}

int main(void)
{
	int q, l, loses = 0, bnone = 0;
	char text[2048], what[256];

	check(CQ_COUNT == 61, "61 questions with two answers", NULL);
	/* A second card not seen yet: its cursor on Add Its Games, the only
	 * one that starts on the right; B is Not Now; its heading names the
	 * slot as the handheld prints it */
	check(cq_start(cq_of(CQ_CARD2_ASK), true).sel == 1, "the second card's question starts on Add Its Games", NULL);
	check(cq_of(CQ_CARD2_ASK)->right == S_CARD2_ADD && cq_of(CQ_CARD2_ASK)->left == S_CARD2_NOT_NOW &&
	      !(cq_of(CQ_CARD2_ASK)->flags & (CQ_LOSES | CQ_B_NONE)),
	      "the second card's question: Not Now, Add Its Games, nothing lost, B Not Now", NULL);
	/* The phone's tethering on a port that is a host by default: its yes
	 * goes online through it, nothing is lost, and B is Cancel */
	check(cq_of(CQ_PHONE_NET)->right == S_XFER_PHONE_NET_YES &&
	      !(cq_of(CQ_PHONE_NET)->flags & (CQ_LOSES | CQ_B_NONE)),
	      "the phone's internet: Go Online, nothing lost, B Cancel", NULL);
	/* Report a Bug over a phone's tethering: A sends (the cursor on Send
	 * Logs), B is Not Now, nothing lost either way */
	check(cq_of(CQ_REPORT_METERED)->right == S_REPORT_SEND && cq_of(CQ_REPORT_METERED)->left == S_REPORT_NOT_NOW &&
	      (cq_of(CQ_REPORT_METERED)->flags & CQ_START_RIGHT) &&
	      !(cq_of(CQ_REPORT_METERED)->flags & (CQ_LOSES | CQ_B_NONE)),
	      "Report a Bug's logs over a phone: A Send Logs, B Not Now, nothing lost", NULL);
	/* ...and with Wi-Fi off: A turns it on (the cursor on Turn On Wi-Fi), B
	 * is Not Now and saves them on the card, nothing lost either way */
	check(cq_of(CQ_REPORT_WIFI)->right == S_REPORT_WIFI_ON && cq_of(CQ_REPORT_WIFI)->left == S_REPORT_NOT_NOW &&
	      (cq_of(CQ_REPORT_WIFI)->flags & CQ_START_RIGHT) && !(cq_of(CQ_REPORT_WIFI)->flags & (CQ_LOSES | CQ_B_NONE)),
	      "Report a Bug with Wi-Fi off: A Turn On Wi-Fi, B Not Now, nothing lost", NULL);
	/* Test This Build's three: its first start's Start Testing, I'm Done's
	 * Send Logs, and with no internet Send Without, each where the cursor
	 * starts; B Later or Not Yet; nothing lost */
	check(cq_of(CQ_TEST_START)->right == S_REPORT_TEST_START && cq_of(CQ_TEST_START)->left == S_REPORT_TEST_LATER &&
	      cq_of(CQ_TEST_DONE)->right == S_REPORT_SEND && cq_of(CQ_TEST_DONE)->left == S_REPORT_TEST_NOT_YET &&
	      cq_of(CQ_TEST_DONE_OFF)->right == S_REPORT_TEST_SEND_WITHOUT &&
	      cq_of(CQ_TEST_DONE_OFF)->left == S_REPORT_TEST_NOT_YET,
	      "Test This Build's questions: Later or Start Testing, Not Yet or Send Logs or Send Without", NULL);
	for (q = 0; q < CQ_COUNT; q++) {
		const cq_def *d = cq_of((cq_id)q);

		check(d->name && cq_named(d->name) == (cq_id)q, "each question named once", d->name);
		snprintf(what, sizeof what, "%s marked as losing something", d->name);
		check(!(d->flags & CQ_LOSES) == !listed(LOSES, sizeof LOSES / sizeof *LOSES, d->name), what,
		      d->flags & CQ_LOSES ? "it is marked, and the inventory says it loses nothing"
		                         : "it is not marked, and the inventory says it loses something");
		snprintf(what, sizeof what, "%s: B", d->name);
		check(!(d->flags & CQ_B_NONE) == !listed(B_NONE, sizeof B_NONE / sizeof *B_NONE, d->name), what,
		      "gives the left answer on every question but the four that leave with nothing");
		check(d->right != d->left, "two answers, not one twice", d->name);
		check(!(d->flags & CQ_START_RIGHT) == (q != CQ_CARD2_ASK && q != CQ_REPORT_METERED && q != CQ_REPORT_WIFI &&
		                                       q != CQ_TEST_START && q != CQ_TEST_DONE && q != CQ_TEST_DONE_OFF),
		      "the cursor on the left answer but on the second card's question, Report a Bug's two and "
		      "Test This Build's three", d->name);
		check(cq_start(d, true).sel == !!(d->flags & CQ_START_RIGHT) &&
		      cq_start(d, false).sel == !!(d->flags & CQ_START_RIGHT), "where the cursor starts", d->name);
		loses += !!(d->flags & CQ_LOSES);
		bnone += !!(d->flags & CQ_B_NONE);
	}
	check(loses == 43, "43 questions lose something", NULL);
	check(bnone == 4, "4 questions where B gives no answer", NULL);
	keys();

	for (l = 0; l < LANG_COUNT; l++) {
		i18n_set((lang)l);
		for (q = 0; q < CQ_COUNT; q++) {
			const cq_def *d = cq_of((cq_id)q);

			snprintf(what, sizeof what, "%s %s", lang_code((lang)l), d->name);
			{
				char head[256];
				const char *h = cq_heading((cq_id)q, "TF2", head, sizeof head);

				check(*h && !ends_in_question(h) && !strchr(h, '%'), "a heading, the action, no question", what);
				check(!(d->flags & CQ_HEAD_SLOT2) == !strstr(h, "TF2"),
				      "a heading names the slot only where it says so", what);
			}
			check(*T(d->left) && *T(d->right), "both answers' words", what);
			sample((cq_id)q, text, sizeof text);
			check(*text && !strstr(text, "%s") && !strstr(text, "%d") && !strstr(text, "$s"),
			      "the question whole, its words in it", what);
			if (q == CQ_STORE_SYS_SNAPS)
				check(strstr(text, "PlayStation") != NULL, "Storage's question names the system whose snaps go", what);
			/* Reset Core Settings: for the system, and a Reset for the
			 * options a core reads only as the game starts */
			if (q == CQ_COREOPTS_RESET) {
				check(strstr(text, "PlayStation") != NULL, "Reset Core Settings names the system", what);
				check(d->right != S_GAMEMENU_RESET, "Reset Core Settings' yes is not the game's restart", what);
				check(strstr(text, T(S_GAMEMENU_RESET)) != NULL,
				      "Reset Core Settings says Reset in the in-game menu's own word", what);
			}
			/* The same with no game running, from a system's menu: nothing
			 * waits for a Reset there, so the question alone */
			if (q == CQ_COREOPTS_RESET_SHELF) {
				check(strstr(text, "PlayStation") != NULL, "Reset Core Settings from a menu names the system", what);
				check(strstr(text, T(S_SYSMENU_CORE_SETTINGS_RESET_AFTER)) == NULL,
				      "Reset Core Settings from a menu says no Reset of a game it has not got", what);
				check(d->right == cq_of(CQ_COREOPTS_RESET)->right && d->heading == cq_of(CQ_COREOPTS_RESET)->heading,
				      "Reset Core Settings from a menu is the in-game row's question", what);
			}
			/* After a start that ended before its first frame: what happened,
			 * then the same question; never the cause */
			if (q == CQ_COREOPTS_START) {
				const char *one, *two;

				check(strstr(text, "PlayStation") != NULL && strstr(text, T(S_SYSMENU_CORE_SETTINGS_START)) != NULL,
				      "a failed start's question says what happened and names the system", what);
				check(cq_parts(text, &one, &two) && !ends_in_question(one) && ends_in_question(two),
				      "a fact first, then the question", what);
				check(d->right == cq_of(CQ_COREOPTS_RESET)->right, "its yes is Reset Core Settings' own", what);
			}
			if (q == CQ_HOTKEYS_RESET_GAME || q == CQ_HOTKEYS_RESET_SYSTEM || q == CQ_HOTKEYS_RESET_EVERY) {
				check(!strcmp(T(d->right), T(S_GAMEMENU_RESET_BUTTONS_YES)),
				      "Reset Hotkeys' yes is Reset Buttons' reset word", what);
				check(d->right != S_GAMEMENU_RESET, "Reset Hotkeys' yes is not the game's restart", what);
			}
		}
	}
	if (!fails)
		printf("check-confirm: 61 questions, 43 marked as losing something, B the safe answer or "
		       "none, the second card's, Report a Bug's and Test This Build's starting on their right answer, the keys, "
		       "and the words in %d "
		       "languages\n", LANG_COUNT);
	return fails ? 1 : 0;
}
