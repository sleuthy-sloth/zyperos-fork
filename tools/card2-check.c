/* SPDX-License-Identifier: GPL-3.0-only */
/* The second card, the launcher's half (src/card2.c): cardslot's state file
 * as cardslot writes it (its own cs_state_text, plastron's card.c) read back
 * field by field, a file it cannot read, the watch, a request on a FIFO and
 * with nothing reading it, the paths' stand-ins, the games root, Use for
 * Games by serial, and the let-go list. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "card2.h"
#include "db.h"
#include "../plastron/buildroot/package/cardslot/src/card.h"
#include "../plastron/buildroot/package/cardslot/src/cardslot.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int fails, checks;

static void ck(int ok, const char *what)
{
	checks++;
	if (!ok) {
		fails++;
		printf("FAIL %s\n", what);
	}
}

static char top[200];

static void put(const char *path, const char *text)
{
	FILE *f = fopen(path, "w");

	if (!f || fputs(text, f) < 0 || fclose(f)) {
		perror(path);
		exit(2);
	}
}

/* cardslot's own text for a machine in each state, through its own ops */
static char g_text[1024];
static bool f_find(void *c, cs_part *o)
{
	(void)c;
	memset(o, 0, sizeof *o);
	snprintf(o->dev, sizeof o->dev, "/dev/mmcblk1p1");
	o->size = 255869321216ULL;
	snprintf(o->fs.fs, sizeof o->fs.fs, "exfat");
	snprintf(o->fs.kind, sizeof o->fs.kind, "exFAT");
	/* a label past ASCII, as long as a card's can be */
	snprintf(o->fs.label, sizeof o->fs.label, "Jogos ÇÃ");
	snprintf(o->fs.serial, sizeof o->fs.serial, "FF5F-F49F");
	return true;
}
static int f_start(void *c, const cs_part *p) { (void)c; (void)p; return 7; }
static void f_stop(void *c, int pid) { (void)c; (void)pid; }
static int f_mount(void *c, const cs_part *p) { (void)c; (void)p; return 0; }
/* the kernel refusing the mount, as it refused a stock R36S card a Mac had
 * indexed: "failed to load alloc-bitmap", EIO */
static int f_mount_eio(void *c, const cs_part *p) { (void)c; (void)p; return EIO; }
static int f_umount(void *c, bool d) { (void)c; (void)d; return 16; }
static int f_umount_ok(void *c, bool d) { (void)c; (void)d; return 0; }
static int f_repair(void *c, const cs_part *p) { (void)c; (void)p; return 8; }
static void f_write(void *c, const char *t) { (void)c; snprintf(g_text, sizeof g_text, "%s", t); }
static long f_now(void *c) { (void)c; return 0; }
static void f_log(void *c, const char *l) { (void)c; (void)l; }

static int g_stops;
static void stop_a(void) { g_stops += 1; }
static void stop_b(void) { g_stops += 10; }

