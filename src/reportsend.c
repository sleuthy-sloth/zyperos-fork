/* SPDX-License-Identifier: GPL-3.0-only */
/* The logs sent to the Board. See reportsend.h; Report a Bug's and Test
 * This Build's screens (src/report_screen.c, src/testbuild_screen.c) are
 * its callers. */
#include "reportsend.h"

#include "atomic.h"
#include "net.h"
#include "platform.h"    /* P_CARD, P_USERDATA */
#include "reportlink.h"
#include "xfer_screen.h" /* the logs' pack */

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* The most the logs' curl may take: a pack of 10 MB, the Board's most, over
 * a slow network */
#define REPORT_SEND_S 120

const char *report_board_base(void)
{
#ifdef ZYPEROS_DESK
	/* A host's desk build, pointed at a stand-in Board */
	const char *e = getenv("ZYPEROS_BOARD_URL");

	if (e && *e) return e;
#endif
	return ZYPEROS_BOARD_URL;
}

/* The pack's thread and the screen share these, under the lock: the
 * thread's result, and whether the screen that started it has gone (it
 * then removes its own pack as it ends). One pack at a time: a screen
 * opened while one is still being made takes it over. */
static struct {
	pthread_mutex_t mu;
	bool on;          /* the thread runs */
	bool left;        /* its screen was left: the pack is nobody's */
	bool done, ok;    /* it ended, and how */
	bool card;        /* the pack goes on the card, with `link` (reportsend_save) */
	char pack[96], reply[96], link[400];
} g_rw = { PTHREAD_MUTEX_INITIALIZER, false, false, false, false, false, "", "", "" };

static struct {
	rs_stage stage;
	long     bytes;       /* the pack's size, once made */
	int      percent;     /* a shot's */
	char     ticket[16];  /* the Board's, "" none */
	bool     card;        /* this pack is the card's */
} g_rs;

void reportsend_card_path(char *out, size_t n)
{
	snprintf(out, n, "%s/%s", P_CARD, REPORT_CARD_PACK);
}

static void card_link_path(char *out, size_t n)
{
	snprintf(out, n, "%s/%s", P_USERDATA, REPORT_CARD_LINK);
}

/* The pack copied onto the card, a temporary renamed into place
 * (src/atomic.h), and the link beside it: on the pack's thread, so the
 * card's writes cost the screen no frame */
static bool card_keep(const char *from, const char *link)
{
	char to[512], side[512], buf[1 << 15];
	FILE *in, *out;
	size_t n;
	bool ok = true;

	reportsend_card_path(to, sizeof to);
	card_link_path(side, sizeof side);
	if (!(in = fopen(from, "rb"))) return false;
	if (!(out = atomic_open(to, 0644))) {
		fclose(in);
		return false;
	}
	while (ok && (n = fread(buf, 1, sizeof buf, in)) > 0) ok = fwrite(buf, 1, n, out) == n;
	if (ferror(in)) ok = false;
	fclose(in);
	if (!ok) {
		atomic_abort(out, to);
		return false;
	}
	if (!atomic_commit(out, to)) return false;
	if ((out = atomic_open(side, 0644))) {
		fprintf(out, "%s\n", link);
		if (!atomic_commit(out, side)) unlink(side);
	}
	sync();
	fprintf(stderr, "report: the logs are on the card, %s\n", REPORT_CARD_PACK);
	return true;
}

static void *pack_run(void *arg)
{
	xfer_logs_kit *k = arg;
	bool ok = xfer_logs_build(k, g_rw.pack), card;
	char link[sizeof g_rw.link];

	xfer_logs_free(k);
	pthread_mutex_lock(&g_rw.mu);
	card = g_rw.card;
	snprintf(link, sizeof link, "%s", g_rw.link);
	pthread_mutex_unlock(&g_rw.mu);
	/* The card's: onto it, also when its screen has gone, and nothing left
	 * in /tmp */
	if (card) {
		if (ok) ok = card_keep(g_rw.pack, link);
		unlink(g_rw.pack);
	}
	pthread_mutex_lock(&g_rw.mu);
	/* Its screen gone, or the pack not made: no file is left behind */
	if (!card && (g_rw.left || !ok)) unlink(g_rw.pack);
	if (!g_rw.left) {
		g_rw.done = true;
		g_rw.ok = ok;
	}
	g_rw.left = false;
	g_rw.on = false;
	pthread_mutex_unlock(&g_rw.mu);
	return NULL;
}

