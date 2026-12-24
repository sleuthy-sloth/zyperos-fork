/* SPDX-License-Identifier: GPL-3.0-only */
/* Sync's engine (src/syncd.h), on this computer, with tools/sync-fake.py
 * standing in for Syncthing and scratch databases. The stand-in answers a
 * change of its config only once it is saved, a second later, as a
 * handheld's card is slow to take Syncthing's config.xml:
 *
 *   - no call the launcher makes, no pass of it, holds the launcher's
 *     thread anywhere near that long: Sync turned on and off, a device
 *     picked, accepted or taken out, a group turned off, every pass while
 *     Syncthing starts and works;
 *   - Sync on: Starting until Syncthing answers; the card's saves in Saves/
 *     copied into their system's folder (a game in a folder of its Roms
 *     folder's too), the ones in Saves/ left as they were; then the engine started, answering, running, and its folders
 *     sent as one change of its config, however many there are;
 *   - a game's save folder decided by its save, never by a cartridge's
 *     clock (.rtc) alone: Sync off, the save in Saves/; Sync on, that save
 *     copied in with its clock; a game with no save, its clock's folder;
 *   - Add a Phone or Computer's list: the devices heard on the Wi-Fi and the
 *     ones asking to connect, by name and the first seven of their ID, not
 *     this one nor one Syncthing has; in the order first found as the list
 *     changes; one picked added and nothing more (no folder, not trusted,
 *     no introducer) until it connects and the player confirms its ID, then
 *     trusted, the introducer, and the folders shared with it in one more
 *     change; one left before that taken out with nothing trusted; an
 *     address from the network with quotes or braces in it never in a
 *     request's body; Stop Syncing;
 *   - a game starts: its process stopped (SIGSTOP), no CPU at all while it
 *     is (Linux: its utime and stime unchanged over the stop), and still
 *     stopped at every pass of the game;
 *   - the game ends: it goes on, and the game's folders and the states'
 *     are scanned at once (the REST calls the stand-in was given);
 *   - off the charger under 5% it waits, stopped (17% and 5% run), and
 *     goes on on the charger; while Getting hot shows it waits; with no
 *     network it waits;
 *   - the row as MENU shows it, no page open: Up to Date once the one paired
 *     device is connected and needs nothing, its time (sync.last) renewed
 *     at a later check though nothing moved; a device nobody confirmed never
 *     makes it Up to Date; a paired device away (a computer's introduced
 *     one, Syncthing's lastSeen three hours ago) not named while the engine
 *     has run under SYNCSTAT_AWAY_S, named once it has ("Zima Server: not
 *     seen for 3 h"), and the Devices page's time for it; Sync Now: running
 *     until its job is done (one job for two presses), the device away
 *     paused and resumed (Syncthing dials one at once as it is resumed), the
 *     connected one left as it is, every folder of the plan but Bios/
 *     scanned; the device back: Up to Date; a device a power-off left
 *     paused resumed as the devices are read;
 *   - the folders are shared with no device the player did not confirm
 *     (the stand-in's other device is connected, and never in a folder);
 *   - free space kept in MB (64), never Syncthing's 1% (1.2 GB of a 118 GB
 *     card, which a full game card does not have, so no folder was ever
 *     scanned): for the database and every folder, one a config made
 *     before kept at 1% too; a card under it said as Card Almost Full with
 *     the MB free and needed, never Not Synced Yet;
 *   - Sync off: Syncthing told to stop, and gone;
 *   - a Syncthing that ends as it starts: Could Not Start, and not started
 *     again pass after pass.
 *
 *   build-native/syncd-check
 *
 * Built with -DSYNCD_CHECK_OLD against an older src/syncd.c, only what that
 * one has is checked: the waits, and the folders sent. */
#include "../src/atomic.h"
#include "../src/db.h"
#include "../src/i18n.h"
#include "../src/spawn.h"
#include "../src/syncd.h"
#include "../src/taskhold.h"
#include "../src/wifi.h"

#include <arpa/inet.h>
#include <dirent.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

const char *P_CARD, *P_SHARED, *P_USERDATA;
extern char **environ;

/* The launcher's clock moved on by this much: the engine as if it ran that
 * much longer (a device away is named only after SYNCSTAT_AWAY_S of it),
 * with no wait of minutes */
static unsigned clock_skip;

unsigned plat_now_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (unsigned)(ts.tv_sec * 1000u + ts.tv_nsec / 1000000u) + clock_skip;
}

/* As src/platform.c's: the environment and these, the program detached */
long plat_spawn_detached_pid(char *const argv[], const char *const envkv[], const char *workdir)
{
	char *env[256];
	int n = 0, k;

	for (k = 0; envkv && envkv[k] && n < 200; k++) env[n++] = (char *)envkv[k];
	for (k = 0; environ[k] && n < 255; k++) env[n++] = environ[k];
	env[n] = NULL;
	return spawn_detached(argv, env, workdir);
}

bool wifi_remember(const char *ssid, const char *key_mgmt, const char *psk)
{
	(void)ssid; (void)key_mgmt; (void)psk;
	return false;
}

static int failures, checks;

#define CHECK(c, ...) do { \
	checks++; \
	if (!(c)) { \
		failures++; \
		fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
		fprintf(stderr, __VA_ARGS__); \
		fputc('\n', stderr); \
	} \
} while (0)

/* The stand-in's config change, and the most a launcher call may hold its
 * thread: a few frames, far under one change */
#define SAVE_MS   1000
#define BUDGET_MS 500

static char scratch[256], logpath[512], worldpath[512];
static unsigned worst_ms;
static char worst_what[64];

/* A launcher call, timed: the longest of them kept */
#define TIMED(what, call) do { \
	unsigned t0_ = plat_now_ms(), dt_; \
	call; \
	dt_ = plat_now_ms() - t0_; \
	if (dt_ > worst_ms) { worst_ms = dt_; snprintf(worst_what, sizeof worst_what, "%s", what); } \
} while (0)

/* The process's state letter, R/S running, T stopped, ? gone */
static char state_of(long pid)
{
	char cmd[64], out[16] = "";
	FILE *f;

	if (pid <= 0 || kill((pid_t)pid, 0)) return '?';
	snprintf(cmd, sizeof cmd, "ps -o stat= -p %ld", pid);
	if (!(f = popen(cmd, "r"))) return '?';
	if (!fgets(out, sizeof out, f)) out[0] = '?';
	pclose(f);
	return out[0];
}

/* Linux: its CPU time so far, in clock ticks; -1 elsewhere */
static long ticks_of(long pid)
{
	char path[64], buf[1024], *p;
	long ut, st;
	FILE *f;

	snprintf(path, sizeof path, "/proc/%ld/stat", pid);
	if (!(f = fopen(path, "r"))) return -1;
	p = fgets(buf, sizeof buf, f);
	fclose(f);
	if (!p || !(p = strrchr(buf, ')'))) return -1;
	/* after ") S ": ppid pgrp session tty tpgid flags minflt cminflt
	 * majflt cmajflt utime stime */
	if (sscanf(p + 2, "%*c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %ld %ld", &ut, &st) != 2) return -1;
	return ut + st;
}

/* Lines of the stand-in's log that hold `needle` (and `also`, when given) */
static int log_count(const char *needle, const char *also)
{
	FILE *f = fopen(logpath, "r");
	static char line[1 << 16];
	int n = 0;

	if (!f) return 0;
	while (fgets(line, sizeof line, f)) n += strstr(line, needle) && (!also || strstr(line, also));
	fclose(f);
	return n;
}

static bool log_has(const char *needle)
{
	return log_count(needle, NULL) > 0;
}

/* The stand-in's log's lines so far; and the first line from `from` on
 * that holds `needle`, -1 none */
static int log_lines(void)
{
	return log_count("", NULL);
}

static int log_line_of(int from, const char *needle)
{
	FILE *f = fopen(logpath, "r");
	static char line[1 << 16];
	int n = 0, at = -1;

	if (!f) return -1;
	while (at < 0 && fgets(line, sizeof line, f)) {
		if (n >= from && strstr(line, needle)) at = n;
		n++;
	}
	fclose(f);
	return at;
}

/* The folders of the last plan sent (its PUT's "id"s), into ids */
static int plan_ids(char ids[][96], int max)
{
	FILE *f = fopen(logpath, "r");
	static char line[1 << 16], last[1 << 16];
	const char *p;
	int n = 0;

	last[0] = '\0';
	if (!f) return 0;
	while (fgets(line, sizeof line, f))
		if (!strncmp(line, "PUT /rest/config/folders ", 25)) snprintf(last, sizeof last, "%s", line);
	fclose(f);
	for (p = last; n < max && (p = strstr(p, "\"id\":\"")); ) {
		const char *e;

		p += 6;
		if (!(e = strchr(p, '"'))) break;
		snprintf(ids[n++], 96, "%.*s", (int)(e - p), p);
		p = e;
	}
	return n;
}

static int free_port(void)
{
	struct sockaddr_in a;
	socklen_t al = sizeof a;
	int s = socket(AF_INET, SOCK_STREAM, 0), port;

	memset(&a, 0, sizeof a);
	a.sin_family = AF_INET;
	a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	if (bind(s, (struct sockaddr *)&a, sizeof a) || getsockname(s, (struct sockaddr *)&a, &al)) return 0;
	port = ntohs(a.sin_port);
	close(s);
	return port;
}

static void pass(const syncd_facts *f, int ms)
{
	unsigned t0 = plat_now_ms();

	do {
		TIMED("a pass", syncd_tick(f, plat_now_ms()));
		usleep(20000);
	} while ((int)(plat_now_ms() - t0) < ms);
}

