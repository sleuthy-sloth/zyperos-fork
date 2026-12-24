/* SPDX-License-Identifier: GPL-3.0-only */
/* MENU > About > Test This Build. See testbuild_screen.h; the panel is
 * src/reportpanel.c's, the link src/reportlink.c's, the logs
 * src/reportsend.c's: Report a Bug's own. */
#include "testbuild_screen.h"

#include "aout_route.h"
#include "config.h"      /* CFG_NO_COLOR */
#include "confirmq.h"
#include "db.h"
#include "keyhints.h"
#include "levels.h"
#include "panel.h"
#include "platform.h"
#include "reportlink.h"
#include "reportpanel.h"
#include "reportsend.h"
#include "ui.h"
#include "uisound.h"
#include "xfer_screen.h" /* g_logs_app: about.txt's shelves */
#include "zyperdraw.h"   /* idle_due */
#ifdef ZYPEROS_DESK
#include "device/desk.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The handheld's keys: the version its first start asked about, and the
 * version at its Last Step with the logs' ticket after a space (none
 * without logs) */
#define TB_ASKED_KEY "testbuild.asked"
#define TB_LAST_KEY  "testbuild.last"
/* What a logs ticket looks like in the link, for the tile's size */
#define TB_TICKET_SHAPE "abcdefghjk"
/* A shot's send, part way */
#define TB_SHOT_PERCENT 42

/* The version: ZYPEROS_VERSION, or a host's desk build's
 * $ZYPEROS_DESK_VERSION, to try a test build's screens on a build that is
 * not one */
static const char *tb_version(void)
{
#ifdef ZYPEROS_DESK
	const char *e = getenv("ZYPEROS_DESK_VERSION");

	if (e && *e) return e;
#endif
	return ZYPEROS_VERSION;
}

bool testbuild_on(void)
{
	char name[48];

	return report_test_build(tb_version(), name, sizeof name);
}

const char *testbuild_name(void)
{
	static char name[48];

	report_test_build(tb_version(), name, sizeof name);
	return name;
}

/* ---- where the tester is ------------------------------------------------- */

typedef enum { TB_START, TB_LAST } tb_step;

static struct {
	tb_step  step;
	char     ticket[16];  /* the logs' at the Last Step, "" none */
	rs_stage err;         /* the last send's refusal, said on step 3 until A */
	bool     sending;     /* I'm Done's send under way */
	char     board[64];   /* zyperos.board= of the kernel's line, "" none */
	char     link[320], most[320];
	char     status[96], percent[8];
} g_tb;

static void tb_load(void)
{
	char v[96] = "", *sp;

	g_tb.step = TB_START;
	g_tb.ticket[0] = '\0';
	if (!db_get_str(db_dev(), TB_LAST_KEY, v, sizeof v, "")) return;
	if ((sp = strchr(v, ' '))) *sp++ = '\0';
	if (strcmp(v, tb_version())) return;
	g_tb.step = TB_LAST;
	snprintf(g_tb.ticket, sizeof g_tb.ticket, "%s", sp ? sp : "");
}

/* The Last Step, kept for this version */
static void tb_last(const char *ticket)
{
	char v[96];

	g_tb.step = TB_LAST;
	snprintf(g_tb.ticket, sizeof g_tb.ticket, "%s", ticket ? ticket : "");
	snprintf(v, sizeof v, "%s%s%s", tb_version(), g_tb.ticket[0] ? " " : "", g_tb.ticket);
	db_set_str(db_dev(), TB_LAST_KEY, v);
	fprintf(stderr, "testbuild: the last step, %s\n", g_tb.ticket[0] ? "with the logs" : "without logs");
}

static void tb_board(void)
{
	char line[1024] = "";
	FILE *c;

	/* The kernel's line names the board on the R36S family's cards, as
	 * Report a Bug reads it */
	if ((c = fopen(plat_flag("/proc/cmdline"), "r"))) {
		if (!fgets(line, sizeof line, c)) line[0] = '\0';
		fclose(c);
	}
	report_board_from_cmdline(line, g_tb.board, sizeof g_tb.board);
}

/* The code's link: the Board's tests of this version, with the logs'
 * ticket at the Last Step */