rs_way reportsend_way(void)
{
	bool metered = false;

#ifdef ZYPEROS_DESK
	/* A host's desk build has no network of its own: a stand-in Board is
	 * its way out, through a stand-in phone with $ZYPEROS_DESK_METERED */
	if (getenv("ZYPEROS_BOARD_URL") && *getenv("ZYPEROS_BOARD_URL"))
		return getenv("ZYPEROS_DESK_METERED") ? RS_WAY_METERED : RS_WAY_FREE;
#endif
	if (!net_internet(&metered)) return RS_WAY_NONE;
	return metered ? RS_WAY_METERED : RS_WAY_FREE;
}

static void pack_start(bool card, const char *link)
{
	xfer_logs_kit *k;
	pthread_attr_t at;
	pthread_t t;
	bool started;

	memset(&g_rs, 0, sizeof g_rs);
	g_rs.card = card;
	pthread_mutex_lock(&g_rw.mu);
	g_rw.card = card;
	snprintf(g_rw.link, sizeof g_rw.link, "%s", link ? link : "");
	if (g_rw.on) {
		/* The last visit's pack, still being made: ours now, for where
		 * this visit wants it */
		g_rw.left = false;
		pthread_mutex_unlock(&g_rw.mu);
		g_rs.stage = RS_PACKING;
		return;
	}
	pthread_mutex_unlock(&g_rw.mu);
	/* What goes in, from the launcher's state, here on its thread */
	if (!(k = xfer_logs_gather())) {
		g_rs.stage = RS_FAILED;
		return;
	}
	snprintf(g_rw.pack, sizeof g_rw.pack, "/tmp/zyperos-report-%ld.tar.gz", (long)getpid());
	snprintf(g_rw.reply, sizeof g_rw.reply, "/tmp/zyperos-report-%ld.ticket", (long)getpid());
	g_rw.done = g_rw.ok = g_rw.left = false;
	g_rw.on = true;
	pthread_attr_init(&at);
	pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
	started = pthread_create(&t, &at, pack_run, k) == 0;
	pthread_attr_destroy(&at);
	if (!started) {
		g_rw.on = false;
		xfer_logs_free(k);
		g_rs.stage = RS_FAILED;
		return;
	}
	fprintf(stderr, "report: packing the logs for %s\n", card ? "the card" : "the Board");
	g_rs.stage = RS_PACKING;
}

void reportsend_start(void)
{
	pack_start(false, NULL);
}

void reportsend_save(const char *link)
{
	pack_start(true, link);
}

bool reportsend_to_card(void)
{
	return g_rs.card;
}