/* A file with these words, made `ago` seconds ago */
static void put(const char *path, const char *text, long ago)
{
	FILE *o = fopen(path, "w");
	struct timeval tv[2];

	if (!o) return;
	fputs(text, o);
	fclose(o);
	gettimeofday(&tv[0], NULL);
	tv[0].tv_sec -= ago;
	tv[1] = tv[0];
	utimes(path, tv);
}

static bool holds(const char *path, const char *text)
{
	char b[64] = "";
	FILE *f = fopen(path, "r");

	if (!f) return false;
	if (!fgets(b, sizeof b, f)) b[0] = '\0';
	fclose(f);
	return !strcmp(b, text);
}

/* A text file with `text` anywhere in it */
static bool has_text(const char *path, const char *text)
{
	char b[8192];
	size_t n;
	FILE *f = fopen(path, "r");

	if (!f) return false;
	n = fread(b, 1, sizeof b - 1, f);
	fclose(f);
	b[n] = '\0';
	return strstr(b, text) != NULL;
}

/* A file in `dir` whose name starts with `head` */
static bool dir_has(const char *dir, const char *head)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	bool found = false;

	if (!d) return false;
	while (!found && (e = readdir(d))) found = !strncmp(e->d_name, head, strlen(head));
	closedir(d);
	return found;
}

/* An entry of `dir` named `name` exactly, as readdir spells it (stat finds
 * either case on a disk that ignores it) */
static bool dir_has_name(const char *dir, const char *name)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	bool found = false;

	if (!d) return false;
	while (!found && (e = readdir(d))) found = !strcmp(e->d_name, name);
	closedir(d);
	return found;
}

/* Files in `dir` with ".sync-conflict-" in their name */
static int conflicts_in(const char *dir)
{
	char cmd[1200], out[16] = "0";
	FILE *f;

	snprintf(cmd, sizeof cmd, "ls -a '%s' | grep -c '\\.sync-conflict-'", dir);
	if ((f = popen(cmd, "r"))) {
		if (!fgets(out, sizeof out, f)) out[0] = '0';
		pclose(f);
	}
	return atoi(out);
}

/* Two lookups at once, as Sync's thread and the launcher's may make them:
 * each must find the same two versions every time */
static int racing_bad;

static void *race_lookup(void *arg)
{
	int i;

	(void)arg;
	for (i = 0; i < 300; i++) {
		syncd_conflict two[2];

		if (!syncd_conflict_find("Nintendo DS", "Race", "Race.zip", "NDS", "Race.zip", two) ||
		    strcmp(two[0].by, "3TAAKFN") || strcmp(two[0].state, "Race.zip.auto.state") || !two[1].mine)
			__atomic_add_fetch(&racing_bad, 1, __ATOMIC_RELAXED);
	}
	return NULL;
}

/* An auto state as Diatom ends one: `label`, then its save mark, the
 * battery save `save` as the card has it (diatom/src/statefile.h) */
static void put_state(const char *path, const char *label, long ago, const char *save)
{
	unsigned char b[160], *m = b + sizeof b - 24;
	struct stat st;
	struct timeval tv[2];
	FILE *o;
	int i;

	memset(b, 0, sizeof b);
	snprintf((char *)b, 100, "%s", label);
	memcpy(m, "DSRM", 4);
	m[4] = save && !stat(save, &st) ? 3 : 1;
	for (i = 0; save && m[4] == 3 && i < 8; i++) {
		m[8 + i] = (unsigned char)((unsigned long long)st.st_size >> (8 * i));
		m[16 + i] = (unsigned char)((unsigned long long)st.st_mtime >> (8 * i));
	}
	if (!(o = fopen(path, "wb"))) return;
	fwrite(b, 1, sizeof b, o);
	fclose(o);
	gettimeofday(&tv[0], NULL);
	tv[0].tv_sec -= ago;
	tv[1] = tv[0];
	utimes(path, tv);
}

/* The file begins with `label` */
static bool begins(const char *path, const char *label)
{
	char b[100] = "";
	FILE *f = fopen(path, "rb");

	if (!f) return false;
	if (!fread(b, 1, sizeof b - 1, f)) b[0] = '\0';
	fclose(f);
	return !strncmp(b, label, strlen(label));
}

/* A file in `dir` (not below it) that begins with `label` */
static bool dir_holds(const char *dir, const char *label)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	char p[1600];
	bool found = false;

	if (!d) return false;
	while (!found && (e = readdir(d))) {
		snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
		found = e->d_name[0] != '.' && begins(p, label);
	}
	closedir(d);
	return found;
}

/* The stand-in's world, replaced whole: it reads the file at every request
 * and every 20 ms while an events request waits, and a file truncated and
 * not written yet reads as no world at all (every device gone, then back) */
static void world(const char *json)
{
	FILE *o = atomic_open(worldpath, 0644);

	if (o) {
		fputs(json, o);
		atomic_commit(o, worldpath);
	}
}

#ifndef SYNCD_CHECK_OLD
/* Passes until the job is done, 10 s at the most */
static syncd_job_state job_wait(const syncd_facts *f, syncd_job j)
{
	int i;

	for (i = 0; i < 200 && syncd_job_now(j) == SYNCD_JOB_RUNNING; i++) pass(f, 50);
	return syncd_job_now(j);
}

/* Passes until the list has `n` rows, 6 s at the most */
static int found_wait(const syncd_facts *f, syncd_found *out, int n)
{
	int i, got = 0;

	for (i = 0; i < 120 && (got = syncd_found_list(out, SYNCD_FOUND)) != n; i++) pass(f, 50);
	return got;
}

#define HEARD "VK3ZQ2M-TD5RWXA-H7QJ4LC-BN2PYEO-6MFUGKS-ZW3QD7R-XC4AHVN-TPL2WQY"
#define PEND  "AIR6LPZ-7K4PTTV-UXQSMUU-CPQ5YWH-OEDFIIQ-JUG777G-2YQXXR5-YD6AWQR"
#define NEW2  "Q4TGW7N-RJ2MPXE-5KZHCYA-DL3WQVS-N6BEUFR-7XTAJ2M-HQG5ZPC-WK3RENA"
#define SELF  "MFZWI3D-BONSGYC-YLTMRWG-C43ENR5-QXGZDMM-FZWI3DP-BONSGYY-LTMRWAD"
#define OTHER "P56IOI7-MZJNU2Y-IQGDREY-DM2MGTI-MGL3BXN-PQ6W5BM-TBBZ4TJ-XZWICQ2"
#define AWAY  "ZM4SRVR-7PQ2LNA-KD5WXHC-3MJTRVE-BQ2ZFYU-4NCXGAP-W2HKDLT-ERS6QMB"
#endif