static void tb_link(void)
{
	report_facts rf = { plat_profile()->id, tb_version(), g_tb.board[0] ? g_tb.board : NULL, NULL,
	                    g_tb.ticket[0] ? g_tb.ticket : NULL, "t", NULL };

	if (report_link(report_board_base(), &rf, g_tb.link, sizeof g_tb.link) < 0)
		snprintf(g_tb.link, sizeof g_tb.link, "%s", report_board_base());
	rf.ticket = TB_TICKET_SHAPE;
	if (report_link(report_board_base(), &rf, g_tb.most, sizeof g_tb.most) < 0)
		snprintf(g_tb.most, sizeof g_tb.most, "%s", g_tb.link);
}

/* ---- the logs ------------------------------------------------------------ */

/* A frame's look at I'm Done's send: the Last Step with the ticket once the
 * Board has the logs; step 3 again, saying why, where it did not */
static void tb_step_logs(void)
{
	rs_stage st;

	if (!g_tb.sending) return;
	st = reportsend_step();
	if (st == RS_SENT) {
		tb_last(reportsend_ticket());
		tb_link();
		g_tb.sending = false;
		uisound_play(DS_SOUND_REWARD);
	} else if (st == RS_FAILED || st == RS_LIMIT) {
		g_tb.err = st;
		g_tb.sending = false;
	}
}

static void tb_send(void)
{
	g_tb.err = RS_NONE;
	g_tb.sending = true;
	reportsend_start();
	if (reportsend_stage() == RS_FAILED) {
		g_tb.err = RS_FAILED;
		g_tb.sending = false;
	}
}

/* A: Done Testing, asked; the logs go on a yes (over a phone's data only on
 * a second, Report a Bug's), or with no internet the Last Step without them */
static void tb_done(app *a)
{
	rs_way way = reportsend_way();
	char text[512];

	reportsend_end();
	g_tb.err = RS_NONE;
	if (way == RS_WAY_NONE) {
		cq_text(CQ_TEST_DONE_OFF, text, sizeof text);
		if (confirm_ask(a, CQ_TEST_DONE_OFF, text)) {
			tb_last(NULL);
			tb_link();
		}
		return;
	}
	cq_text(CQ_TEST_DONE, text, sizeof text);
	if (!confirm_ask(a, CQ_TEST_DONE, text) || !a->running) return;
	if (way == RS_WAY_METERED) {
		cq_text(CQ_REPORT_METERED, text, sizeof text);
		if (!confirm_ask(a, CQ_REPORT_METERED, text)) {
			fprintf(stderr, "testbuild: the logs stay, not over the phone's data\n");
			if (a->running) {
				tb_last(NULL);
				tb_link();
			}
			return;
		}
		fprintf(stderr, "testbuild: the logs go over the phone's data, as asked\n");
	}
	tb_send();
}

/* ---- the screen ---------------------------------------------------------- */

/* The panel's rows: the code's text and the longest it becomes, the name and
 * the legend, the three steps (the one lit `live`), the status line's kind
 * and words, the bar's percent and whether the code is faded */
enum { TR_QR, TR_HEAD, TR_STEP, TR_STATUS = TR_STEP + REPORT_STEPS, TR_BAR, TR_ROWS };

static const char *tb_legend(void)
{
	static char packed[256];
	key_hint h[2] = { { "A", T(S_REPORT_TEST_KEY_DONE) }, { "B", T(S_REPORT_KEY_BACK) } };

	/* A while there is a step 3 to press; B alone at the Last Step and
	 * while the logs go */
	if (g_tb.step == TB_START && !g_tb.sending) keyhints_pack(h, 2, packed, sizeof packed);
	else keyhints_pack(h + 1, 1, packed, sizeof packed);
	return packed;
}