bool reportsend_card_info(char *link, size_t ln, long *bytes, long long *when)
{
	char p[512];
	struct stat st;
	FILE *f;

	reportsend_card_path(p, sizeof p);
	if (stat(p, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0) return false;
	if (bytes) *bytes = (long)st.st_size;
	if (when) *when = (long long)st.st_mtime;
	if (link && ln) {
		link[0] = '\0';
		card_link_path(p, sizeof p);
		if ((f = fopen(p, "r"))) {
			if (fgets(link, (int)ln, f)) link[strcspn(link, "\r\n")] = '\0';
			else link[0] = '\0';
			fclose(f);
		}
	}
	return true;
}

void reportsend_card_remove(void)
{
	char p[512];

	reportsend_card_path(p, sizeof p);
	if (unlink(p) == 0) fprintf(stderr, "report: the card's logs removed, sent\n");
	card_link_path(p, sizeof p);
	unlink(p);
	sync();
}

rs_stage reportsend_step(void)
{
	net_slot was;

	if (g_rs.stage == RS_PACKING) {
		bool done, ok;
		char url[400];
		struct stat st;

		pthread_mutex_lock(&g_rw.mu);
		done = g_rw.done;
		ok = g_rw.ok;
		if (done) g_rw.done = false;
		pthread_mutex_unlock(&g_rw.mu);
		if (!done) return g_rs.stage;
		if (g_rs.card) {
			char p[512];

			reportsend_card_path(p, sizeof p);
			g_rs.bytes = ok && stat(p, &st) == 0 ? (long)st.st_size : 0;
			g_rs.stage = ok ? RS_SAVED : RS_FAILED;
			return g_rs.stage;
		}
		g_rs.bytes = ok && stat(g_rw.pack, &st) == 0 ? (long)st.st_size : 0;
		snprintf(url, sizeof url, "%s/tickets", report_board_base());
		was = net_slot_use(NET_SLOT_REPORT);
		ok = ok && net_post_file_async(url, g_rw.pack, "Content-Type: application/gzip", g_rw.reply,
		                               REPORT_SEND_S);
		net_slot_use(was);
		if (!ok) {
			unlink(g_rw.pack);
			fprintf(stderr, "report: the logs could not be sent\n");
			g_rs.stage = RS_FAILED;
			return g_rs.stage;
		}
		g_rs.stage = RS_SENDING;
		return g_rs.stage;
	}
	if (g_rs.stage == RS_SENDING) {
		int r, http, ms;
		char body[64] = "";
		FILE *f;

		was = net_slot_use(NET_SLOT_REPORT);
		r = net_async_poll();
		http = net_async_http();
		ms = net_async_ms();
		net_slot_use(was);
		if (r == 0) return g_rs.stage;
		unlink(g_rw.pack);
		if (r == 1 && http == 201 && (f = fopen(g_rw.reply, "r"))) {
			size_t n = fread(body, 1, sizeof body - 1, f);

			body[n] = '\0';
			fclose(f);
		}
		unlink(g_rw.reply);
		if (http == 201 && report_ticket(body, g_rs.ticket, sizeof g_rs.ticket)) {
			fprintf(stderr, "report: the Board has the logs (%ld KB, %d ms)\n", g_rs.bytes / 1000, ms);
			g_rs.stage = RS_SENT;
		} else {
			fprintf(stderr, "report: the logs were not taken (HTTP %d, %d ms)\n", http, ms);
			/* 429: this network sent the Board too many in the last hour */
			g_rs.stage = http == 429 ? RS_LIMIT : RS_FAILED;
		}
	}
	return g_rs.stage;
}

rs_stage reportsend_stage(void)
{
	return g_rs.stage;
}

const char *reportsend_ticket(void)
{
	return g_rs.ticket;
}

long reportsend_bytes(void)
{
	return g_rs.bytes;
}

int reportsend_percent(void)
{
	int p;
	net_slot was;

	if (g_rs.percent) return g_rs.percent;
	if (g_rs.stage == RS_SENT) return 100;
	if (g_rs.stage != RS_SENDING) return 0;
	was = net_slot_use(NET_SLOT_REPORT);
	p = net_async_percent();
	net_slot_use(was);
	return p < 0 ? 0 : p;
}

void reportsend_end(void)
{
	if (g_rs.stage == RS_SENDING) {
		net_slot was = net_slot_use(NET_SLOT_REPORT);

		net_async_abort();
		net_slot_use(was);
		unlink(g_rw.reply);
		unlink(g_rw.pack);
	} else if (g_rs.stage == RS_PACKING) {
		pthread_mutex_lock(&g_rw.mu);
		if (g_rw.on) {
			g_rw.left = true;           /* it removes its pack as it ends */
		} else if (g_rw.done) {
			g_rw.done = false;          /* made, not yet sent: ours to remove */
			unlink(g_rw.pack);
		}
		pthread_mutex_unlock(&g_rw.mu);
	}
	memset(&g_rs, 0, sizeof g_rs);
}

void reportsend_pose(rs_stage st, long bytes, const char *ticket, int percent)
{
	memset(&g_rs, 0, sizeof g_rs);
	g_rs.stage = st;
	g_rs.bytes = bytes;
	g_rs.percent = percent;
	snprintf(g_rs.ticket, sizeof g_rs.ticket, "%s", ticket ? ticket : "");
}

void reportsend_pose_card(void)
{
	g_rs.card = true;
}