int main(void)
{
	static const cs_ops ops = { .find = f_find, .check_start = f_start, .repair_start = f_start, .check_stop = f_stop,
		.mount = f_mount, .umount = f_umount, .write = f_write, .now_ms = f_now, .log = f_log };
	static const cs_ops ops2 = { .find = f_find, .check_start = f_start, .repair_start = f_repair, .check_stop = f_stop,
		.mount = f_mount, .umount = f_umount_ok, .write = f_write, .now_ms = f_now, .log = f_log };
	static const cs_ops ops3 = { .find = f_find, .check_start = f_start, .repair_start = f_repair, .check_stop = f_stop,
		.mount = f_mount_eio, .umount = f_umount_ok, .write = f_write, .now_ms = f_now, .log = f_log };
	char p[512], q[512], got[512];
	card2_state st;
	cs_machine m;
	cs_config cfg;

	snprintf(top, sizeof top, "%s/card2-XXXXXX", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
	if (!mkdtemp(top)) { perror("mkdtemp"); return 2; }

	/* the paths: cardslot's, and the stand-ins */
	unsetenv("ZYPEROS_CARDSLOT_STATE");
	unsetenv("ZYPEROS_CARDSLOT_CTL");
	unsetenv("ZYPEROS_CARD2");
	ck(!strcmp(card2_state_path(), CS_STATE) && !strcmp(card2_ctl_path(), CS_CTL) &&
	   !strcmp(card2_mount_path(), CS_MOUNT), "the launcher's paths are cardslot's own");
	snprintf(p, sizeof p, "%s/run/state", top);
	snprintf(q, sizeof q, "%s/run/ctl", top);
	setenv("ZYPEROS_CARDSLOT_STATE", p, 1);
	setenv("ZYPEROS_CARDSLOT_CTL", q, 1);
	setenv("ZYPEROS_CARD2", top, 1);
	ck(!strcmp(card2_state_path(), p) && !strcmp(card2_ctl_path(), q) && !strcmp(card2_mount_path(), top),
	   "the stand-ins replace them");

	/* no file yet: nothing to read, and a watch that sees it come */
	ck(!card2_read(p, &st) && st.state == CARD2_NONE, "no state file: CARD2_NONE");
	card2_watch();
	card2_changed();
	ck(!card2_changed(), "no change while nothing is written");

	/* cardslot's text, read back */
	cs_config_parse("DISK=mmcblk1\nSLOT=TF2\n", &cfg);
	cs_start(&m, &ops, &cfg, true);
	snprintf(got, sizeof got, "%s/run", top);
	mkdir(got, 0700);
	put(p, g_text);
	ck(card2_changed(), "a state file written: changed");
	ck(!card2_changed(), "...once");
	ck(card2_read(p, &st) && st.state == CARD2_MOUNTED && !strcmp(st.slot, "TF2") &&
	   !strcmp(st.dev, "/dev/mmcblk1p1") && !strcmp(st.fs, "exfat") && !strcmp(st.kind, "exFAT") &&
	   !strcmp(st.label, "Jogos ÇÃ") && !strcmp(st.serial, "FF5F-F49F") && st.size == 255869321216ULL &&
	   !strcmp(st.mount, CS_MOUNT) && !st.checked && st.seq == m.seq && !*st.refused,
	   "cardslot's mounted card, read back field by field");
	cs_request(&m, CS_REQ_EJECT);   /* the stand-in umount says busy */
	ck(card2_parse(g_text, &st) && st.state == CARD2_MOUNTED && !strcmp(st.refused, "eject busy"),
	   "a refused Eject, read back");
	ck(card2_parse(g_text, &st) && st.repaired == -1 && st.left == -1, "no repair asked: none said");
	{
		cs_machine r;

		cs_start(&r, &ops2, &cfg, true);
		cs_request(&r, CS_REQ_REPAIR);
		ck(card2_parse(g_text, &st) && st.state == CARD2_REPAIRING, "a repair running, read back");
		cs_check_done(&r, 8, 1);
		cs_check_done(&r, 7, 0);
		ck(card2_parse(g_text, &st) && st.state == CARD2_MOUNTED && st.repaired == 1 && st.left == 0,
		   "the repair's status and what is left, read back");
	}
	{
		cs_machine r;

		/* A mount the kernel refused: its filesystem read back with the
		 * failure, which is what Storage offers Repair by (a known
		 * filesystem); then the repair's statuses when it is refused again */
		cs_start(&r, &ops3, &cfg, true);
		ck(card2_parse(g_text, &st) && st.state == CARD2_FAILED && !strcmp(st.fs, "exfat") &&
		   !strcmp(st.kind, "exFAT") && !strcmp(st.serial, "FF5F-F49F") && !*st.mount &&
		   !strncmp(st.refused, "mount ", 6) && st.repaired == -1,
		   "a mount refused, read back: failed, its filesystem known, the kernel's error");
		cs_request(&r, CS_REQ_REPAIR);
		ck(card2_parse(g_text, &st) && st.state == CARD2_REPAIRING, "its repair running, read back");
		cs_check_done(&r, 8, 1);
		cs_check_done(&r, 7, 4);
		ck(card2_parse(g_text, &st) && st.state == CARD2_FAILED && st.repaired == 1 && st.left == 4 &&
		   !strcmp(st.fs, "exfat"), "refused again after it: failed, the repair's statuses read back");
	}
	cs_removed(&m);
	ck(card2_parse(g_text, &st) && st.state == CARD2_ABSENT && !*st.dev && !*st.serial && !st.size,
	   "the card out, read back");
	{
		static const struct { cs_state_word w; card2_word c; } map[] = {
			{ CS_ABSENT, CARD2_ABSENT }, { CS_READING, CARD2_READING }, { CS_CHECKING, CARD2_CHECKING },
			{ CS_MOUNTED, CARD2_MOUNTED }, { CS_EJECTED, CARD2_EJECTED }, { CS_HELD, CARD2_HELD },
			{ CS_UNREADABLE, CARD2_UNREADABLE }, { CS_FAILED, CARD2_FAILED },
			{ CS_REPAIRING, CARD2_REPAIRING } };
		int all = 1;

		for (unsigned i = 0; i < sizeof map / sizeof map[0]; i++) {
			char line[64];

			snprintf(line, sizeof line, "state %s\n", cs_state_name(map[i].w));
			all &= card2_parse(line, &st) && st.state == map[i].c;
		}
		ck(all, "every word cardslot writes is one the launcher reads");
	}
	ck(card2_parse("seq 3\nstate gone-fishing\nnew_key whatever\n", &st) && st.state == CARD2_NONE && st.seq == 3,
	   "a word from a newer cardslot reads as none; an unknown key is skipped");
	ck(!card2_parse("seq 3\nslot TF2\n", &st) && st.state == CARD2_NONE, "no state line: nothing read");
	ck(card2_parse("state mounted\nlabel ÇÇÇÇÇÇÇÇÇÇÇÇÇÇÇÇÇÇÇÇÇÇÇÇÇÇÇÇÇÇÇÇÇÇ\n", &st) &&
	   strlen(st.label) < sizeof st.label && (strlen(st.label) % 2) == 0,
	   "a label too long is cut on a character's start");

	/* a request: with nothing reading, and to a FIFO */
	ck(!card2_request("eject"), "no cardslot reading its FIFO: the request is not sent");
	if (!mkfifo(q, 0600)) {
		int r = open(q, O_RDONLY | O_NONBLOCK);
		char buf[32] = "";
		ssize_t n;

		ck(card2_request("eject"), "a request to cardslot's FIFO is sent");
		n = read(r, buf, sizeof buf - 1);
		ck(n == 6 && !memcmp(buf, "eject\n", 6), "...as one word and a newline");
		close(r);
	}

	/* the games root: Roms, roms, top; never a link */
	{
		char c[256];

		snprintf(c, sizeof c, "%s/c1", top);
		mkdir(c, 0755);
		ck(card2_games_root(c, got, sizeof got) && !strcmp(got, c), "no roms folder: the card's top");
		snprintf(q, sizeof q, "%s/roms", c);
		mkdir(q, 0755);
		ck(card2_games_root(c, got, sizeof got) && !strcmp(got, q), "a roms folder (ROCKNIX's)");
		snprintf(q, sizeof q, "%s/Roms", c);
		if (!mkdir(q, 0755)) {   /* a card whose names have case (ext4) */
			ck(card2_games_root(c, got, sizeof got) && !strcmp(got, q), "Roms before roms where both are");
		}
		snprintf(c, sizeof c, "%s/c2", top);
		mkdir(c, 0755);
		snprintf(q, sizeof q, "%s/roms", c);
		ck(!symlink(top, q), "a card whose roms is a link");
		ck(card2_games_root(c, got, sizeof got) && !strcmp(got, c), "a link named roms is never the games folder");
		snprintf(c, sizeof c, "%s/c3", top);
		mkdir(c, 0755);
		snprintf(q, sizeof q, "%s/ROMS", c);
		mkdir(q, 0755);
		ck(card2_games_root(c, got, sizeof got) && !strcmp(got, q), "ROMS in any case");
	}

	/* Use for Games, by serial */
	{
		db *d;

		snprintf(q, sizeof q, "%s/dev.db", top);
		d = db_open(q, DB_DEVICE);
		ck(d != NULL, "a device database");
		if (d) {
			unsigned was = card2_use_changes();

			ck(card2_use(d, "FF5F-F49F") == CARD2_USE_UNASKED, "a new card: never asked");
			ck(card2_use_set(d, "FF5F-F49F", false) && card2_use(d, "FF5F-F49F") == CARD2_USE_OFF, "Not Now: off");
			ck(card2_use_set(d, "FF5F-F49F", true) && card2_use(d, "FF5F-F49F") == CARD2_USE_ON, "Use for Games: on");
			ck(card2_use(d, "1234-5678") == CARD2_USE_UNASKED, "another card is asked on its own");
			ck(card2_use_changes() == was + 2, "each answer changed is counted");
			card2_use_set(d, "FF5F-F49F", true);
			ck(card2_use_changes() == was + 2, "...an answer kept is not");
			ck(card2_use(d, "") == CARD2_USE_UNASKED && !card2_use_set(d, "", true), "no serial, no answer kept");
			/* Use for PortMaster, and the folder it is started on */
			{
				card2_state st = { .state = CARD2_MOUNTED, .serial = "FF5F-F49F" };
				char c[600], want[700];

				snprintf(c, sizeof c, "%s/pm", top);
				mkdir(c, 0755);
				snprintf(want, sizeof want, "%s/roms", c);
				mkdir(want, 0755);
				ck(!card2_pm(d, st.serial) && !card2_pm_dir(d, &st, c, got, sizeof got) && !got[0],
				   "PortMaster's ports on the system card until it is turned on");
				ck(card2_pm_set(d, st.serial, true) && card2_pm(d, st.serial) && !card2_pm(d, "1234-5678"),
				   "Use for PortMaster: this card's alone");
				snprintf(want, sizeof want, "%s/roms/ports", c);
				ck(card2_pm_dir(d, &st, c, got, sizeof got) && !strcmp(got, want), "a card with none yet: ports");
				ck(!symlink(top, want) && !card2_pm_dir(d, &st, c, got, sizeof got) && !got[0],
				   "a link named ports is never it");
				unlink(want);
				snprintf(want, sizeof want, "%s/roms/Ports", c);
				mkdir(want, 0755);
				ck(card2_pm_dir(d, &st, c, got, sizeof got) && !strcmp(got, want), "Ports, as the card spells it");
				card2_use_set(d, st.serial, false);
				ck(!card2_pm_dir(d, &st, c, got, sizeof got), "Use for Games off: the system card's");
				card2_use_set(d, st.serial, true);
				st.state = CARD2_EJECTED;
				ck(!card2_pm_dir(d, &st, c, got, sizeof got), "the card ejected: the system card's");
			}
			db_close(d);
		}
	}

	/* the let-go list */
	ck(card2_on_let_go(stop_a) && card2_on_let_go(stop_b) && card2_on_let_go(stop_a), "parts register what lets go");
	card2_let_go();
	ck(g_stops == 11, "let go runs each once");

	{
		char cmd[300];

		snprintf(cmd, sizeof cmd, "rm -r '%s'", top);
		if (system(cmd)) printf("note: could not remove %s\n", top);
	}
	printf("card2: %d checks, %d failed\n", checks, fails);
	return fails ? 1 : 0;
}