static int tb_rows(menu_row *rows)
{
	/* The Last Step from I'm Done's yes, the logs still going under it (the
	 * code faded until it has their ticket); after a send the Board did not
	 * take, step 3 lit again, with why */
	const bool last = g_tb.step == TB_LAST || g_tb.sending, again = !last && g_tb.err != RS_NONE;
	const char *status = NULL, *kind = "";
	int i;

	if (g_tb.sending) {
		snprintf(g_tb.status, sizeof g_tb.status, T(S_REPORT_TEST_SENDING), reportsend_percent());
		status = g_tb.status;
		kind = "sending";
	} else if (last && g_tb.ticket[0]) {
		status = T(S_REPORT_SENT);
		kind = "sent";
	} else if (!last && g_tb.err == RS_LIMIT) {
		status = T(S_REPORT_LIMIT);
		kind = "limit";
	} else if (!last && g_tb.err == RS_FAILED) {
		status = T(S_REPORT_NOT_SENT);
		kind = "failed";
	}
	snprintf(g_tb.percent, sizeof g_tb.percent, "%d", g_tb.sending ? reportsend_percent() : 0);
	rows[TR_QR] = (menu_row){ g_tb.link, g_tb.most, !g_tb.ticket[0] };   /* live: open */
	rows[TR_HEAD] = (menu_row){ last ? T(S_REPORT_TEST_LAST) : T(S_REPORT_TEST_ROW), tb_legend(), false };
	rows[TR_STEP + 0] = (menu_row){ T(S_REPORT_TEST_SCAN), NULL, !last && !again };
	rows[TR_STEP + 1] = (menu_row){ T(S_REPORT_TEST_TEST), NULL, false };
	rows[TR_STEP + 2] = (menu_row){ last ? T(S_REPORT_TEST_AGAIN) : T(S_REPORT_TEST_BACK), NULL, last || again };
	rows[TR_STATUS] = (menu_row){ kind, status, false };
	rows[TR_BAR] = (menu_row){ g_tb.percent, NULL, g_tb.sending };
	for (i = 0; i < TR_ROWS; i++)
		if (!rows[i].label) rows[i].label = "";
	return TR_ROWS;
}

void testbuild_panel(app *a, const menu_row *rows, int n, mm_pose pose)
{
	bool posed = pose.scale != 1.0f || pose.alpha != 1.0f, lifted = false;
	const char *kind;
	reportpanel p;
	SDL_Rect q;
	int i;

	if (n < TR_ROWS) return;
	memset(&p, 0, sizeof p);
	p.qr = rows[TR_QR].label;
	p.qr_most = rows[TR_QR].value;
	p.open = rows[TR_QR].live;
	p.title = rows[TR_HEAD].label;
	p.legend = rows[TR_HEAD].value;
	/* the column as wide as Report a Bug's, so the code is as large */
	p.addr = "zyperos.com/board";
	p.nsteps = REPORT_STEPS;
	p.step_now = REPORT_STEPS - 1;
	for (i = 0; i < REPORT_STEPS; i++) {
		p.step[i] = rows[TR_STEP + i].label;
		if (rows[TR_STEP + i].live && i < p.step_now) p.step_now = i;
	}
	kind = rows[TR_STATUS].label ? rows[TR_STATUS].label : "";
	p.status = rows[TR_STATUS].value;
	p.logs = !p.status ? REPORT_LOGS_NONE
	       : !strcmp(kind, "sent") ? REPORT_LOGS_SENT
	       : !strcmp(kind, "limit") ? REPORT_LOGS_LIMIT
	       : !strcmp(kind, "failed") ? REPORT_LOGS_FAILED
	       : REPORT_LOGS_SENDING;
	p.bar = true;
	p.percent = atoi(rows[TR_BAR].label ? rows[TR_BAR].label : "0");
	p.code_dim = rows[TR_BAR].live;
	q = reportpanel_rect(&p);
	if (posed) {
		SDL_FRect f = panel_scaled(&q, pose.scale);
		SDL_Rect fq = { (int)(f.x + 0.5f), (int)(f.y + 0.5f), (int)(f.w + 0.5f), (int)(f.h + 0.5f) };

		ui_lift_k(a->r, &fq, CFG_NO_COLOR, UI_LIFT_PANEL, pose.alpha);
		lifted = true;
		posed = panel_pass_begin(a);
	}
	reportpanel_draw(a->r, &p, !lifted);
	if (posed) panel_pass_end(a, &q, pose);
}

static void tb_show(app *a)
{
	menu_row rows[TR_ROWS];
	int n = tb_rows(rows);

	panel_show(a, PANEL_TEST, rows[TR_HEAD].label, rows, n, -1, 0, MENU_ZYPEROS, NULL, false, 0, NULL);
}