int main(int argc, char **argv)
{
	char card[300], shared[300], user[300], dev[400], lib[400], port[16], fake[4096], saveenv[16];
	const char *systems[] = { "Game Boy Advance" }, *cores[] = { "mgba, gpsp" };
	syncd_facts f = { .radio = true, .network = true, .battery = 80 };
	long pid, t;
	int i;

	snprintf(scratch, sizeof scratch, "/tmp/zyperos-syncd-check-XXXXXX");
	if (!mkdtemp(scratch)) return 2;
	snprintf(card, sizeof card, "%s/card", scratch);
	snprintf(shared, sizeof shared, "%s/card/.userdata/shared", scratch);
	snprintf(user, sizeof user, "%s/card/.userdata/pixel2", scratch);
	mkdir(card, 0755);
	snprintf(dev, sizeof dev, "%s/card/.userdata", scratch);
	mkdir(dev, 0755);
	mkdir(shared, 0755);
	mkdir(user, 0755);
	P_CARD = card;
	P_SHARED = shared;
	P_USERDATA = user;
	snprintf(dev, sizeof dev, "%s/zyperos.db", user);
	snprintf(lib, sizeof lib, "%s/library.db", scratch);
	if (!db_init(dev, lib, NULL)) { fprintf(stderr, "syncd-check: no databases\n"); return 2; }
	snprintf(logpath, sizeof logpath, "%s/fake.log", scratch);
	snprintf(worldpath, sizeof worldpath, "%s/world.json", scratch);
	snprintf(port, sizeof port, "%d", free_port());
	snprintf(saveenv, sizeof saveenv, "%d", SAVE_MS);
	if (!realpath(argc > 1 ? argv[1] : "tools/sync-fake.py", fake)) return 2;
	setenv("ZYPEROS_SYNCTHING", fake, 1);
	setenv("ZYPEROS_SYNC_PORT", port, 1);
	setenv("ZYPEROS_SYNC_FAKE_LOG", logpath, 1);
	setenv("ZYPEROS_SYNC_FAKE_WORLD", worldpath, 1);
	setenv("ZYPEROS_SYNC_FAKE_SAVE_MS", saveenv, 1);
	/* A config made before, its states' folder keeping Syncthing's 1% free,
	 * on a full game card: 720 MB free of 118 GB */
	{
		char w[1200];

		snprintf(w, sizeof w, "{\"free_mb\": 720, \"total_mb\": 118000, \"seed_folders\": [{\"id\": \"zyperos-states\","
		         " \"label\": \"ZyperOS States\", \"path\": \"%s/.zyperos\", \"devices\": [{\"deviceID\":"
		         " \"MFZWI3D-BONSGYC-YLTMRWG-C43ENR5-QXGZDMM-FZWI3DP-BONSGYY-LTMRWAD\"}],"
		         " \"minDiskFree\": {\"value\": 1, \"unit\": \"%%\"}}],"
		         /* What the other device's Bios/ has: the same bios9.bin,
		          * another firmware.bin, a good scph5501.bin */
		         " \"bios_global\": {\"bios9.bin\": {\"size\": 4096, \"blocksHash\":"
		         " \"OjnmNwRXxB8b6IpJ9i4ZgBp1cObBdlBGydPSHGm1dP0=\"}, \"firmware.bin\": {\"size\": 262144,"
		         " \"blocksHash\": \"another\"}, \"scph5501.bin\": {\"size\": 524288, \"blocksHash\": \"x\"}}}",
		         shared);
		world(w);
	}

	syncd_init("Pixel 2 7F2A", false, systems, cores, 1);
#ifndef SYNCD_CHECK_OLD
	{
		static const cfg_firmware fw[] = {
			{ "bios7.bin", { 16384 } }, { "bios9.bin", { 4096 } },
			{ "firmware.bin", { 131072, 262144, 524288 } }, { "scph5501.bin", { 524288 } },
		};

		syncd_bios_sizes(fw, 4);
	}
#endif
	CHECK(!syncd_on() && syncd_run() == SR_OFF, "off as a card ships: nothing runs");
	pass(&f, 200);
	CHECK(!syncd_engine_pid(), "Sync off: no process");
#ifndef SYNCD_CHECK_OLD
	/* A cartridge's clock alone in its system's folder of Saves/ (Diatom
	 * writes a .rtc on every way out of a game with a clock, saved or not)
	 * and the game's save put in Saves/ after it: the save decides where the
	 * game's save is, so it is the one the game reads. A game with no save
	 * anywhere keeps its clock where it is. */
	{
		char p[700], want[700], sd[700];

		snprintf(p, sizeof p, "%s/Saves", card);
		mkdir(p, 0755);
		snprintf(p, sizeof p, "%s/Saves/Game Boy Color", card);
		mkdir(p, 0755);
		snprintf(p, sizeof p, "%s/Saves/Game Boy Color/Pokemon Gold.rtc", card);
		put(p, "a clock alone", 600);
		snprintf(p, sizeof p, "%s/Saves/Pokemon Gold.srm", card);
		put(p, "the save put in", 60);
		syncd_save_dir("Game Boy Color", "Pokemon Gold", sd, sizeof sd);
		snprintf(want, sizeof want, "%s/Saves", card);
		CHECK(!strcmp(sd, want), "Sync off, a clock alone in the system's folder and the save in Saves/: "
		      "the save's folder, got %s", sd);
		snprintf(p, sizeof p, "%s/Saves/Pokemon Gold.srm", card);
		unlink(p);
		syncd_save_dir("Game Boy Color", "Pokemon Gold", sd, sizeof sd);
		snprintf(want, sizeof want, "%s/Saves/Game Boy Color", card);
		CHECK(!strcmp(sd, want), "a game with no save anywhere: its clock's folder, got %s", sd);
	}
#endif

	/* A save the card had, flat in Saves/, for a game of the system */
	{
		char p[700];
		FILE *o;

		snprintf(p, sizeof p, "%s/Roms", card);
		mkdir(p, 0755);
		snprintf(p, sizeof p, "%s/Roms/Game Boy Advance", card);
		mkdir(p, 0755);
		snprintf(p, sizeof p, "%s/Roms/Game Boy Advance/Moss Knight.gba", card);
		if ((o = fopen(p, "w"))) fclose(o);
		snprintf(p, sizeof p, "%s/Saves", card);
		mkdir(p, 0755);
		snprintf(p, sizeof p, "%s/Saves/Moss Knight.srm", card);
		if ((o = fopen(p, "w"))) { fputs("the save", o); fclose(o); }
		/* and a game kept in a folder of the Roms folder */
		snprintf(p, sizeof p, "%s/Roms/Game Boy Advance/Hacks", card);
		mkdir(p, 0755);
		snprintf(p, sizeof p, "%s/Roms/Game Boy Advance/Hacks/Moss Knight DX.gba", card);
		if ((o = fopen(p, "w"))) fclose(o);
		snprintf(p, sizeof p, "%s/Saves/Moss Knight DX.srm", card);
		if ((o = fopen(p, "w"))) { fputs("the hack's", o); fclose(o); }
	}
#ifndef SYNCD_CHECK_OLD
	/* This card's Bios/: bios9.bin as the other's, its own firmware.bin, a
	 * bios7.bin only it has, and a scph5501.bin of a wrong size */
	{
		char p[700];
		FILE *o;
		int k;

		snprintf(p, sizeof p, "%s/Bios", card);
		mkdir(p, 0755);
		snprintf(p, sizeof p, "%s/Bios/bios9.bin", card);
		if ((o = fopen(p, "wb"))) { for (k = 0; k < 4096; k++) fputc((k * 3) & 0xFF, o); fclose(o); }
		snprintf(p, sizeof p, "%s/Bios/firmware.bin", card);
		if ((o = fopen(p, "wb"))) { for (k = 0; k < 262144; k++) fputc((k * 5) & 0xFF, o); fclose(o); }
		snprintf(p, sizeof p, "%s/Bios/bios7.bin", card);
		if ((o = fopen(p, "wb"))) { for (k = 0; k < 16384; k++) fputc(k & 0xFF, o); fclose(o); }
		snprintf(p, sizeof p, "%s/Bios/scph5501.bin", card);
		if ((o = fopen(p, "wb"))) fclose(o);
	}
#endif
	TIMED("Sync turned on", syncd_set_on(true));
	pass(&f, 40);
#ifndef SYNCD_CHECK_OLD
	{
		char v[96];

		syncd_value(v, sizeof v);
		CHECK(syncd_starting() && !strcmp(v, T(S_SYNC_STARTING)),
		      "Sync on, Syncthing not answering yet: Starting, got \"%s\"", v);
	}
#endif
	{
		char p[700];
		struct stat st;

		snprintf(p, sizeof p, "%s/Saves/Game Boy Advance/Moss Knight.srm", card);
		for (i = 0; i < 100 && stat(p, &st); i++) pass(&f, 50);
		CHECK(!stat(p, &st) && st.st_size == 8, "Sync on: the save copied into its system's folder");
		snprintf(p, sizeof p, "%s/Saves/Moss Knight.srm", card);
		CHECK(!stat(p, &st) && st.st_size == 8, "and the one in Saves/ left as it was");
#ifndef SYNCD_CHECK_OLD
		snprintf(p, sizeof p, "%s/Saves/Game Boy Advance/Moss Knight DX.srm", card);
		CHECK(!stat(p, &st) && st.st_size == 10, "a game in a folder of its Roms folder: its save copied too");
#endif
	}
	for (i = 0; i < 200 && !syncd_ready(); i++) pass(&f, 50);
	pid = syncd_engine_pid();
	CHECK(syncd_ready() && pid > 0 && state_of(pid) != 'T', "on with a network: started and answering (pid %ld)", pid);
#ifndef SYNCD_CHECK_OLD
	/* Sync on: the save put in Saves/ after a clock alone in the system's
	 * folder is copied in, its clock with it over the one alone */
	{
		char p[700], want[700], sd[700];

		snprintf(p, sizeof p, "%s/Saves/Pokemon Gold.srm", card);
		put(p, "the save put in", 60);
		snprintf(p, sizeof p, "%s/Saves/Pokemon Gold.rtc", card);
		put(p, "its clock", 60);
		syncd_save_dir("Game Boy Color", "Pokemon Gold", sd, sizeof sd);
		snprintf(want, sizeof want, "%s/Saves/Game Boy Color", card);
		snprintf(p, sizeof p, "%s/Saves/Game Boy Color/Pokemon Gold.srm", card);
		CHECK(!strcmp(sd, want) && holds(p, "the save put in"),
		      "Sync on, a clock alone in the system's folder: the save put in Saves/ copied in and read");
		snprintf(p, sizeof p, "%s/Saves/Game Boy Color/Pokemon Gold.rtc", card);
		CHECK(holds(p, "its clock"), "its clock with it, over the one alone");
		snprintf(p, sizeof p, "%s/Saves/Pokemon Gold.srm", card);
		CHECK(holds(p, "the save put in"), "and the one in Saves/ left as it was");
	}
#endif
	for (i = 0; i < 100 && !log_count("PUT /rest/config/folders", "zyperos-states"); i++) pass(&f, 50);
	pass(&f, 1200);
	CHECK(log_has("PATCH /rest/config/options") && log_count("PUT /rest/config/folders", "zyperos-states"),
	      "configured, and its folders sent");
	CHECK(log_count("PUT /rest/config/folders", NULL) == 1,
	      "every folder in one change of its config, not one change a folder: %d changes",
	      log_count("PUT /rest/config/folders", NULL));
	CHECK(!log_count("PUT /rest/config/folders", "P56IOI7-MZJNU2Y"), "no folder shared with the device nobody confirmed");
#ifndef SYNCD_CHECK_OLD
	/* A folder shared by a version before had fewer ignore lines, and its
	 * config is not sent again: the lines are, for it alone */
	{
		static const char GBA[] = "POST /rest/db/ignores?folder=zyperos-saves-game-boy-advance";
		char p[700];
		FILE *o;
		int puts = log_count("PUT /rest/config/folders", NULL), all = log_count("POST /rest/db/ignores", NULL),
		    one = log_count(GBA, NULL);

		snprintf(p, sizeof p, "%s/Saves/Game Boy Advance/.stignore", card);
		CHECK(one == 1 && has_text(p, "*.srm.unread*\n"), "a system's saves sent with their ignore lines");
		if ((o = fopen(p, "w"))) {
			fputs("*.zyperos-new\n", o);
			fclose(o);
		}
		syncd_set_group(SG_STATES, true);
		for (i = 0; i < 100 && log_count(GBA, NULL) == one; i++) pass(&f, 50);
		CHECK(has_text(p, "*.zyperos-new\n") && has_text(p, "*.srm.unread*\n"), "the line it had not is there");
		syncd_set_group(SG_STATES, true);
		pass(&f, 600);
		CHECK(log_count(GBA, NULL) == one + 1 && log_count("POST /rest/db/ignores", NULL) == all + 1 &&
		      log_count("PUT /rest/config/folders", NULL) == puts,
		      "sent once, for that folder alone, no config changed: %d, %d and %d",
		      log_count(GBA, NULL) - one, log_count("POST /rest/db/ignores", NULL) - all,
		      log_count("PUT /rest/config/folders", NULL) - puts);
	}
	/* The BIOS group (src/syncbios.h): Bios/ shared with no delete taken,
	 * scanned when Sync asks; every file of it held from Syncthing's first
	 * scan, then decided once the other device's list is in */
	{
		char p[700], q[700];
		struct stat st;

		CHECK(log_count("PUT /rest/config/folders", "\"id\":\"zyperos-bios\"") &&
		      log_count("PUT /rest/config/folders", "\"ignoreDelete\":true") &&
		      log_count("PUT /rest/config/folders", "\"fsWatcherEnabled\":false"),
		      "Bios/ sent, no delete from another device taken, no watcher");
		CHECK(log_count("STIGNORE", "/bios7.bin|") && log_count("STIGNORE", "/bios9.bin|") &&
		      log_count("STIGNORE", "/firmware.bin|") && log_count("STIGNORE", "/scph5501.bin|"),
		      "every file of Bios/ held before Syncthing's first scan of it");
		for (i = 0; i < 100 && !log_has("POST /rest/db/scan?folder=zyperos-bios"); i++) pass(&f, 50);
		snprintf(p, sizeof p, "%s/Bios/firmware.bin", card);
		snprintf(q, sizeof q, "%s/Bios/scph5501.bin", card);
		CHECK(stat(p, &st) && stat(q, &st), "rule 3: another firmware.bin shared, this one set aside; rule 2: the "
		      "wrong-size scph5501.bin set aside for the good one");
		snprintf(p, sizeof p, "%s/Bios/bios9.bin", card);
		snprintf(q, sizeof q, "%s/Bios/bios7.bin", card);
		CHECK(!stat(p, &st) && !stat(q, &st), "the same bios9.bin and the bios7.bin only this one has: shared, in place");
		snprintf(p, sizeof p, "%s/Bios/.stversions", card);
		CHECK(conflicts_in(p) == 0 && dir_has(p, "firmware~") && dir_has(p, "scph5501~"),
		      "both in the older copies, no conflict copy");
		snprintf(p, sizeof p, "%s/Bios/.stignore", card);
		CHECK(!has_text(p, "/bios9.bin") && !has_text(p, "/bios7.bin") && !has_text(p, "held"),
		      "nothing held any more");
		CHECK(log_has("POST /rest/db/scan?folder=zyperos-bios"), "then scanned");
	}
	/* One game's cheats in two cases, the other device's spelling the
	 * newer (src/synccase.h): Syncthing stuck on it (Syncing 99%, 2 files),
	 * then this card's folder renamed to it, scanned, and nothing needed */
	{
		char p[900], w[2400], v[96], seen[96] = "";
		const char *dirs[] = { "Cheats", "Cheats/Genesis", "Cheats/Genesis/.libretro",
		                       "Cheats/Genesis/.libretro/Sonic the Hedgehog (USA, Europe)" };
		FILE *o;
		int k;

		for (k = 0; k < 4; k++) {
			snprintf(p, sizeof p, "%s/%s", card, dirs[k]);
			mkdir(p, 0755);
		}
		snprintf(p, sizeof p, "%s/%s/Sonic.cht", card, dirs[3]);
		if ((o = fopen(p, "w"))) { fputs("cheats = 1\n", o); fclose(o); }
		snprintf(w, sizeof w, "{\"free_mb\": 720, \"total_mb\": 118000, \"case_clash\": {\"folder\": \"zyperos-cheats\","
		         " \"root\": \"%s/Cheats\", \"local\": \"Genesis/.libretro/Sonic the Hedgehog (USA, Europe)\","
		         " \"remote\": \"Genesis/.libretro/Sonic The Hedgehog (USA, Europe)\", \"file\": \"Sonic.cht\","
		         " \"local_time\": \"2026-12-12T10:00:00Z\", \"remote_time\": \"2026-12-12T11:00:00Z\"}}", card);
		world(w);
		snprintf(p, sizeof p, "%s/Cheats/Genesis/.libretro", card);
		/* the name itself: the temporary between the two renames
		 * (synccase_rename) begins with it too */
		for (i = 0; i < 100 && !dir_has_name(p, "Sonic The Hedgehog (USA, Europe)"); i++) {
			pass(&f, 50);
			syncd_value(v, sizeof v);
			if (strstr(v, "99")) snprintf(seen, sizeof seen, "%s", v);
		}
		CHECK(dir_has_name(p, "Sonic The Hedgehog (USA, Europe)") && !dir_has(p, "Sonic the Hedgehog"),
		      "the card's folder renamed to the other device's spelling, the newer");
		snprintf(p, sizeof p, "%s/Cheats/Genesis/.libretro/Sonic The Hedgehog (USA, Europe)/Sonic.cht", card);
		CHECK(has_text(p, "cheats = 1"), "its cheats in it");
		for (i = 0; i < 60 && !log_has("POST /rest/db/scan?folder=zyperos-cheats"); i++) pass(&f, 50);
		CHECK(log_has("POST /rest/db/scan?folder=zyperos-cheats"), "then the folder scanned");
		for (i = 0; i < 40; i++) pass(&f, 50);
		syncd_value(v, sizeof v);
		CHECK(seen[0] && !strstr(v, "99"), "stuck at \"%s\" before, \"%s\" now: nothing needed", seen, v);
		/* Auto Off waits while Sync works (src/taskhold.h): here while a
		 * game's start waits on it (a newer state of the game on the other
		 * device), a state that lasts until the start goes on; and no longer
		 * then: no timer of Sync's own, the note simply not said again */
		{
			char from[SYNCD_NAME];
			task_id who = TASK_COUNT;
			int pct;

			world("{\"free_mb\": 720, \"total_mb\": 118000, \"incoming\": {\"folder\": \"zyperos-states\","
			      " \"file\": \"Genesis/Sonic the Hedgehog (USA, Europe).auto.state\", \"from\": \"" OTHER "\","
			      " \"seq\": 4}}");
			pass(&f, 300);
			task_reset();
			syncd_fetching("Genesis", "Sonic the Hedgehog (USA, Europe)", "Sonic the Hedgehog (USA, Europe)", "",
			               from, sizeof from, &pct);
			pass(&f, 200);
			CHECK(task_noted(plat_now_ms(), &who) && who == TASK_SYNC, "Auto Off held while a start waits on Sync: %s",
			      task_holding(NULL, plat_now_ms()) ? task_holding(NULL, plat_now_ms()) : "nothing");
			syncd_fetch_done();
			world(w);
			pass(&f, TASK_HOLD_MS + 300);
			CHECK(!task_noted(plat_now_ms(), NULL), "Auto Off no longer held once nothing waits: %s",
			      task_holding(NULL, plat_now_ms()) ? task_holding(NULL, plat_now_ms()) : "nothing");
		}
		/* A game writes its files again under its own spelling (Linux's
		 * exfat names a file replaced by a rename as it was last looked up):
		 * as the game ends, before Syncthing goes on, the shared name is back */
		snprintf(p, sizeof p, "%s/sync/case-names.txt", user);
		CHECK(has_text(p, "Genesis/.libretro/Sonic The Hedgehog (USA, Europe)"), "the renamed name kept on the card");
		{
			char a2[900], b2[900];

			snprintf(a2, sizeof a2, "%s/Cheats/Genesis/.libretro/Sonic The Hedgehog (USA, Europe)", card);
			snprintf(b2, sizeof b2, "%s/Cheats/Genesis/.libretro/x.zyperos-new", card);
			syncd_game_begin();
			pass(&f, 100);
			CHECK(!rename(a2, b2), "a game's write");
			snprintf(a2, sizeof a2, "%s/Cheats/Genesis/.libretro/Sonic the Hedgehog (USA, Europe)", card);
			CHECK(!rename(b2, a2), "under its own spelling");
			syncd_game_end("Genesis");
			snprintf(p, sizeof p, "%s/Cheats/Genesis/.libretro", card);
			CHECK(dir_has(p, "Sonic The Hedgehog") && !dir_has(p, "Sonic the Hedgehog"),
			      "as the game ends, the shared name back before Syncthing goes on");
			pass(&f, 200);
		}
	}
#endif
	/* Free space in MB, never Syncthing's 1% (1.2 GB of this card): for its
	 * database, and every folder, the one a config made before too */
	CHECK(log_count("PATCH /rest/config/options", "\"minHomeDiskFree\":{\"value\":64,\"unit\":\"MB\"}"),
	      "the database's free space in MB");
	CHECK(log_count("PUT /rest/config/folders", "\"id\":\"zyperos-states\"") &&
	      !log_count("PUT /rest/config/folders", "\"unit\":\"%\"") &&
	      log_count("PUT /rest/config/folders", "\"minDiskFree\":{\"value\":64,\"unit\":\"MB\"}"),
	      "every folder's free space in MB, the one kept at 1%% before too");
#ifndef SYNCD_CHECK_OLD
	{
		char v[96];
		long freemb, needmb;

		pass(&f, 1200);
		syncd_value(v, sizeof v);
		CHECK(syncd_trouble(NULL, NULL) == SYNCD_TROUBLE_NONE && strcmp(v, T(S_SYNC_VALUE_CARD_FULL)),
		      "720 MB free: every folder syncs, got \"%s\"", v);
		/* The card really full: said, with what is free and what Sync
		 * needs, never Not Synced Yet */
		world("{\"free_mb\": 10, \"total_mb\": 118000}");
		for (i = 0; i < 60 && syncd_trouble(NULL, NULL) == SYNCD_TROUBLE_NONE; i++) pass(&f, 50);
		syncd_value(v, sizeof v);
		CHECK(syncd_trouble(&freemb, &needmb) == SYNCD_TROUBLE_SPACE && freemb == 10 && needmb == 64 &&
		      !strcmp(v, T(S_SYNC_VALUE_CARD_FULL)),
		      "10 MB free: Card almost full, 10 MB free of the 64 it needs, got \"%s\", %ld, %ld", v, freemb, needmb);
		world("{\"free_mb\": 720, \"total_mb\": 118000}");
		for (i = 0; i < 60 && syncd_trouble(NULL, NULL) != SYNCD_TROUBLE_NONE; i++) pass(&f, 50);
		CHECK(syncd_trouble(NULL, NULL) == SYNCD_TROUBLE_NONE, "room again: no longer said");
		/* Every folder idle, the Lists folder empty, the connected device
		 * needing nothing: Up to Date, and synced; one folder that said
		 * Scanning and whose end only its summary said is idle too */
		world("{\"free_mb\": 720, \"total_mb\": 118000, \"scan_stuck\": \"zyperos-states\"}");
		{
			syncd_device d[SYNCD_DEVICES];
			int nd, k, other = -1;

			syncd_watch(true);
			pass(&f, 2500);
			nd = syncd_devices(d, SYNCD_DEVICES);
			for (k = 0; k < nd; k++)
				if (!strncmp(d[k].id, "P56IOI7", 7)) other = k;
			syncd_value(v, sizeof v);
			CHECK(!syncd_scanning(), "a scan's end said only by its summary: not Scanning");
			CHECK(other >= 0 && d[other].connected && d[other].known && !d[other].to_send && !d[other].to_get,
			      "the connected device, every folder idle, one empty: Up to Date");
			/* It shares nothing: nobody confirmed it. No paired device: the
			 * row is never Up to Date for it */
			CHECK(other >= 0 && !d[other].paired && strcmp(v, T(S_SYNC_UP_TO_DATE)),
			      "a device nobody confirmed is no paired device: the row never Up to Date, got \"%s\"", v);
			syncd_watch(false);
		}
	}
#endif

#ifndef SYNCD_CHECK_OLD
	/* Add a Phone or Computer: one heard on the Wi-Fi, one asking by
	 * name; not this one, nor the one Syncthing has */
	{
		syncd_found l[SYNCD_FOUND];
		int n;

		world("{\"discovery\": {\"" SELF "\": {\"addresses\": [\"tcp://192.168.1.9:22000\"]},"
		      " \"" OTHER "\": {\"addresses\": [\"tcp://192.168.1.12:22000\"]},"
		      " \"" HEARD "\": {\"addresses\": [\"tcp://[fe80::1]:22000\", \"tcp://192.168.1.40:22000\"]}},"
		      " \"pending\": {\"" PEND "\": {\"name\": \"Den PC\", \"address\": \"192.168.1.23:22000\"}}}");
		syncd_look(true);
		n = found_wait(&f, l, 2);
		CHECK(n == 2, "the list: the one heard and the one asking, got %d", n);
		CHECK(n >= 1 && !strcmp(l[0].id, PEND) && !strcmp(l[0].name, "Den PC") && !strcmp(l[0].short_id, "AIR6LPZ") &&
		      l[0].asks, "the one asking, by its name and the first seven of its ID");
		CHECK(n >= 2 && !strcmp(l[1].id, HEARD) && !l[1].name[0] && !strcmp(l[1].addr, "192.168.1.40") &&
		      !strcmp(l[1].short_id, "VK3ZQ2M") && !l[1].asks, "the one heard, by its IPv4 address and its ID");
		/* A new one heard first in Syncthing's answer comes after them */
		world("{\"discovery\": {\"" NEW2 "\": {\"addresses\": [\"tcp://192.168.1.77:22000\"]},"
		      " \"" HEARD "\": {\"addresses\": [\"tcp://192.168.1.40:22000\"]}},"
		      " \"pending\": {\"" PEND "\": {\"name\": \"Den PC\", \"address\": \"192.168.1.23:22000\"}}}");
		n = found_wait(&f, l, 3);
		CHECK(n == 3 && !strcmp(l[0].id, PEND) && !strcmp(l[1].id, HEARD) && !strcmp(l[2].id, NEW2),
		      "the list changing: each one where it was, the new one after them");
		world("{\"discovery\": {\"" NEW2 "\": {\"addresses\": [\"tcp://192.168.1.77:22000\"]}},"
		      " \"pending\": {\"" PEND "\": {\"name\": \"Den PC\", \"address\": \"192.168.1.23:22000\"}}}");
		n = found_wait(&f, l, 2);
		CHECK(n == 2 && !strcmp(l[0].id, PEND) && !strcmp(l[1].id, NEW2), "one gone: off the list, the rest in order");

		/* The one asking picked: added by its name, and nothing more until
		 * the player checks its ID here once it connected */
		{
			syncd_job j;
			char trusted[1200], id[SYNCD_ID];

			TIMED("a computer picked", j = syncd_hub_pick(&l[0]));
			CHECK(job_wait(&f, j) == SYNCD_JOB_DONE, "picked: Syncthing has it");
			CHECK(log_count("PUT /rest/config/devices/AIR6LPZ", "\"introducer\":false") &&
			      log_count("PUT /rest/config/devices/AIR6LPZ", "\"name\":\"Den PC\""),
			      "added by its name, not as an introducer");
			pass(&f, 1200);
			db_get_str(db_dev(), "sync.trusted", trusted, sizeof trusted, "");
			CHECK(!strstr(trusted, "AIR6LPZ") && !log_count("PUT /rest/config/folders", PEND) &&
			      syncd_hub_state(NULL, 0, NULL, 0) == SYNCD_HUB_WAITING,
			      "picked: not trusted, no folder for it, until it connects and the player checks it");
			n = found_wait(&f, l, 1);
			CHECK(n == 1 && !strcmp(l[0].id, NEW2), "and off the list: Syncthing has it");
			/* It connects: its ID for the player; A on it trusts it */
			world("{\"discovery\": {\"" NEW2 "\": {\"addresses\": [\"tcp://192.168.1.77:22000\"]}},"
			      " \"connected\": [\"" PEND "\"]}");
			for (i = 0; i < 100 && syncd_hub_state(NULL, 0, id, sizeof id) != SYNCD_HUB_CONNECTED; i++) pass(&f, 50);
			CHECK(syncd_hub_state(NULL, 0, id, sizeof id) == SYNCD_HUB_CONNECTED && !strcmp(id, PEND),
			      "connected: its ID to check, still not trusted");
			db_get_str(db_dev(), "sync.trusted", trusted, sizeof trusted, "");
			CHECK(!strstr(trusted, "AIR6LPZ") && !log_count("PUT /rest/config/folders", PEND),
			      "connected and not confirmed: nothing shared with it");
			TIMED("a computer confirmed", j = syncd_hub_confirm());
			CHECK(job_wait(&f, j) == SYNCD_JOB_DONE &&
			      log_count("PUT /rest/config/devices/AIR6LPZ", "\"introducer\":true"),
			      "confirmed: the handhelds' introducer");
			db_get_str(db_dev(), "sync.trusted", trusted, sizeof trusted, "");
			CHECK(strstr(trusted, "AIR6LPZ") && log_count("PUT /rest/config/folders", NULL) == 2 &&
			      log_count("PUT /rest/config/folders", PEND),
			      "confirmed: trusted, the folders shared with it in one change: %d changes",
			      log_count("PUT /rest/config/folders", NULL));
			for (i = 0; i < 100 && syncd_hub_state(NULL, 0, NULL, 0) != SYNCD_HUB_LINKED; i++) pass(&f, 50);
			CHECK(syncd_hub_state(NULL, 0, NULL, 0) == SYNCD_HUB_LINKED, "sharing a folder back: linked");
			syncd_hub_stop();
			pass(&f, 600);
			CHECK(!log_has("DELETE /rest/config/devices/AIR6LPZ"), "linked: it stays as the page closes");

			/* Up to date, the row as MENU shows it with no page open: Den
			 * PC, the one paired device, connected and needing nothing */
			{
				char v[96], want[96], last[32], ids[96][96];
				syncd_device dl[SYNCD_DEVICES];
				syncd_job nj, nj2;
				long long t1, t2;
				int k, nd, aw = -1, mark, nplan, missing = 0, raw_bios = 0, at;

				for (i = 0; i < 100; i++) {
					pass(&f, 50);
					syncd_value(v, sizeof v);
					if (!strcmp(v, T(S_SYNC_UP_TO_DATE))) break;
				}
				CHECK(!strcmp(v, T(S_SYNC_UP_TO_DATE)),
				      "every paired device reached and needing nothing: Up to date, got \"%s\"", v);
				db_get_str(db_dev(), "sync.last", last, sizeof last, "0");
				t1 = strtoll(last, NULL, 10);
				CHECK(t1 > 0 && t1 >= (long long)time(NULL) - 3, "with its time, the check's (%lld s ago)",
				      (long long)time(NULL) - t1);
				/* A later check renews it, nothing moved: Sync Now's */
				sleep(2);
				TIMED("Sync Now", nj = syncd_sync_now());
				CHECK(nj && job_wait(&f, nj) == SYNCD_JOB_DONE, "Sync Now with Den PC connected: done");
				pass(&f, 300);
				db_get_str(db_dev(), "sync.last", last, sizeof last, "0");
				t2 = strtoll(last, NULL, 10);
				syncd_value(v, sizeof v);
				CHECK(t2 >= t1 + 2 && !strcmp(v, T(S_SYNC_UP_TO_DATE)),
				      "a later check with nothing moved: still Up to date, its time renewed (%lld s on), got \"%s\"",
				      t2 - t1, v);
				CHECK(!log_has("POST /rest/system/pause"), "every paired device connected: nothing paused");

				/* A server Den PC introduced, paired through it, away: last
				 * seen 3 h ago (Syncthing's lastSeen) */
				world("{\"connected\": [\"" PEND "\"], \"devices\": [{\"deviceID\": \"" AWAY "\", \"name\":"
				      " \"Zima Server\", \"introducedBy\": \"" PEND "\"}], \"seen\": {\"" AWAY "\": 10920}}");
				for (i = 0; i < 100; i++) {
					pass(&f, 50);
					syncd_value(v, sizeof v);
					if (strcmp(v, T(S_SYNC_UP_TO_DATE))) break;
				}
				nd = syncd_devices(dl, SYNCD_DEVICES);
				for (k = 0; k < nd; k++)
					if (!strcmp(dl[k].id, AWAY)) aw = k;
				CHECK(aw >= 0 && dl[aw].paired && !dl[aw].connected &&
				      llabs((long long)time(NULL) - 10920 - dl[aw].seen) <= 5,
				      "the server: paired through Den PC, not connected, last seen 3 h ago (%lld s)",
				      aw >= 0 ? (long long)time(NULL) - dl[aw].seen : -1LL);
				CHECK(!strcmp(v, T(S_SYNC_VALUE_NOW)),
				      "not every device reached: no longer Up to date, Synced just now with Den PC; the engine on "
				      "under %d s, so the server not named yet, got \"%s\"", SYNCSTAT_AWAY_S, v);
				/* The engine as if it ran SYNCSTAT_AWAY_S more: named */
				clock_skip += SYNCSTAT_AWAY_S * 1000u;
				pass(&f, 100);
				syncd_value(v, sizeof v);
				snprintf(want, sizeof want, T(S_SYNC_VALUE_AWAY), "Zima Server");
				CHECK(!strcmp(v, want), "the engine on %d s, the server away 3 h: \"%s\", got \"%s\"",
				      SYNCSTAT_AWAY_S, want, v);

				/* Sync Now: one job for two presses, running until the
				 * server is paused and resumed (two changes of the config, a
				 * second each here) and every folder scanned */
				mark = log_lines();
				TIMED("Sync Now", nj = syncd_sync_now());
				TIMED("Sync Now again", nj2 = syncd_sync_now());
				CHECK(nj && nj2 == nj && syncd_sync_now_running(), "Sync Now: running, one job for two presses");
				CHECK(job_wait(&f, nj) == SYNCD_JOB_DONE && !syncd_sync_now_running(), "and done, no longer running");
				at = log_line_of(mark, "POST /rest/system/pause?device=" AWAY);
				CHECK(at >= 0 && log_line_of(at, "POST /rest/system/resume?device=" AWAY) > at,
				      "the server away: paused, then resumed (Syncthing dials it at once)");
				CHECK(log_line_of(mark, "POST /rest/system/pause?device=" PEND) < 0 &&
				      log_line_of(mark, "POST /rest/system/pause?device=" OTHER) < 0,
				      "Den PC connected, the device nobody confirmed: neither paused");
				nplan = plan_ids(ids, 96);
				for (k = 0; k < nplan; k++) {
					char needle[200];

					snprintf(needle, sizeof needle, "POST /rest/db/scan?folder=%.*s ", (int)sizeof ids[k] - 1, ids[k]);
					if (!strcmp(ids[k], "zyperos-bios")) raw_bios = log_line_of(mark, needle) >= 0;
					else if (log_line_of(mark, needle) < 0) {
						missing++;
						fprintf(stderr, "  not scanned: %s\n", ids[k]);
					}
				}
				CHECK(nplan >= 4 && !missing, "every folder of the plan scanned (%d folders, %d not)", nplan, missing);
				(void)raw_bios;
				/* The server back: everyone reached, Up to date */
				world("{\"connected\": [\"" PEND "\", \"" AWAY "\"], \"devices\": [{\"deviceID\": \"" AWAY "\","
				      " \"name\": \"Zima Server\", \"introducedBy\": \"" PEND "\"}]}");
				for (i = 0; i < 100; i++) {
					pass(&f, 50);
					syncd_value(v, sizeof v);
					if (!strcmp(v, T(S_SYNC_UP_TO_DATE))) break;
				}
				CHECK(!strcmp(v, T(S_SYNC_UP_TO_DATE)), "the server back: Up to date, got \"%s\"", v);
				/* A power-off between Sync Now's two changes left it paused:
				 * resumed as the devices are read */
				k = log_count("POST /rest/system/resume?device=" AWAY, NULL);
				world("{\"connected\": [\"" PEND "\", \"" AWAY "\"], \"devices\": [{\"deviceID\": \"" AWAY "\","
				      " \"name\": \"Zima Server\", \"introducedBy\": \"" PEND "\"}], \"left_paused\": [\"" AWAY "\"]}");
				for (i = 0; i < 100 && log_count("POST /rest/system/resume?device=" AWAY, NULL) == k; i++) pass(&f, 50);
				CHECK(log_count("POST /rest/system/resume?device=" AWAY, NULL) == k + 1,
				      "a device left paused: resumed as the devices are read");
				for (i = 0; i < 100; i++) {
					pass(&f, 50);
					syncd_value(v, sizeof v);
					if (!strcmp(v, T(S_SYNC_UP_TO_DATE))) break;
				}
				CHECK(!strcmp(v, T(S_SYNC_UP_TO_DATE)), "and reached again: Up to date, got \"%s\"", v);
				world("{\"connected\": [\"" PEND "\"]}");
				pass(&f, 300);
			}

			/* One picked that never connects, and one that connects and is
			 * not confirmed: the page closed, nothing trusted, taken out */
			{
				syncd_found nf;

				memset(&nf, 0, sizeof nf);
				snprintf(nf.id, sizeof nf.id, "%s", NEW2);
				j = syncd_hub_pick(&nf);
				job_wait(&f, j);
				syncd_hub_stop();
				pass(&f, 600);
				db_get_str(db_dev(), "sync.trusted", trusted, sizeof trusted, "");
				CHECK(!strstr(trusted, "Q4TGW7N") && log_has("DELETE /rest/config/devices/Q4TGW7N") &&
				      !log_count("PUT /rest/config/folders", NEW2),
				      "picked, never connected, left: not trusted, taken out, no folder");
				world("{\"connected\": [\"" PEND "\", \"" NEW2 "\"]}");
				j = syncd_hub_pick(&nf);
				job_wait(&f, j);
				for (i = 0; i < 100 && syncd_hub_state(NULL, 0, NULL, 0) != SYNCD_HUB_CONNECTED; i++) pass(&f, 50);
				CHECK(syncd_hub_state(NULL, 0, NULL, 0) == SYNCD_HUB_CONNECTED, "the other connects");
				syncd_hub_stop();
				pass(&f, 600);
				db_get_str(db_dev(), "sync.trusted", trusted, sizeof trusted, "");
				CHECK(!strstr(trusted, "Q4TGW7N") && log_count("DELETE /rest/config/devices/Q4TGW7N", NULL) == 2 &&
				      !log_count("PUT /rest/config/folders", NEW2),
				      "connected, not confirmed, left: not trusted, taken out, no folder");
			}

			/* An address from the network that is no plain address never
			 * reaches a request's body */
			world("{\"discovery\": {\"" HEARD "\": {\"addresses\": [\"tcp://1.2.3.4}{\\\"x\\\":1:22000\"]}},"
			      " \"pending\": {\"" NEW2 "\": {\"name\": \"Evil \\\"Box\\\"\","
			      " \"address\": \"1.2.3.4\\\",\\\"autoAcceptFolders\\\":true,\\\"x\\\":\\\"1:22000\"}}}");
			n = found_wait(&f, l, 2);
			CHECK(n == 2 && !l[0].addr[0] && !l[1].addr[0], "a found device's address with quotes or braces: none (%d, \"%s\")",
		      n, n ? l[0].addr : "");
			for (i = 0; i < n && strcmp(l[i].id, NEW2); i++) { }
			if (i < n) {
				j = syncd_hub_pick(&l[i]);
				job_wait(&f, j);
				CHECK(log_count("PUT /rest/config/devices/Q4TGW7N", "\"addresses\":[\"dynamic\"]") &&
				      !log_count("PUT /rest/config/devices/Q4TGW7N", "autoAcceptFolders") &&
				      log_count("PUT /rest/config/devices/Q4TGW7N", "Evil \\\"Box\\\""),
				      "and never in the body; its name escaped");
				syncd_hub_stop();
			}
			syncd_look(false);
			world("{}");
			/* Stop Syncing */
			TIMED("a device taken out", j = syncd_device_remove(PEND));
			CHECK(job_wait(&f, j) == SYNCD_JOB_DONE && log_has("DELETE /rest/config/devices/AIR6LPZ"),
			      "Stop Syncing: out of Syncthing's devices");
			CHECK(log_count("PUT /rest/config/folders", NULL) == 3, "and the folders no longer shared with it");
		}
	}
#else
	TIMED("a computer accepted", syncd_away_accept("AIR6LPZ-7K4PTTV-UXQSMUU-CPQ5YWH-OEDFIIQ-JUG777G-2YQXXR5-YD6AWQR",
	                                               "Den PC"));
	pass(&f, 3000);
	TIMED("a device taken out", syncd_device_remove("AIR6LPZ-7K4PTTV-UXQSMUU-CPQ5YWH-OEDFIIQ-JUG777G-2YQXXR5-YD6AWQR"));
	pass(&f, 3000);
#endif
	TIMED("a group turned off", syncd_set_group(SG_STATES, false));
	pass(&f, 1500);
	TIMED("a group turned on", syncd_set_group(SG_STATES, true));
	pass(&f, 1500);

	/* A game */
	syncd_game_begin();
	CHECK(state_of(pid) == 'T', "a game starts: the process stopped, got %c", state_of(pid));
	t = ticks_of(pid);
	pass(&f, 1500);
	CHECK(state_of(pid) == 'T', "and stopped at every pass of the game");
	if (t >= 0) CHECK(ticks_of(pid) == t, "no CPU at all while stopped: %ld ticks, then %ld", t, ticks_of(pid));
#ifndef SYNCD_CHECK_OLD
	{
		syncd_job before = syncd_job_last(), last;

		TIMED("a game's end", syncd_game_end("Game Boy Advance"));
		CHECK(state_of(pid) != 'T', "the game ends: it goes on");
		/* Its scans are jobs for Sync's thread, put as the game ends,
		 * before anything else; waited for by the engine's own word that
		 * they ran, not by a count of passes, which a loaded computer
		 * outran (3 s, 2026-12-13) */
		last = syncd_job_last();
		CHECK(last != before, "the game's end puts its folders' scans");
		for (i = 0; i < 1200 && syncd_job_now(last) == SYNCD_JOB_RUNNING; i++) pass(&f, 50);
		CHECK(syncd_job_now(last) != SYNCD_JOB_RUNNING, "the game's scans ran (%d passes)", i);
	}
#else
	TIMED("a game's end", syncd_game_end("Game Boy Advance"));
	CHECK(state_of(pid) != 'T', "the game ends: it goes on");
	for (i = 0; i < 60 && !log_has("POST /rest/db/scan?folder=zyperos-states"); i++) pass(&f, 50);
#endif
	CHECK(log_has("POST /rest/db/scan?folder=zyperos-saves-game-boy-advance") &&
	      log_has("POST /rest/db/scan?folder=zyperos-states"), "the game's folders scanned at once");

	/* The battery, the heat, the network */
	f.battery = 17;
	pass(&f, 100);
	CHECK(state_of(pid) != 'T' && syncd_run() == SR_RUN, "17%% off the charger: runs");
	f.battery = 4;
	pass(&f, 100);
	CHECK(state_of(pid) == 'T' && syncd_run() == SR_WAIT_BATTERY, "off the charger under 5%%: waits, stopped");
	f.battery = 5;
	pass(&f, 100);
	CHECK(state_of(pid) != 'T' && syncd_run() == SR_RUN, "5%% off the charger: goes on");
	f.battery = 4;
	pass(&f, 100);
	CHECK(state_of(pid) == 'T' && syncd_run() == SR_WAIT_BATTERY, "4%% again: waits");
	f.charging = true;
	pass(&f, 100);
	CHECK(state_of(pid) != 'T' && syncd_run() == SR_RUN, "on the charger: goes on");
	f.hot = true;
	pass(&f, 100);
	CHECK(state_of(pid) == 'T' && syncd_run() == SR_WAIT_HEAT, "Getting hot: waits");
	f.hot = false;
	f.network = false;
	pass(&f, 100);
	CHECK(state_of(pid) == 'T' && syncd_run() == SR_NO_NETWORK, "no network: waits");
	f.network = true;
	pass(&f, 100);
	CHECK(state_of(pid) != 'T', "the network back: goes on");

	/* One that ends by itself while it runs is not started again at every
	 * pass: at the next edge (here, a game's end) */
	kill((pid_t)pid, SIGKILL);
	usleep(200000);
	pass(&f, 300);
	CHECK(!syncd_engine_pid(), "ended by itself: not started again pass after pass");
	syncd_game_begin();
	syncd_game_end("Game Boy Advance");
	for (i = 0; i < 200 && !syncd_ready(); i++) pass(&f, 50);
	pid = syncd_engine_pid();
	CHECK(pid > 0 && state_of(pid) != 'T', "started again as the next game ended");

	/* Off: told to stop, waited for by Sync's thread */
	TIMED("Sync turned off", syncd_set_on(false));
	for (i = 0; i < 100 && syncd_engine_pid(); i++) pass(&f, 50);
	CHECK(!syncd_engine_pid() && state_of(pid) == '?' && log_has("POST /rest/system/shutdown"),
	      "Sync off: told to stop, and gone");
	if (state_of(pid) != '?') kill((pid_t)pid, SIGKILL);

#ifndef SYNCD_CHECK_OLD
	/* A Syncthing that ends as it starts */
	{
		char v[96];
		int started;

		setenv("ZYPEROS_SYNC_FAKE_FAIL", "1", 1);
		started = log_count("STARTED", NULL);
		syncd_set_on(true);
		for (i = 0; i < 100 && !syncd_failed(); i++) pass(&f, 50);
		pass(&f, 1000);
		syncd_value(v, sizeof v);
		CHECK(syncd_failed() && !syncd_starting() && !strcmp(v, T(S_SYNC_START_FAILED)),
		      "ended as it started: Could Not Start, got \"%s\"", v);
		CHECK(log_count("STARTED", NULL) == started + 1, "and not started again pass after pass: %d starts",
		      log_count("STARTED", NULL) - started);
		syncd_set_on(false);
		unsetenv("ZYPEROS_SYNC_FAKE_FAIL");
	}
#endif

#ifndef SYNCD_CHECK_OLD
	/* Two versions of a game met, as two handhelds and a computer make
	 * them (2026-12-17, Mario Kart DS on an R36S and a Pixel 2). This one
	 * played at the menu with no network; the other left a race later. As
	 * the other's files came, Syncthing put them under the game's names (the
	 * newer) and moved this one's aside as copies named after the OTHER
	 * handheld (3TAAKFN: whose change won, Syncthing's moveForConflict),
	 * and a computer did the same with an older race of the other's. Each
	 * version is told by who played the game when it was left (Play Time),
	 * never by a copy's name, and by when; the pick takes its save, its
	 * auto state and its picture together. */
	{
		char sd[700], td[700], vd[800], ld[700], p[2400], q[1600], key[700];
		const char *base = "Mario Kart DS (USA) (En,Fr,De,Es,It).zip", *stem = "Mario Kart DS (USA) (En,Fr,De,Es,It)";
		const char *file = "Mario Kart DS (USA) (En,Fr,De,Es,It).zip";
		long long now = (long long)time(NULL);
		syncd_conflict two[2];
		FILE *lf;

		snprintf(sd, sizeof sd, "%s/Saves/Nintendo DS", card);
		snprintf(td, sizeof td, "%s/.zyperos/Nintendo DS", shared);
		snprintf(vd, sizeof vd, "%s/.zyperos/.stversions/Nintendo DS", shared);
		snprintf(ld, sizeof ld, "%s/sync/lists", shared);
		snprintf(p, sizeof p, "mkdir -p '%s' '%s' '%s'", sd, td, ld);
		if (system(p)) { }
		/* The other's files under the game's names: its race */
		snprintf(q, sizeof q, "%s/%s.srm", sd, stem);
		put(q, "R36S save", 240);
		snprintf(p, sizeof p, "%s/%s.auto.state", td, base);
		put_state(p, "R36S race", 220, q);
		snprintf(p, sizeof p, "%s/%s.auto.bmp", td, base);
		put(p, "R36S picture", 220);
		/* This one's, moved aside by Syncthing, named after the other */
		snprintf(q, sizeof q, "%s/%s.sync-conflict-20261216-234012-3TAAKFN.srm", sd, stem);
		put(q, "Pixel save", 600);
		snprintf(p, sizeof p, "%s/%s.auto.sync-conflict-20261216-234017-3TAAKFN.state", td, base);
		put_state(p, "Pixel menu", 580, q);
		snprintf(p, sizeof p, "%s/%s.auto.sync-conflict-20261216-234014-3TAAKFN.bmp", td, base);
		put(p, "Pixel picture", 579);
		/* The other's older race, made aside by a computer */
		snprintf(q, sizeof q, "%s/%s.sync-conflict-20261217-023745-3TAAKFN.srm", sd, stem);
		put(q, "R36S old save", 3000);
		snprintf(p, sizeof p, "%s/%s.auto.sync-conflict-20261217-023747-3TAAKFN.state", td, base);
		put_state(p, "R36S old race", 2990, q);
		/* Who played when: the other's sessions in its lists file, this
		 * one's in its library (not in its own file yet: no network) */
		snprintf(p, sizeof p, "%s/3TAAKFN.txt", ld);
		if ((lf = fopen(p, "w"))) {
			fprintf(lf, "zyperos-lists\t1\nname\tR36S 1A2B\n");
			fprintf(lf, "sess\t%lld.4410.NDS\t%s\t190\tquit\n", now - 400, file);
			fprintf(lf, "sess\t%lld.3120.NDS\t%s\t120\tquit\n", now - 3100, file);
			fclose(lf);
		}
		snprintf(key, sizeof key, "sess.%lld.812.NDS\t%s", now - 700, file);
		db_set_str(db_lib(), key, "130\tquit");

		CHECK(syncd_conflict_find("Nintendo DS", stem, base, "NDS", file, two), "two versions of the game: asked");
		CHECK(!strcmp(two[0].by, "3TAAKFN") && !strcmp(two[0].where, "R36S 1A2B") && !two[0].mine &&
		      !strcmp(two[0].state, "Mario Kart DS (USA) (En,Fr,De,Es,It).zip.auto.state") &&
		      !strcmp(two[0].save, "Mario Kart DS (USA) (En,Fr,De,Es,It).srm") && two[0].resumes &&
		      !strcmp(two[0].bmp, "Mario Kart DS (USA) (En,Fr,De,Es,It).zip.auto.bmp"),
		      "the other's race first, by its name (%s, %s), under the game's own names", two[0].by, two[0].where);
		CHECK(!strcmp(two[1].by, "MFZWI3D") && two[1].mine && !strcmp(two[1].where, "Pixel 2 7F2A") &&
		      strstr(two[1].state, "234017") && strstr(two[1].save, "234012") && strstr(two[1].bmp, "234014"),
		      "this one's second, by this one's own name though its copies are named after the other "
		      "(%s, %s, %s)", two[1].by, two[1].where, two[1].state);
		CHECK(two[0].f.mtime > two[1].f.mtime && (long long)two[0].f.mtime >= now - 221 &&
		      (long long)two[0].f.mtime <= now - 219, "each with when it was left: the race 220 s ago");
		CHECK(syncd_conflict_pick("Nintendo DS", stem, base, &two[0]), "the race picked");
		snprintf(p, sizeof p, "%s/%s.auto.state", td, base);
		snprintf(q, sizeof q, "%s/%s.srm", sd, stem);
		CHECK(begins(p, "R36S race") && holds(q, "R36S save"), "Continue loads the race, with its own save");
		CHECK(!conflicts_in(sd) && !conflicts_in(td), "no conflict copy left in the shared folders");
		CHECK(dir_holds(vd, "Pixel menu") && dir_holds(vd, "R36S old race"),
		      "every other state in the states' folder's older copies, at its root (.zyperos/.stversions)");
		snprintf(p, sizeof p, "%s/.stversions", td);
		CHECK(!dir_has(td, ".stversions"), "none in a .stversions under a system's folder, which Syncthing would sync");
		snprintf(p, sizeof p, "%s/.stversions", sd);
		CHECK(dir_holds(p, "Pixel save") && dir_holds(p, "R36S old save"), "every other save in its folder's");

		/* As he picked: this one's, at the menu. The race is kept. */
		snprintf(q, sizeof q, "%s/%s.sync-conflict-20261217-030001-3TAAKFN.srm", sd, stem);
		put(q, "Pixel save 2", 500);
		snprintf(p, sizeof p, "%s/%s.auto.sync-conflict-20261217-030002-3TAAKFN.state", td, base);
		put_state(p, "Pixel menu 2", 490, q);
		snprintf(key, sizeof key, "sess.%lld.813.NDS\t%s", now - 520, file);
		db_set_str(db_lib(), key, "40\tquit");
		CHECK(syncd_conflict_find("Nintendo DS", stem, base, "NDS", file, two) && two[1].mine &&
		      syncd_conflict_pick("Nintendo DS", stem, base, &two[1]), "this one's picked");
		snprintf(p, sizeof p, "%s/%s.auto.state", td, base);
		snprintf(q, sizeof q, "%s/%s.srm", sd, stem);
		CHECK(begins(p, "Pixel menu 2") && holds(q, "Pixel save 2") && dir_holds(vd, "R36S race"),
		      "this one's in place, its own save with it, and the race in the older copies");
		snprintf(p, sizeof p, "%s/%s.auto.bmp", td, base);
		CHECK(access(p, F_OK) != 0 && dir_holds(vd, "R36S picture"),
		      "a version with no picture of its own: the other's picture goes too, never shown over it");

		/* A save alone (the other handheld syncs no states), newer than this
		 * one's state: this one's still first, as the way to go on */
		snprintf(q, sizeof q, "%s/%s.sync-conflict-20261217-031000-MFZWI3D.srm", sd, stem);
		put(q, "R36S save only", 250);
		CHECK(syncd_conflict_find("Nintendo DS", stem, base, "NDS", file, two) && two[0].mine && two[0].resumes &&
		      !strcmp(two[1].by, "3TAAKFN") && !two[1].resumes && !two[1].state[0],
		      "a version that goes on from a state before a save alone, though the save is newer");
		CHECK(syncd_conflict_pick("Nintendo DS", stem, base, &two[1]), "the save alone picked");
		snprintf(p, sizeof p, "%s/%s.auto.state", td, base);
		snprintf(q, sizeof q, "%s/%s.srm", sd, stem);
		CHECK(holds(q, "R36S save only") && access(p, F_OK) != 0 && dir_holds(vd, "Pixel menu 2"),
		      "its save in place and no state left to go over it: the game starts from that save");

		/* Nobody's session at that time: said plainly, never a name */
		snprintf(q, sizeof q, "%s/%s.sync-conflict-20261217-032000-3TAAKFN.srm", sd, stem);
		put(q, "made where", 90000);
		CHECK(syncd_conflict_find("Nintendo DS", stem, base, "NDS", file, two) && !two[1].by[0] && !two[1].where[0] &&
		      !two[1].mine, "a version no handheld's Play Time holds: no maker (%s)", two[1].where);
		CHECK(syncd_conflict_pick("Nintendo DS", stem, base, &two[0]), "and the newer kept");

		/* Two copies of one file (made on two devices): one version */
		snprintf(q, sizeof q, "%s/Race.srm", sd);
		put(q, "here", 900);
		snprintf(p, sizeof p, "%s/Race.zip.auto.state", td);
		put_state(p, "here", 880, q);
		snprintf(q, sizeof q, "%s/Race.sync-conflict-20261212-080000-3TAAKFN.srm", sd);
		put(q, "there", 100);
		snprintf(p, sizeof p, "%s/Race.zip.auto.sync-conflict-20261212-080001-3TAAKFN.state", td);
		put_state(p, "there", 90, q);
		snprintf(p, sizeof p, "%s/Race.zip.auto.sync-conflict-20261212-080009-P2CYCTS.state", td);
		put_state(p, "there", 90, q);
		snprintf(p, sizeof p, "%s/3TAAKFN.txt", ld);
		if ((lf = fopen(p, "a"))) {
			fprintf(lf, "sess\t%lld.77.NDS\tRace.zip\t60\tquit\n", now - 140);
			fclose(lf);
		}
		snprintf(key, sizeof key, "sess.%lld.91.NDS\tRace.zip", now - 950);
		db_set_str(db_lib(), key, "100\tquit");
		CHECK(syncd_conflict_find("Nintendo DS", "Race", "Race.zip", "NDS", "Race.zip", two) &&
		      !strcmp(two[0].by, "3TAAKFN") && strstr(two[0].state, "3TAAKFN") && two[1].mine,
		      "two copies of one version count once: %s, %s", two[0].state, two[1].state);
		{
			pthread_t t1, t2;

			/* As Sync's thread and the launcher's may ask at once: the
			 * other's version first, under its own name after a pick */
			CHECK(syncd_conflict_pick("Nintendo DS", "Race", "Race.zip", &two[0]), "the other's picked");
			snprintf(q, sizeof q, "%s/Race.sync-conflict-20261212-090000-3TAAKFN.srm", sd);
			put(q, "here 2", 880);
			snprintf(p, sizeof p, "%s/Race.zip.auto.sync-conflict-20261212-090001-3TAAKFN.state", td);
			put_state(p, "here 2", 870, q);
			snprintf(key, sizeof key, "sess.%lld.92.NDS\tRace.zip", now - 890);
			db_set_str(db_lib(), key, "30\tquit");
			pthread_create(&t1, NULL, race_lookup, NULL);
			pthread_create(&t2, NULL, race_lookup, NULL);
			pthread_join(t1, NULL);
			pthread_join(t2, NULL);
			CHECK(!racing_bad, "two lookups at once: the same two versions each time (%d wrong)", racing_bad);
		}
		/* The pick's copy gone between the question and the pick: nothing
		 * moved by its old name, the save here as it was */
		CHECK(syncd_conflict_find("Nintendo DS", "Race", "Race.zip", "NDS", "Race.zip", two) && two[1].mine,
		      "asked again");
		snprintf(p, sizeof p, "%s/%s", sd, two[1].save);
		unlink(p);
		CHECK(!syncd_conflict_pick("Nintendo DS", "Race", "Race.zip", &two[1]), "its copy gone: the pick says so");
		snprintf(p, sizeof p, "%s/Race.zip.auto.state", td);
		CHECK(begins(p, "there"), "and the state here is where it was, not moved to the older copies");
	}
#endif

	CHECK(worst_ms < BUDGET_MS,
	      "no call and no pass held the launcher's thread %d ms (Syncthing takes %d ms a change): %s held it %u ms",
	      BUDGET_MS, SAVE_MS, worst_what, worst_ms);
	printf("syncd-check: the longest call of the launcher's: %s, %u ms\n", worst_what, worst_ms);

	{
		char cmd[300];

		snprintf(cmd, sizeof cmd, "rm -rf '%s'", scratch);
		if (system(cmd)) { }
	}
	db_shutdown();
	if (failures) {
		fprintf(stderr, "syncd-check: %d of %d failed\n", failures, checks);
		return 1;
	}
	printf("syncd-check: %d checks passed\n", checks);
	return 0;
}