static void tb_leave(void)
{
	if (g_tb.sending) reportsend_end();
	g_tb.sending = false;
	g_tb.err = RS_NONE;
}

void testbuild_screen(app *a)
{
	bool done = false;
	int lv = panel_open();
	float k;

	memset(&g_tb, 0, sizeof g_tb);
	tb_load();
	tb_board();
	tb_link();
	/* about.txt's shelves and Auto Off, as Download logs writes them */
	g_logs_app = a;
	while (!done && !want_quit && a->running) {
		plat_input_poll(&a->in);
		mp4_poll();
		aout_apply(false);
		if (a->in.quit_requested) { a->running = false; break; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) {
			tb_leave();
			power_off(a);
			return;
		}
		if (menu_leaving(a)) done = true;
		if (a->in.pressed[IN_SELECT]) mp4_open(a, NULL, NULL);
		if (!done && a->in.pressed[IN_ACCEPT]) {
			if (g_tb.step == TB_START && !g_tb.sending) {
				uisound_play(DS_SOUND_ACCEPT);
				tb_done(a);
				if (!a->running) break;
				continue;
			}
			uisound_play(DS_SOUND_DENY);
		}
		levels_keys(&a->in, BOOST_HIDE);
		tb_step_logs();

		if (!panel_frame(a, lv, &k)) continue;
		tick_tint(a);
		tick_theme(a);
		draw_shelf(a);
		ui_scrim_k(a->r, 0, k);
		tb_show(a);
#ifdef ZYPEROS_DESK
		/* tools/desk's `state`: the screen's name, and the status line as
		 * its focus ("" with none) */
		{
			menu_row rows[TR_ROWS];

			tb_rows(rows);
			desk_note_focus(rows[TR_HEAD].label, 0, rows[TR_STATUS].value ? rows[TR_STATUS].value : "");
		}
#endif
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(8);
	}
	tb_leave();
	panel_close(a, lv, false);
}

/* ---- the first start ----------------------------------------------------- */

bool testbuild_offer_due(void)
{
	char v[96] = "";

	if (!testbuild_on()) return false;
	/* A check's headless run never has it (a desk build trying a test
	 * build's screens with $ZYPEROS_DESK_VERSION does) */
	if (getenv("ZYPEROS_HEADLESS")) {
#ifdef ZYPEROS_DESK
		if (!getenv("ZYPEROS_DESK_VERSION"))
#endif
			return false;
	}
	db_get_str(db_dev(), TB_ASKED_KEY, v, sizeof v, "");
	return strcmp(v, tb_version()) != 0;
}

void testbuild_offer(app *a)
{
	char text[512];
	int r;

	cq_text(CQ_TEST_START, text, sizeof text, tb_version());
	r = confirm_ask_ex(a, CQ_TEST_START, text, NULL, NULL, NULL);
	if (!a->running || r == CQ_NONE) return;
	db_set_str(db_dev(), TB_ASKED_KEY, tb_version());
	fprintf(stderr, "testbuild: %s asked at its first start: %s\n", tb_version(),
	        r == CQ_RIGHT ? "Start Testing" : "Later");
	if (r == CQ_RIGHT) testbuild_screen(a);
}

bool testbuild_shot(app *a, const char *state)
{
	memset(&g_tb, 0, sizeof g_tb);
	tb_board();
	if (!strcmp(state, "start")) {
	} else if (!strcmp(state, "sending")) {
		g_tb.sending = true;
		reportsend_pose(RS_SENDING, 0, NULL, TB_SHOT_PERCENT);
	} else if (!strcmp(state, "failed")) {
		g_tb.err = RS_FAILED;
	} else if (!strcmp(state, "limit")) {
		g_tb.err = RS_LIMIT;
	} else if (!strcmp(state, "last")) {
		g_tb.step = TB_LAST;
		snprintf(g_tb.ticket, sizeof g_tb.ticket, "k7q2m9xa2b");
	} else if (!strcmp(state, "last-off")) {
		g_tb.step = TB_LAST;
	} else {
		return false;
	}
	tb_link();
	tb_show(a);
	return true;
}
