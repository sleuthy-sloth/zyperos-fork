/* SPDX-License-Identifier: GPL-3.0-only */
/* Sync's parts that need no handheld (src/syncpair.h, src/syncrule.h,
 * src/synclists.h, src/syncgroups.h, src/syncfolders.h, src/syncconfl.h),
 * on this computer, on scratch databases and folders:
 *
 *   - the pairing code: the same six digits on both handhelds whichever
 *     asked (vectors made apart, with Python's hashlib), other digits for
 *     a third device, IDs with or without their dashes and in either case,
 *     and nothing for what is no ID or for one device twice;
 *   - when the engine runs: never in a game, never without a network, a
 *     phone's tethering a network, off the charger under 5% it waits (4%
 *     waits, 5% and 17% run), on the charger it runs, while Getting hot
 *     shows it waits, off is off;
 *   - what is said: the ring's percent while files move, a device lost
 *     mid-file a sync cut short (the arrows in warning, Not finished) until
 *     it finishes, the time it finished, nothing in a game, the row's words;
 *     Up to Date once a check finds every paired device reached and matched,
 *     its time renewed at every check with nothing moved, and gone as a
 *     device goes, something moves or the engine stops; a check that did
 *     not reach every device says Synced ... ago, and names the one not
 *     seen longest ("Den PC: not seen") only once it was away
 *     SYNCSTAT_AWAY_S while the engine ran that long; a device never seen
 *     never named; when a device not connected was last seen;
 *   - Favorites and Play Time between two handhelds' own databases: a
 *     favorite made on one is on the other, a removal travels as a removal,
 *     the newer word wins, a session played on one is added on the other
 *     and listed only by the one that played it, a second pass writes
 *     nothing, a file that is not one of ours says nothing;
 *   - the settings: a group on here takes the other's newer value, a group
 *     off takes nothing, a value as it ships never takes back a choice, a
 *     setting gone back to its default goes on the other too, what is one
 *     handheld's hardware (volume, the sticks, the panel) is in no group
 *     and never in a file, the accounts only with their group on;
 *   - Wi-Fi networks read from wpa_supplicant's file, and only the ones a
 *     handheld lacks offered to it;
 *   - the folders: one a system with saves, the PSP's one folder, each
 *     core's, the states' without the library or the undo slot, the groups
 *     off giving none, Staggered versioning for 30 days in every one;
 *   - two saves of one game: newer first, the copy's maker read from its
 *     name, the pick kept under the save's name and the other in the older
 *     copies (never deleted), and an older copy put back;
 *   - who the folders are shared with: only the devices the player
 *     confirmed and the handhelds a confirmed computer introduced, never a
 *     handheld still being paired or a computer not accepted;
 *   - the datagrams: a device ID that is none, a word that is not taken (a
 *     "yes" is never taken: a pairing is done when Syncthing says so), and
 *     a "no" from any address but the pairing's, all said nothing; a name
 *     with control characters shown without them;
 *   - a REST request's path: a game's or a device's name with & # ? % a
 *     space or a control byte encoded, and a path with a space, a control
 *     byte or a # refused.
 *
 *   build-native/sync-check */
#include "../src/syncconfl.h"
#include "../src/atomic.h"
#include "../src/syncbios.h"
#include "../src/synccase.h"
#include "../src/syncfolders.h"
#include "../src/syncgroups.h"
#include "../src/synclists.h"
#include "../src/syncpair.h"
#include "../src/syncpeers.h"
#include "../src/stapi.h"
#include "../src/syncrule.h"
#include "../src/i18n.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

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

static char scratch[256];

static const char *at(const char *rel, char *buf, size_t n)
{
	snprintf(buf, n, "%s/%s", scratch, rel);
	return buf;
}

static void write_file(const char *path, const char *text, time_t mtime)
{
	FILE *f = fopen(path, "w");
	struct timeval tv[2];

	if (!f) { perror(path); exit(2); }
	fputs(text, f);
	fclose(f);
	if (mtime) {
		tv[0].tv_sec = tv[1].tv_sec = mtime;
		tv[0].tv_usec = tv[1].tv_usec = 0;
		utimes(path, tv);
	}
}

static bool file_has(const char *path, const char *needle)
{
	FILE *f = fopen(path, "r");
	char line[4096];
	bool found = false;

	if (!f) return false;
	while (!found && fgets(line, sizeof line, f)) found = strstr(line, needle) != NULL;
	fclose(f);
	return found;
}

static bool exists(const char *path)
{
	struct stat st;

	return stat(path, &st) == 0;
}

/* ---- the pairing code ------------------------------------------------- */

static void check_pair(void)
{
	const char *a = "MFZWI3D-BONSGYC-YLTMRWG-C43ENR5-QXGZDMM-FZWI3DP-BONSGYY-LTMRWAD";
	const char *b = "P56IOI7-MZJNU2Y-IQGDREY-DM2MGTI-MGL3BXN-PQ6W5BM-TBBZ4TJ-XZWICQ2";
	const char *c = "I6KAH76-66SLLLB-5PFXSOA-UFJCDZC-YAOMLEK-CP2GB32-BV5RQST-3PSROAU";
	char x[SYNCPAIR_CODE_MAX], y[SYNCPAIR_CODE_MAX], s[SYNCPAIR_SHORT_MAX], low[80];
	size_t i;

	CHECK(syncpair_code(a, b, x, sizeof x) && !strcmp(x, "549 836"), "a+b is 549 836 (hashlib), got %s", x);
	CHECK(syncpair_code(b, a, y, sizeof y) && !strcmp(x, y), "the same whichever asked: %s, %s", x, y);
	CHECK(syncpair_code(a, c, y, sizeof y) && !strcmp(y, "422 325"), "a+c is 422 325 (hashlib), got %s", y);
	snprintf(low, sizeof low, "%s", b);
	for (i = 0; low[i]; i++) low[i] = (char)(low[i] >= 'A' && low[i] <= 'Z' ? low[i] + 32 : low[i]);
	{
		char nodash[80];
		size_t k = 0;

		for (i = 0; low[i]; i++) if (low[i] != '-') nodash[k++] = low[i];
		nodash[k] = '\0';
		CHECK(syncpair_code(a, nodash, y, sizeof y) && !strcmp(x, y), "dashes and case do not matter: %s", y);
	}
	CHECK(!syncpair_code(a, a, y, sizeof y), "one device twice gives no code");
	CHECK(!syncpair_code(a, "MFZWI3D-BONSGYC", y, sizeof y), "a short ID gives no code");
	CHECK(!syncpair_code(a, "MFZWI3D-BONSGYC-YLTMRWG-C43ENR5-QXGZDMM-FZWI3DP-BONSGYY-LTMRWA1", y, sizeof y),
	      "a 1 is no base32 letter");
	CHECK(syncpair_short(c, s, sizeof s) && !strcmp(s, "I6KAH76"), "the short ID is the first seven, got %s", s);
	CHECK(syncpair_same(b, low) && !syncpair_same(a, b), "the same device in either case");
}

/* ---- when it runs, and what it says ------------------------------------ */

/* The checks of the paired devices (syncstat_check): Up to Date with its
 * time, a check that does not reach every one, a device away named */
static void check_up_to_date(void)
{
	const long long t = 1797000000;   /* 2026-12-12 */
	syncstat_dev two[2] = { { "Den PC", true, true, t }, { "Brick 0C11", true, true, t } };
	syncstat st;
	char v[96], want[96];

	i18n_set(LANG_EN);
	/* A day since anything moved, and every paired device matched now:
	 * Up to date, never Synced 1 d ago */
	syncstat_init(&st, t - 86400);
	syncstat_value(&st, SR_RUN, t, 0, v, sizeof v);
	CHECK(!strcmp(v, "Synced 1 d ago"), "before any check: the last finish, got %s", v);
	syncstat_check(&st, two, 2, true, t);
	syncstat_value(&st, SR_RUN, t, 0, v, sizeof v);
	CHECK(st.up && st.up_at == t && st.last_done == t && !strcmp(v, "Up to date"),
	      "every paired device matched: Up to date, at its check's time, got %s", v);
	/* Renewed at every check, though nothing moved */
	syncstat_check(&st, two, 2, true, t + 3600);
	syncstat_value(&st, SR_RUN, t + 3600 + 30, 0, v, sizeof v);
	CHECK(st.up && st.up_at == t + 3600 && st.last_done == t + 3600 && !strcmp(v, "Up to date"),
	      "a check an hour on with nothing moved: still Up to date, its time the new check's (%lld)", st.up_at - t);
	/* This one scanning, or needing a file: not up to date */
	syncstat_check(&st, two, 2, false, t + 3700);
	CHECK(!st.up && st.up_at == t + 3600, "this one not done: not up to date, the time kept");
	syncstat_check(&st, two, 2, true, t + 3800);
	/* One of them needs a file of this one's: not matched */
	two[1].matched = false;
	syncstat_check(&st, two, 2, true, t + 3900);
	syncstat_value(&st, SR_RUN, t + 3900, 0, v, sizeof v);
	CHECK(!st.up && st.last_done == t + 3800 && !strcmp(v, "Synced 1 min ago"),
	      "a device needing a file: no longer Up to date, and no new time: %s", v);
	two[1].matched = true;
	syncstat_check(&st, two, 2, true, t + 4000);
	CHECK(st.up, "matched again: up to date");
	/* Something moves (an event): not up to date until a check says so */
	syncstat_peer_set(&st, "BRICK", true, t + 4001);
	syncstat_remote(&st, "zyperos-states", "BRICK", 1000, 2000, true, t + 4002);
	CHECK(!st.up, "files moving: no longer up to date");
	syncstat_remote(&st, "zyperos-states", "BRICK", 0, 2000, true, t + 4003);
	syncstat_check(&st, two, 2, true, t + 4004);
	CHECK(st.up, "done, and checked: up to date");
	/* A device gone (its event), or the engine stopped (a game wrote its
	 * save): not up to date */
	syncstat_peer_set(&st, "BRICK", false, t + 4005);
	CHECK(!st.up, "a device gone: not up to date");
	syncstat_check(&st, two, 2, true, t + 4006);
	syncstat_halt(&st, t + 4007);
	syncstat_value(&st, SR_RUN, t + 4007, 0, v, sizeof v);
	CHECK(!st.up && strcmp(v, "Up to date"), "the engine stopped: not up to date, got %s", v);
	/* No paired device at all: never up to date */
	syncstat_check(&st, NULL, 0, true, t + 4100);
	CHECK(!st.up, "no paired device: never Up to date");

	/* A check that does not reach every device: Den PC (a server) away
	 * three hours, the Brick reached and matched */
	syncstat_init(&st, t - 86400);
	two[0].reached = two[0].matched = false;
	two[0].seen = t - 3 * 3600;
	syncstat_check(&st, two, 2, true, t);
	CHECK(!st.up && st.last_done == t && !strcmp(st.away, "Den PC") && st.away_seen == t - 3 * 3600,
	      "one not reached: not up to date, synced with the Brick now, Den PC kept by name");
	syncstat_value(&st, SR_RUN, t, 60, v, sizeof v);
	CHECK(!strcmp(v, "Synced just now"), "the engine on a minute: Den PC not named yet (it may come), got %s", v);
	syncstat_value(&st, SR_RUN, t + 120, SYNCSTAT_AWAY_S, v, sizeof v);
	snprintf(want, sizeof want, T(S_SYNC_VALUE_AWAY), "Den PC");
	CHECK(!strcmp(v, want) && !strcmp(v, "Den PC: not seen"),
	      "the engine on SYNCSTAT_AWAY_S: \"%s\", got \"%s\"", want, v);
	syncstat_value(&st, SR_WAIT_BATTERY, t + 120, SYNCSTAT_AWAY_S, v, sizeof v);
	CHECK(!strcmp(v, "Battery low"), "a wait says the wait, got %s", v);
	/* Away just under the line: not named; just over: named */
	two[0].seen = t - SYNCSTAT_AWAY_S + 1;
	syncstat_check(&st, two, 2, true, t);
	syncstat_value(&st, SR_RUN, t, 3600, v, sizeof v);
	CHECK(!strcmp(v, "Synced just now"), "away %d s: not named, got %s", SYNCSTAT_AWAY_S - 1, v);
	syncstat_value(&st, SR_RUN, t + 1, 3600, v, sizeof v);
	CHECK(!strcmp(v, "Den PC: not seen"), "away %d s: named, got %s", SYNCSTAT_AWAY_S, v);
	two[0].seen = t - 3 * 86400;
	syncstat_check(&st, two, 2, true, t);
	syncstat_value(&st, SR_RUN, t, 3600, v, sizeof v);
	CHECK(!strcmp(v, "Den PC: not seen"), "three days: %s", v);
	/* Two away: the one seen longest ago */
	two[1].reached = two[1].matched = false;
	two[1].seen = t - 5 * 86400;
	syncstat_check(&st, two, 2, true, t);
	syncstat_value(&st, SR_RUN, t, 3600, v, sizeof v);
	CHECK(!strcmp(v, "Brick 0C11: not seen") && st.last_done == t,
	      "two away: the one seen longest ago, got %s; nothing reached, no new time", v);
	/* A device never seen here is never named */
	two[1].seen = 0;
	syncstat_check(&st, two, 2, true, t);
	CHECK(!strcmp(st.away, "Den PC"), "never seen: not the one named (%s)", st.away);
	/* Everyone back: up to date, and nobody named */
	two[0].reached = two[0].matched = two[1].reached = two[1].matched = true;
	syncstat_check(&st, two, 2, true, t + 10);
	syncstat_value(&st, SR_RUN, t + 10, 3600, v, sizeof v);
	CHECK(st.up && !st.away[0] && !strcmp(v, "Up to date"), "everyone back: %s", v);

	/* When a device not connected was last seen, on the Devices page */
	syncstat_seen(t - 20, t, v, sizeof v);
	CHECK(!strcmp(v, "Seen just now"), "20 s: %s", v);
	syncstat_seen(t - 9 * 60, t, v, sizeof v);
	CHECK(!strcmp(v, "Seen 9 min ago"), "9 min: %s", v);
	syncstat_seen(t - 3 * 3600 - 300, t, v, sizeof v);
	CHECK(!strcmp(v, "Seen 3 h ago"), "3 h: %s", v);
	syncstat_seen(t - 2 * 86400, t, v, sizeof v);
	CHECK(!strcmp(v, "Seen 2 d ago"), "2 d: %s", v);
}

static void check_rule(void)
{
	sync_facts f = { .on = true, .engine = true, .radio = true, .network = true, .battery = 80 };
	syncstat st;
	char v[96];
	int pct;

	CHECK(syncrule_run(&f) == SR_RUN && syncrule_runs(SR_RUN), "on the home with a network it runs");
	/* every start's log line says the run state by name */
	CHECK(!strcmp(syncrule_run_name(SR_RUN), "running") && !strcmp(syncrule_run_name(SR_NO_NETWORK), "no network") &&
	      !strcmp(syncrule_run_name(SR_GAME), "a game") && strcmp(syncrule_run_name((sync_run)99), "running"),
	      "the run states said by name in the log");
	f.in_game = true;
	CHECK(syncrule_run(&f) == SR_GAME && !syncrule_runs(SR_GAME), "never in a game");
	f.in_game = false;
	f.network = false;
	CHECK(syncrule_run(&f) == SR_NO_NETWORK, "a radio and no network: waits");
	f.radio = false;
	CHECK(syncrule_run(&f) == SR_NEEDS_WIFI, "no radio, no network: needs Wi-Fi");
	f.network = true;
	CHECK(syncrule_run(&f) == SR_RUN, "no radio but a phone's tethering: runs");
	f.battery = 4;
	CHECK(syncrule_run(&f) == SR_WAIT_BATTERY, "off the charger under 5%%: waits");
	f.charging = true;
	CHECK(syncrule_run(&f) == SR_RUN, "on the charger under 5%%: runs");
	f.battery = 5;
	f.charging = false;
	CHECK(syncrule_run(&f) == SR_RUN, "5%% is not under the line");
	f.battery = 17;
	CHECK(syncrule_run(&f) == SR_RUN, "17%% off the charger runs (it said Battery low under the old 20%%)");
	f.battery = -1;
	CHECK(syncrule_run(&f) == SR_RUN, "a battery not known never holds it");
	f.battery = 5;
	f.hot = true;
	CHECK(syncrule_run(&f) == SR_WAIT_HEAT, "Getting hot: waits");
	f.on = false;
	CHECK(syncrule_run(&f) == SR_OFF, "off is off");
	f.engine = false;
	CHECK(syncrule_run(&f) == SR_NO_ENGINE, "no Syncthing on the image: no row");

	i18n_set(LANG_EN);
	syncstat_init(&st, 0);
	syncstat_value(&st, SR_RUN, 1000, 0, v, sizeof v);
	CHECK(!strcmp(v, "Not synced yet"), "nothing synced yet, got %s", v);
	CHECK(syncstat_mark(&st, SR_RUN, &pct) == SYNCMARK_NONE, "no mark at rest");
	syncstat_peer_set(&st, "BRICK", true, 1000);
	syncstat_remote(&st, "zyperos-states", "BRICK", 18602689, 18602689 + 115254, true, 1001);
	CHECK(syncstat_moving(&st) && syncstat_mark(&st, SR_RUN, &pct) == SYNCMARK_RING && pct == 0,
	      "a PSP state starting: the ring at 0, got %d", pct);
	syncstat_remote(&st, "zyperos-states", "BRICK", 9301344, 18602689 + 115254, true, 1003);
	syncstat_value(&st, SR_RUN, 1003, 0, v, sizeof v);
	CHECK(syncstat_mark(&st, SR_RUN, &pct) == SYNCMARK_RING && pct == 50 && !strcmp(v, "Syncing 50%"),
	      "half way: %d, %s", pct, v);
	CHECK(syncstat_mark(&st, SR_GAME, &pct) == SYNCMARK_NONE, "nothing in a game's top bar");
	/* The Wi-Fi lost mid-file: the device gone */
	syncstat_peer_set(&st, "BRICK", false, 1004);
	syncstat_value(&st, SR_RUN, 1005, 0, v, sizeof v);
	CHECK(!syncstat_moving(&st) && syncstat_mark(&st, SR_RUN, NULL) == SYNCMARK_WARN &&
	      !strcmp(v, "Not finished"), "cut short: warning and Not finished, got %s", v);
	syncstat_value(&st, SR_NO_NETWORK, 1005, 0, v, sizeof v);
	CHECK(syncstat_mark(&st, SR_NO_NETWORK, NULL) == SYNCMARK_WARN && !strcmp(v, "Needs Wi-Fi"),
	      "with no network the arrows stay in warning, the row needs Wi-Fi: %s", v);
	/* Back: it goes on, then finishes */
	syncstat_peer_set(&st, "BRICK", true, 1100);
	CHECK(syncstat_mark(&st, SR_RUN, &pct) == SYNCMARK_RING, "going on: the ring again");
	syncstat_remote(&st, "zyperos-states", "BRICK", 0, 18602689 + 115254, true, 1110);
	syncstat_value(&st, SR_RUN, 1110 + 125, 0, v, sizeof v);
	CHECK(!st.cut && st.last_done == 1110 && syncstat_mark(&st, SR_RUN, NULL) == SYNCMARK_NONE &&
	      !strcmp(v, "Synced 2 min ago"), "finished: no mark, %s", v);
	/* Stopped for a game while something moved: cut */
	syncstat_local(&st, "zyperos-saves-psp", 131072, 131072, 1200);
	syncstat_state(&st, "zyperos-saves-psp", true, 1200);
	CHECK(syncstat_moving(&st), "pulling a save");
	syncstat_halt(&st, 1201);
	CHECK(st.cut && !syncstat_moving(&st), "a game's start mid-file: cut");
	syncstat_value(&st, SR_WAIT_BATTERY, 1201, 0, v, sizeof v);
	CHECK(!strcmp(v, "Battery low"), "the battery's wait, got %s", v);
	syncstat_value(&st, SR_OFF, 1201, 0, v, sizeof v);
	CHECK(!strcmp(v, "Off"), "off, got %s", v);

	/* Stopped with no network while a percentage was kept (the Pixel 2 on
	 * its cable, no Wi-Fi): the row says the wait, never the percentage;
	 * and as it goes on, nothing of before is said as moving */
	syncstat_init(&st, 0);
	syncstat_peer_set(&st, "ZIMA", true, 2000);
	syncstat_remote(&st, "zyperos-cheats", "ZIMA", 900, 1000, true, 2001);
	syncstat_value(&st, SR_RUN, 2001, 0, v, sizeof v);
	CHECK(!strcmp(v, "Syncing 10%"), "moving: %s", v);
	syncstat_value(&st, SR_NEEDS_WIFI, 2002, 0, v, sizeof v);
	CHECK(!strcmp(v, "Needs Wi-Fi") && syncstat_mark(&st, SR_NEEDS_WIFI, &pct) != SYNCMARK_RING,
	      "no Wi-Fi: the wait, never the percentage kept: %s", v);
	syncstat_halt(&st, 2003);
	syncstat_peer_set(&st, "ZIMA", true, 2100);
	syncstat_value(&st, SR_RUN, 2100, 0, v, sizeof v);
	CHECK(!syncstat_moving(&st) && !strstr(v, "Syncing") && !strcmp(v, "Not finished"),
	      "going on: no percentage of before, it says it was cut: %s", v);
	syncstat_remote(&st, "zyperos-cheats", "ZIMA", 0, 1000, true, 2110);
	CHECK(!st.cut && st.last_done == 2110, "and once Syncthing says it is done, done");

	/* A device whose list of a folder is not in, or that does not share it
	 * (the Bios folder held, the other handheld away): Syncthing counts
	 * every file as needed (0%), yet nothing moves: never Syncing 0% */
	syncstat_init(&st, 1797000000);
	syncstat_peer_set(&st, "ZIMA", true, 3000);
	syncstat_remote(&st, "zyperos-bios", "ZIMA", 4096 + 16384, 4096 + 16384, false, 3001);
	syncstat_value(&st, SR_RUN, 3001, 0, v, sizeof v);
	CHECK(!syncstat_moving(&st) && !strstr(v, "Syncing") && syncstat_mark(&st, SR_RUN, &pct) == SYNCMARK_NONE,
	      "a list not in: not moving, got %s", v);
	syncstat_remote(&st, "zyperos-bios", "ZIMA", 4096, 4096 + 16384, true, 3002);
	syncstat_value(&st, SR_RUN, 3002, 0, v, sizeof v);
	CHECK(!strcmp(v, "Syncing 80%"), "once its list is in, what it needs moves: %s", v);

	check_up_to_date();
}

/* ---- Favorites and Play Time ------------------------------------------- */

typedef struct { int n; } counter;

static bool count_row(const char *k, const char *v, void *ctx)
{
	(void)k; (void)v;
	((counter *)ctx)->n++;
	return true;
}

static int count(db *d, const char *prefix)
{
	counter c = { 0 };

	db_each_prefix(d, prefix, count_row, &c);
	return c.n;
}

static void check_lists(void)
{
	char pa[1100], pb[1100], dir[512], fa[1100], fb[1100];
	db *a, *b;
	synclists_result r;

	at("lists", dir, sizeof dir);
	mkdir(dir, 0755);
	a = db_open(at("a-library.db", pa, sizeof pa), DB_LIBRARY);
	b = db_open(at("b-library.db", pb, sizeof pb), DB_LIBRARY);
	CHECK(a && b, "two libraries opened");
	if (!a || !b) return;
	snprintf(fa, sizeof fa, "%s/AAAAAAA.txt", dir);
	snprintf(fb, sizeof fb, "%s/BBBBBBB.txt", dir);

	db_set_str(a, "fav.GBA\tMoss Knight.gba", "1");
	db_set_str(a, "sess.1797000000.5000.GBA\tMoss Knight.gba", "3900\tquit");
	db_set_str(a, "sess.1797009999.7000.GBA\tMoss Knight.gba", "40\topen");
	CHECK(synclists_merge(a, dir, "AAAAAAA", "Pixel 2 7F2A", 1797010000, &r) && r.wrote,
	      "the Pixel 2 writes its file");
	CHECK(file_has(fa, "fav\tGBA\tMoss Knight.gba\t1\t1797010000") &&
	      file_has(fa, "sess\t1797000000.5000.GBA\tMoss Knight.gba\t3900\tquit") &&
	      !file_has(fa, "1797009999"), "its favorite and its closed session, not the open one");
	CHECK(synclists_merge(b, dir, "BBBBBBB", "Brick 0C11", 1797010100, &r) && r.favs_on == 1 &&
	      r.sessions == 1, "the Brick takes the favorite and the session: %d, %d", r.favs_on, r.sessions);
	CHECK(db_has(b, "fav.GBA\tMoss Knight.gba") && db_has(b, "sess.1797000000.5000.GBA\tMoss Knight.gba"),
	      "the Brick's database has both");
	CHECK(!file_has(fb, "sess\t"), "the Brick does not list the Pixel 2's session as its own");
	CHECK(synclists_merge(b, dir, "BBBBBBB", "Brick 0C11", 1797010200, &r) && !r.wrote && !r.favs_on &&
	      !r.sessions, "a second pass changes nothing and writes nothing");
	/* Off on the Brick, later: it goes off on the Pixel 2 */
	db_del(b, "fav.GBA\tMoss Knight.gba");
	db_set_str(b, "sess.1797020000.100.NES\tOrbit.nes", "600\tquit");
	CHECK(synclists_merge(b, dir, "BBBBBBB", "Brick 0C11", 1797020100, &r) && r.wrote &&
	      file_has(fb, "fav\tGBA\tMoss Knight.gba\t0\t1797020100") && file_has(fb, "sess\t1797020000.100.NES\tOrbit.nes"),
	      "the removal is a 0 with its time; the Brick's session its own");
	CHECK(synclists_merge(a, dir, "AAAAAAA", "Pixel 2 7F2A", 1797020200, &r) && r.favs_off == 1 &&
	      r.sessions == 1 && !db_has(a, "fav.GBA\tMoss Knight.gba"), "off on the Pixel 2 too, its session added");
	CHECK(count(a, "sess.") == 3 && count(b, "sess.") == 2, "sessions: %d and %d", count(a, "sess."), count(b, "sess."));
	/* An older word does not win: the Pixel 2's favorite made before the
	 * Brick's removal is still off */
	CHECK(file_has(fa, "fav\tGBA\tMoss Knight.gba\t0\t1797020100"), "the Pixel 2 keeps the Brick's word and its time");
	/* Not ours: says nothing */
	write_file(at("lists/CCCCCCC.txt", pa, sizeof pa), "fav\tGBA\tSky.gba\t1\t9999999999\n", 0);
	CHECK(synclists_merge(a, dir, "AAAAAAA", "Pixel 2 7F2A", 1797020300, &r) && !r.favs_on,
	      "a file with no zyperos-lists line is read as nothing");
	db_close(a);
	db_close(b);
}

/* ---- the settings ------------------------------------------------------ */

static void check_groups(void)
{
	char p1[1100], p2[512], p3[512], p4[512], dir[512], v[256];
	db *da, *la, *dbb, *lb;
	syncgroups_result r;
	unsigned all = 0;
	int g;
	sync_net nets[4], add[SYNCGROUPS_NETS];
	int nadd;

	for (g = 0; g < SG_COUNT; g++)
		if (syncgroups_default((sync_group)g)) all |= 1u << g;
	CHECK(all == ((1u << SG_COUNT) - 1) - (1u << SG_PRIVATE), "every group on as it ships but the private one");
	CHECK(syncgroups_of(false, "look.accent") == SG_LOOK && syncgroups_of(false, "uisounds") == SG_SOUND &&
	      syncgroups_of(false, "language") == SG_LANG && syncgroups_of(true, "timezone") == SG_LANG &&
	      syncgroups_of(true, "coreopt.GB.mgba_gb_model") == SG_GAMEOPTS &&
	      syncgroups_of(false, "ra.token") == SG_PRIVATE, "each setting's group");
	CHECK(syncgroups_of(false, "volume") == SG_COUNT && syncgroups_of(false, "brightness") == SG_COUNT &&
	      syncgroups_of(false, "stick.x.neg") == SG_COUNT && syncgroups_of(false, "screen_gamma") == SG_COUNT &&
	      syncgroups_of(false, "shader") == SG_COUNT && syncgroups_of(false, "chargelimit") == SG_COUNT &&
	      syncgroups_of(true, "hotkeys") == SG_COUNT && syncgroups_of(false, "menukeys") == SG_COUNT &&
	      syncgroups_of(false, "usb_accessories") == SG_COUNT && syncgroups_of(false, "night.mode") == SG_COUNT &&
	      syncgroups_of(false, "sync.saves") == SG_COUNT && syncgroups_of(true, "look.accent") == SG_COUNT,
	      "what is one handheld's own is in no group");

	at("settings", dir, sizeof dir);
	mkdir(dir, 0755);
	da = db_open(at("a-dev.db", p1, sizeof p1), DB_DEVICE);
	la = db_open(at("a-lib.db", p2, sizeof p2), DB_LIBRARY);
	dbb = db_open(at("b-dev.db", p3, sizeof p3), DB_DEVICE);
	lb = db_open(at("b-lib.db", p4, sizeof p4), DB_LIBRARY);
	if (!da || !la || !dbb || !lb) { CHECK(0, "the databases opened"); return; }
	CHECK(syncgroups_mask(da) == all, "the switches as they ship");

	db_set_str(da, "look.accent", "pink");
	db_set_str(da, "volume", "3");
	db_set_str(da, "ra.user", "player");
	db_set_str(da, "ra.token", "secret");
	db_set_str(la, "coreopt.GB.mgba_gb_model", "Game Boy Color");
	db_set_str(la, "cheats.NDS.Moss Knight.nds", "0,2");
	CHECK(syncgroups_merge(da, la, all, dir, "AAAAAAA", "Pixel 2 7F2A", "pixel2", 1000, NULL, 0, NULL, NULL, &r) && r.wrote,
	      "the Pixel 2's settings file");
	snprintf(p1, sizeof p1, "%s/AAAAAAA.txt", dir);
	CHECK(file_has(p1, "set\tlook\tD\tlook.accent\t1000\t1\tpink") &&
	      file_has(p1, "set\tgameopts\tL\tcoreopt.GB.mgba_gb_model\t1000\t1\tGame Boy Color"),
	      "a choice made here, with its time");
	CHECK(!file_has(p1, "volume") && !file_has(p1, "ra.token"), "the volume never; the token not with its group off");
	CHECK(file_has(p1, "set\tlanguage\tD\tlanguage\t0\t1\ten"), "a value as it ships is older than any choice");
	/* The Brick joins later: its own shipped values never take the Pixel 2's choice back */
	CHECK(file_has(p1, "model\tpixel2"), "the file names its handheld's model");
	/* The Brick is another model: the look and the cheats that are on, never
	 * the cores' options (each model's profile tunes its own) */
	CHECK(syncgroups_merge(dbb, lb, all, dir, "BBBBBBB", "Brick 0C11", "brick", 2000, NULL, 0, NULL, NULL, &r) &&
	      r.changed[SG_LOOK] >= 1 && r.changed[SG_GAMEOPTS] == 1 && !db_has(lb, "coreopt.GB.mgba_gb_model") &&
	      db_has(lb, "cheats.NDS.Moss Knight.nds"),
	      "the Brick takes the look and the cheats, not a core option of another model");
	/* Another Pixel 2 takes the option; a file that names no model gives none */
	{
		db *dc = db_open(at("c-dev.db", p3, sizeof p3), DB_DEVICE), *lc = db_open(at("c-lib.db", p4, sizeof p4), DB_LIBRARY);
		char old_file[600];
		FILE *o;

		snprintf(old_file, sizeof old_file, "%s/DDDDDDD.txt", dir);
		if ((o = fopen(old_file, "w"))) {
			fputs("zyperos-settings\t1\nname\tOld Pixel\n"
			      "set\tgameopts\tL\tcoreopt.GBA.mgba_solar_sensor\t1500\t1\t5\n", o);
			fclose(o);
		}
		CHECK(dc && lc && syncgroups_merge(dc, lc, all, dir, "CCCCCCC", "Pixel 2 3B90", "pixel2", 2050, NULL, 0, NULL,
		                                   NULL, &r), "another Pixel 2 merges");
		db_get_str(lc, "coreopt.GB.mgba_gb_model", v, sizeof v, "");
		CHECK(!strcmp(v, "Game Boy Color"), "the same model takes the core option, got %s", v);
		CHECK(lc && !db_has(lc, "coreopt.GBA.mgba_solar_sensor"), "a file with no model line gives no core option");
		unlink(old_file);
		if (dc) db_close(dc);
		if (lc) db_close(lc);
		snprintf(old_file, sizeof old_file, "%s/CCCCCCC.txt", dir);
		unlink(old_file);
	}
	db_get_str(dbb, "look.accent", v, sizeof v, "");
	CHECK(!strcmp(v, "pink"), "the Brick is pink, got %s", v);
	db_get_str(dbb, "volume", v, sizeof v, "");
	CHECK(!db_has(dbb, "ra.token") && strcmp(v, "3"), "no token, and the Brick's own volume: %s", v);
	CHECK(syncgroups_merge(da, la, all, dir, "AAAAAAA", "Pixel 2 7F2A", "pixel2", 2100, NULL, 0, NULL, NULL, &r) &&
	      !r.changed[SG_LOOK], "the Pixel 2 keeps its pink");
	db_get_str(da, "look.accent", v, sizeof v, "");
	CHECK(!strcmp(v, "pink"), "the Pixel 2 is still pink, got %s", v);
	/* Theme and Look off on the Brick: a new accent stays on the Pixel 2 */
	db_set_str(da, "look.accent", "sky");
	syncgroups_merge(da, la, all, dir, "AAAAAAA", "Pixel 2 7F2A", "pixel2", 3000, NULL, 0, NULL, NULL, &r);
	syncgroups_merge(dbb, lb, all & ~(1u << SG_LOOK), dir, "BBBBBBB", "Brick 0C11", "brick", 3100, NULL, 0, NULL, NULL, &r);
	db_get_str(dbb, "look.accent", v, sizeof v, "");
	CHECK(!strcmp(v, "pink") && !r.changed[SG_LOOK], "a group off here takes nothing: %s", v);
	/* Back to its default on the Pixel 2: gone on the Brick too */
	db_del(la, "coreopt.GB.mgba_gb_model");
	syncgroups_merge(da, la, all, dir, "AAAAAAA", "Pixel 2 7F2A", "pixel2", 4000, NULL, 0, NULL, NULL, &r);
	CHECK(file_has(p1, "set\tgameopts\tL\tcoreopt.GB.mgba_gb_model\t4000\t0\t"), "the option back to default, a 0");
	syncgroups_merge(dbb, lb, all, dir, "BBBBBBB", "Brick 0C11", "brick", 4100, NULL, 0, NULL, NULL, &r);
	CHECK(!db_has(lb, "coreopt.GB.mgba_gb_model") && r.changed[SG_GAMEOPTS] == 0,
	      "the Brick, another model, never had it");

	/* Accounts and networks, their own folder, with their group on on both */
	{
		char pdir[512], text[1024];

		at("private", pdir, sizeof pdir);
		mkdir(pdir, 0755);
		snprintf(text, sizeof text,
		         "ctrl_interface=/var/run/wpa_supplicant\nupdate_config=1\n\nnetwork={\n\tssid=\"Casa 5G\"\n"
		         "\tpsk=\"hunter22\"\n\tkey_mgmt=WPA-PSK\n}\nnetwork={\n\tssid=\"Cafe\"\n\tkey_mgmt=NONE\n}\n");
		CHECK(syncgroups_wpa_parse(text, nets, 4) == 2 && !strcmp(nets[0].ssid, "Casa 5G") &&
		      !strcmp(nets[0].psk, "\"hunter22\"") && !strcmp(nets[1].key_mgmt, "NONE") && !nets[1].psk[0],
		      "two networks read from wpa_supplicant's file");
		syncgroups_merge(da, la, 1u << SG_PRIVATE, pdir, "AAAAAAA", "Pixel 2 7F2A", "pixel2", 5000, nets, 2, NULL, NULL, &r);
		syncgroups_merge(dbb, lb, 1u << SG_PRIVATE, pdir, "BBBBBBB", "Brick 0C11", "brick", 5100, nets + 1, 1, add, &nadd, &r);
		db_get_str(dbb, "ra.token", v, sizeof v, "");
		CHECK(!strcmp(v, "secret") && nadd == 1 && !strcmp(add[0].ssid, "Casa 5G") &&
		      !strcmp(add[0].psk, "\"hunter22\""), "the token, and only the network the Brick lacks: %d", nadd);
	}
	db_close(da);
	db_close(la);
	db_close(dbb);
	db_close(lb);
}

/* ---- the folders ------------------------------------------------------- */

static void check_folders(void)
{
	syncfolders_card c = { "/mnt/SDCARD", "/mnt/SDCARD/.userdata/shared" };
	const char *systems[] = { "Game Boy Advance", "PSP", "Nintendo 64" };
	const char *cores[] = { "fbneo" };
	sync_folder f[SYNCFOLDERS_MAX];
	char json[4096], slug[64];
	unsigned all = (1u << SG_COUNT) - 1;
	int n, i;
	bool states = false, psp = false;

	CHECK(syncfolders_slug("Game Boy Advance", slug, sizeof slug) && !strcmp(slug, "game-boy-advance"),
	      "a system's slug, got %s", slug);
	CHECK(syncfolders_slug("Game & Watch", slug, sizeof slug) && !strcmp(slug, "game-watch"), "got %s", slug);
	n = syncfolders_plan(&c, all, systems, 3, cores, 1, f);
	CHECK(n == 10, "3 systems, a core, states, lists, settings, cheats, Bios, private: %d", n);
	for (i = 0; i < n; i++) {
		if (!strcmp(f[i].id, "zyperos-states"))
			states = !strcmp(f[i].path, "/mnt/SDCARD/.userdata/shared/.zyperos") && !strcmp(f[i].label, "ZyperOS States");
		if (!strcmp(f[i].id, "zyperos-saves-psp"))
			psp = !strcmp(f[i].path, "/mnt/SDCARD/Saves/PSP") && !strcmp(f[i].label, "PSP");
		CHECK(syncfolders_group_of(f[i].id) != SG_COUNT, "%s is one of Sync's", f[i].id);
	}
	CHECK(states && psp, "the states' folder and the PSP's (its SAVEDATA in it)");
	CHECK(!strcmp(f[0].id, "zyperos-saves-game-boy-advance") && !strcmp(f[0].path, "/mnt/SDCARD/Saves/Game Boy Advance"),
	      "a system's saves: %s %s", f[0].id, f[0].path);
	n = syncfolders_plan(&c, (1u << SG_STATES) | (1u << SG_LOOK), systems, 3, cores, 1, f);
	CHECK(n == 2 && !strcmp(f[0].id, "zyperos-states") && !strcmp(f[1].id, "zyperos-settings"),
	      "Saves off: no save folder, and the settings' with one settings group on: %d", n);
	{
		const char *peers[] = { "P56IOI7-MZJNU2Y-IQGDREY-DM2MGTI-MGL3BXN-PQ6W5BM-TBBZ4TJ-XZWICQ2" };

		CHECK(syncfolders_json(&f[0], "MFZWI3D-BONSGYC-YLTMRWG-C43ENR5-QXGZDMM-FZWI3DP-BONSGYY-LTMRWAD", peers, 1,
		                       json, sizeof json), "its JSON");
		CHECK(strstr(json, "\"type\":\"staggered\"") && strstr(json, "\"maxAge\":\"2592000\"") &&
		      strstr(json, "\"ignorePerms\":true") && strstr(json, "\"modTimeWindowS\":2") &&
		      strstr(json, "{\"deviceID\":\"P56IOI7"), "Staggered for 30 days, exFAT's rules, shared: %s", json);
		CHECK(syncfolders_ignores_json(&f[0], NULL, json, sizeof json) && strstr(json, "\"/library.db\"") &&
		      strstr(json, "\"*.undo.state\"") && strstr(json, SYNCFOLDERS_IGNORE_TMP),
		      "the states' ignores: %s", json);
	}
	/* The PSP's shader caches: this handheld's own, never sent. A card that
	 * synced before the line was there gets it, its owner's lines kept */
	{
		sync_folder p = { "zyperos-saves-psp", "PSP", "/x", SG_SAVES }, s = { "zyperos-saves-snes", "SNES", "/y", SG_SAVES };

		CHECK(syncfolders_ignores_json(&p, NULL, json, sizeof json) &&
		      !strcmp(json, "{\"ignore\":[\"/SYSTEM/CACHE\",\"*.zyperos-new\"]}"), "the PSP's ignores: %s", json);
		CHECK(syncfolders_ignores_json(&s, NULL, json, sizeof json) &&
		      !strcmp(json, "{\"ignore\":[\"*.zyperos-new\"]}"), "another system's: %s", json);
		CHECK(!syncfolders_ignores_right(&p, NULL) && !syncfolders_ignores_right(&p, "*.zyperos-new\n") &&
		      !syncfolders_ignores_right(&p, "/SYSTEM/CACHE2\n*.zyperos-new\n") &&
		      syncfolders_ignores_right(&p, "/SYSTEM/CACHE\r\n*.zyperos-new") &&
		      syncfolders_ignores_right(&s, "*.zyperos-new\n"), "a card from before lacks the PSP's line alone");
		CHECK(syncfolders_ignores_json(&p, "*.zyperos-new\n// \"mine\"\n\nSAVEDATA/OLD\n", json, sizeof json) &&
		      !strcmp(json, "{\"ignore\":[\"/SYSTEM/CACHE\",\"*.zyperos-new\",\"// \\\"mine\\\"\",\"SAVEDATA/OLD\"]}"),
		      "its owner's own lines kept, none twice: %s", json);
		CHECK(!syncfolders_ignores_json(&p, "a line of its owner's", json, 40), "no room: none sent, not a part");
	}
	{
		sync_folder q = { "zyperos-saves-x", "Saves \"A\"\\B", "/x", SG_SAVES };

		CHECK(syncfolders_json(&q, "S", NULL, 0, json, sizeof json) && strstr(json, "Saves \\\"A\\\"\\\\B"),
		      "a quote and a backslash escaped: %s", json);
	}
}

/* ---- the BIOS group ------------------------------------------------------ */

static void write_bytes(const char *path, size_t n, unsigned mul, time_t mtime)
{
	FILE *f = fopen(path, "wb");
	struct timeval tv[2];
	size_t i;

	if (!f) { perror(path); exit(2); }
	for (i = 0; i < n; i++) fputc((int)((i * mul) & 0xFF), f);
	fclose(f);
	tv[0].tv_sec = tv[1].tv_sec = mtime;
	tv[0].tv_usec = tv[1].tv_usec = 0;
	utimes(path, tv);
}

static void check_bios(void)
{
	static const cfg_firmware fw[] = {
		{ "bios7.bin", { 16384 } }, { "bios9.bin", { 4096 } },
		{ "firmware.bin", { 131072, 262144, 524288 } }, { "dc/dc_boot.bin", { 2097152 } },
	};
	syncfolders_card c = { "/mnt/SDCARD", "/mnt/SDCARD/.userdata/shared" };
	sync_folder f[SYNCFOLDERS_MAX];
	syncbios_file files[16];
	char root[512], p[1024], json[4096], b64[64], text[2048], held[4][SYNCBIOS_REL], bad[2][SYNCBIOS_REL];
	char got[4][SYNCBIOS_REL], name[SYNCBIOS_REL];
	syncbios_global gl;
	int n, i, conflicts = 0;

	/* Its folder: the card's Bios/, no delete taken, scanned when Sync asks */
	n = syncfolders_plan(&c, 1u << SG_BIOS, NULL, 0, NULL, 0, f);
	CHECK(n == 1 && !strcmp(f[0].id, SYNCBIOS_FOLDER) && !strcmp(f[0].path, "/mnt/SDCARD/Bios") &&
	      syncfolders_group_of(f[0].id) == SG_BIOS, "the BIOS group's folder: %d %s", n, n ? f[0].path : "");
	CHECK(syncgroups_default(SG_BIOS), "on as Sync starts");
	CHECK(syncfolders_json(&f[0], "S", NULL, 0, json, sizeof json) && strstr(json, "\"ignoreDelete\":true") &&
	      strstr(json, "\"fsWatcherEnabled\":false") && strstr(json, "\"rescanIntervalS\":0") &&
	      strstr(json, "\"type\":\"staggered\""), "rule 4, and Sync's own scans: %s", json);
	CHECK(!syncfolders_ignores_json(&f[0], NULL, json, sizeof json), "its ignore lines are Sync's own, not the common ones");
	n = syncfolders_plan(&c, (1u << SG_SAVES), NULL, 0, NULL, 0, f);
	CHECK(n == 0, "no Bios folder with the group off");
	syncfolders_json(&(sync_folder){ "zyperos-states", "S", "/x", SG_STATES }, "S", NULL, 0, json, sizeof json);
	CHECK(strstr(json, "\"ignoreDelete\":false") && strstr(json, "\"fsWatcherEnabled\":true"),
	      "the other folders as they were: %s", json);

	/* Judged by size, by the name's firmware line; any size with none */
	CHECK(syncbios_judge(fw, 4, "bios7.bin", 16384) == SBJ_GOOD, "a good bios7.bin");
	CHECK(syncbios_judge(fw, 4, "BIOS7.BIN", 16384) == SBJ_GOOD, "a name's case does not count");
	CHECK(syncbios_judge(fw, 4, "bios7.bin", 0) == SBJ_BAD, "a 0-byte one is a wrong size");
	CHECK(syncbios_judge(fw, 4, "firmware.bin", 524288) == SBJ_GOOD &&
	      syncbios_judge(fw, 4, "firmware.bin", 131072) == SBJ_GOOD &&
	      syncbios_judge(fw, 4, "firmware.bin", 200000) == SBJ_BAD, "a name's three sizes");
	CHECK(syncbios_judge(fw, 4, "dc/dc_nvmem.bin", 5) == SBJ_ANY, "a name with no line: any size");

	/* Rule 1, 2 and 3: what a held file, or one of a wrong size, becomes */
	memset(&gl, 0, sizeof gl);
	CHECK(syncbios_decide(SBJ_GOOD, &gl) == SBS_SHARE, "rule 1: no other has it, sent");
	CHECK(syncbios_decide(SBJ_ANY, &gl) == SBS_SHARE, "rule 1: any file no other has, sent");
	CHECK(syncbios_decide(SBJ_BAD, &gl) == SBS_HOLD, "rule 2: a wrong size no other has: kept here, never sent");
	gl = (syncbios_global){ true, 262144, SBJ_GOOD, true };
	CHECK(syncbios_decide(SBJ_GOOD, &gl) == SBS_SHARE, "the same bytes as the shared one: sent, nothing moves");
	gl.same = false;
	CHECK(syncbios_decide(SBJ_GOOD, &gl) == SBS_ASIDE, "rule 3: both good, other bytes: the shared one stays");
	CHECK(syncbios_decide(SBJ_ANY, &(syncbios_global){ true, 9, SBJ_ANY, false }) == SBS_ASIDE,
	      "rule 3 for a name with no line too");
	CHECK(syncbios_decide(SBJ_BAD, &gl) == SBS_ASIDE, "rule 2: a wrong size here, a good one there: it comes");
	gl.judged = SBJ_BAD;
	CHECK(syncbios_decide(SBJ_GOOD, &gl) == SBS_SHARE_NEWER, "rule 2: good here, a wrong size there: ours, newer");
	CHECK(syncbios_decide(SBJ_BAD, &gl) == SBS_HOLD, "two wrong sizes: neither sent");
	CHECK(syncbios_copy_wins(SBJ_GOOD, true, SBJ_BAD) && !syncbios_copy_wins(SBJ_GOOD, true, SBJ_GOOD) &&
	      !syncbios_copy_wins(SBJ_ANY, true, SBJ_ANY) && !syncbios_copy_wins(SBJ_BAD, true, SBJ_GOOD) &&
	      !syncbios_copy_wins(SBJ_GOOD, false, SBJ_ANY),
	      "a conflict copy takes the name only when it is good and the file there is not");

	/* The ignore lines: held, then the wrong sizes, each once, escaped */
	snprintf(held[0], SYNCBIOS_REL, "bios9.bin");
	snprintf(held[1], SYNCBIOS_REL, "dc/a[1]*.bin");
	snprintf(held[2], SYNCBIOS_REL, "firmware.bin");
	snprintf(bad[0], SYNCBIOS_REL, "firmware.bin");
	snprintf(bad[1], SYNCBIOS_REL, "bios7.bin");
	syncbios_ignores(text, sizeof text, held, 3, bad, 2);
	CHECK(strstr(text, "*.zyperos-new\n") && strstr(text, "\n/bios9.bin\n") && strstr(text, "\n/dc/a\\[1\\]\\*.bin\n") &&
	      strstr(text, "\n/bios7.bin\n") && strstr(text, "/firmware.bin") &&
	      !strstr(strstr(text, "/firmware.bin") + 1, "/firmware.bin"),
	      "held and wrong sizes, a name once, escaped: %s", text);
	n = syncbios_held(text, got, 4);
	CHECK(n == 3 && !strcmp(got[0], "bios9.bin") && !strcmp(got[1], "dc/a[1]*.bin") && !strcmp(got[2], "firmware.bin"),
	      "the held names read back: %d", n);
	syncbios_ignores(text, sizeof text, NULL, 0, bad, 1);
	CHECK(syncbios_held(text, got, 4) == 0 && strstr(text, "\n/firmware.bin\n"), "a wrong size is not held: %s", text);

	/* Syncthing's blocksHash (vectors from Python's hashlib, the same as
	 * Syncthing 2.2.0 gives for those bytes) */
	at("bios", root, sizeof root);
	mkdir(root, 0755);
	snprintf(p, sizeof p, "%s/big.bin", root);
	write_bytes(p, 300 * 1024, 7, 1797000000);
	CHECK(syncbios_blocks_hash(p, b64, sizeof b64) && !strcmp(b64, "tMwe7qLIegxuSZYZTTDxNgE6e2kepYLk6RMlhIjxq5I="),
	      "three blocks' blocksHash: %s", b64);
	snprintf(p, sizeof p, "%s/bios9.bin", root);
	write_bytes(p, 4096, 3, 1797000000);
	CHECK(syncbios_blocks_hash(p, b64, sizeof b64) && !strcmp(b64, "OjnmNwRXxB8b6IpJ9i4ZgBp1cObBdlBGydPSHGm1dP0="),
	      "one block's: %s", b64);
	snprintf(p, sizeof p, "%s/empty.bin", root);
	write_bytes(p, 0, 1, 1797000000);
	CHECK(syncbios_blocks_hash(p, b64, sizeof b64) && !strcmp(b64, "Xfbg4nYTWdMKgnUFjimfzAOBU0VF9Vz0PkGYP11MlFY="),
	      "an empty file's: %s", b64);

	/* The folder's files: not Syncthing's own, nor a temporary file; its
	 * folders; a conflict copy known as one */
	snprintf(p, sizeof p, "%s/dc", root);
	mkdir(p, 0755);
	snprintf(p, sizeof p, "%s/dc/dc_boot.bin", root);
	write_bytes(p, 10, 1, 1797000000);
	snprintf(p, sizeof p, "%s/.stfolder", root);
	mkdir(p, 0755);
	snprintf(p, sizeof p, "%s/.stfolder/syncthing-folder-1.txt", root);
	write_bytes(p, 1, 1, 1797000000);
	snprintf(p, sizeof p, "%s/.stignore", root);
	write_bytes(p, 1, 1, 1797000000);
	snprintf(p, sizeof p, "%s/x.bin.zyperos-new", root);
	write_bytes(p, 1, 1, 1797000000);
	snprintf(p, sizeof p, "%s/.syncthing.bios7.bin.tmp", root);
	write_bytes(p, 1, 1, 1797000000);
	snprintf(p, sizeof p, "%s/firmware.sync-conflict-20261212-185630-C4QU6PM.bin", root);
	write_bytes(p, 262144, 5, 1797003000);
	n = syncbios_list(root, files, 16);
	for (i = 0; i < n; i++) conflicts += files[i].conflict;
	CHECK(n == 5 && conflicts == 1, "big, bios9, empty, dc/dc_boot.bin and the conflict copy: %d (%d)", n, conflicts);
	CHECK(syncbios_conflict_of("firmware.sync-conflict-20261212-185630-C4QU6PM.bin", name, sizeof name) &&
	      !strcmp(name, "firmware.bin"), "a conflict copy's name: %s", name);
	CHECK(syncbios_conflict_of("dc/dc_boot.sync-conflict-20261212-185630-C4QU6PM.bin", name, sizeof name) &&
	      !strcmp(name, "dc/dc_boot.bin"), "in a folder: %s", name);
	CHECK(!syncbios_conflict_of("my.sync-conflict-copy.bin", name, sizeof name), "a name like one is not one");

	/* Set aside into the older copies, the folder's path kept, never over
	 * another */
	CHECK(syncbios_aside(root, "dc/dc_boot.bin", 1797000000), "set aside");
	snprintf(p, sizeof p, "%s/dc/dc_boot.bin", root);
	CHECK(!exists(p), "gone from its place");
	snprintf(p, sizeof p, "%s/dc/dc_boot.bin", root);
	write_bytes(p, 10, 2, 1797000000);
	CHECK(syncbios_aside(root, "dc/dc_boot.bin", 1797000000), "another of the same second set aside");
	{
		DIR *d;
		int k = 0;

		snprintf(p, sizeof p, "%s/.stversions/dc", root);
		if ((d = opendir(p))) {
			struct dirent *e;

			while ((e = readdir(d))) k += !strncmp(e->d_name, "dc_boot~", 8) && strstr(e->d_name, ".bin");
			closedir(d);
		}
		CHECK(k == 2, "both in .stversions/dc, under Syncthing's version names: %d", k);
	}
}


/* ---- one name for a game spelled in two cases ------------------------------ */

/* The one name in `dir` that is `name` in any case, into `out`; how many */
static int names_like(const char *dir, const char *name, char *out, size_t n)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	int k = 0;

	out[0] = '\0';
	if (!d) return 0;
	while ((e = readdir(d)))
		if (!strcasecmp(e->d_name, name)) {
			snprintf(out, n, "%s", e->d_name);
			k++;
		}
	closedir(d);
	return k;
}

#define THE "Sonic The Hedgehog (USA, Europe)"
#define the "Sonic the Hedgehog (USA, Europe)"

static void check_case(void)
{
	char pixel[512], r36s[512], p[1200], local[1200], remote[1200], got[512], real[1200];
	struct stat st;
	bool insensitive;
	FILE *f;
	int side;

	/* Two cards, as my Pixel 2 and my R36S had them: one game's cheats
	 * under two spellings of its name */
	at("pixel", pixel, sizeof pixel);
	at("r36s", r36s, sizeof r36s);
	for (side = 0; side < 2; side++) {
		const char *root = side ? r36s : pixel;

		mkdir(root, 0755);
		snprintf(p, sizeof p, "%s/Genesis", root);
		mkdir(p, 0755);
		snprintf(p, sizeof p, "%s/Genesis/.libretro", root);
		mkdir(p, 0755);
		snprintf(p, sizeof p, "%s/Genesis/.libretro/%s", root, side ? THE : the);
		mkdir(p, 0755);
		snprintf(p, sizeof p, "%s/Genesis/.libretro/%s/Sonic.cht", root, side ? THE : the);
		write_file(p, "cheats = 1\n", 1797000000);
	}
	/* What Syncthing reports on each: the other's spelling it cannot take */
	CHECK(synccase_clash(pixel, "Genesis/.libretro/Sonic The Hedgehog (USA, Europe)/Sonic.cht", local, sizeof local,
	                     remote, sizeof remote) &&
	      !strcmp(local, "Genesis/.libretro/Sonic the Hedgehog (USA, Europe)") &&
	      !strcmp(remote, "Genesis/.libretro/Sonic The Hedgehog (USA, Europe)"),
	      "the Pixel 2's clash: the folder as the card has it and as the other has it: %s / %s", local, remote);
	CHECK(!synccase_clash(pixel, "Genesis/.libretro/Sonic the Hedgehog (USA, Europe)/Sonic.cht", local, sizeof local,
	                      remote, sizeof remote), "its own spelling is no clash");
	CHECK(!synccase_clash(pixel, "Genesis/.libretro/Streets of Rage/x.cht", local, sizeof local, remote, sizeof remote),
	      "a path not there in any case is no clash");
	/* One rule on both, from the same index: the newer, a tie the first in
	 * byte order */
	CHECK(synccase_keep_remote(100, 200, "a", "b") && !synccase_keep_remote(200, 100, "a", "b"), "the newer kept");
	CHECK(synccase_keep_remote(100, 100, the, THE) == !synccase_keep_remote(100, 100, THE, the) &&
	      synccase_keep_remote(100, 100, the, THE), "a tie: the first in byte order, the same from either side");
	/* The R36S's spelling is the newer: the Pixel 2 renames its folder, the
	 * R36S renames nothing */
	for (side = 0; side < 2; side++) {
		const char *root = side ? r36s : pixel;
		long long lt = side ? 200 : 100, rt = side ? 100 : 200;
		char rel[1200];

		snprintf(rel, sizeof rel, "Genesis/.libretro/%s/Sonic.cht", side ? the : THE);
		if (synccase_clash(root, rel, local, sizeof local, remote, sizeof remote) &&
		    synccase_keep_remote(lt, rt, local, remote))
			CHECK(synccase_rename(root, local, remote), "renamed");
	}
	snprintf(p, sizeof p, "%s/Genesis/.libretro", pixel);
	CHECK(names_like(p, the, got, sizeof got) == 1 && !strcmp(got, THE), "the Pixel 2's folder now: %s", got);
	snprintf(p, sizeof p, "%s/Genesis/.libretro/%s/Sonic.cht", pixel, THE);
	CHECK(file_has(p, "cheats = 1"), "its cheats in it");
	snprintf(p, sizeof p, "%s/Genesis/.libretro", r36s);
	CHECK(names_like(p, the, got, sizeof got) == 1 && !strcmp(got, THE), "the R36S's as it was: %s", got);
	CHECK(!synccase_clash(pixel, "Genesis/.libretro/Sonic The Hedgehog (USA, Europe)/Sonic.cht", local, sizeof local,
	                      remote, sizeof remote) &&
	      !synccase_clash(r36s, "Genesis/.libretro/Sonic The Hedgehog (USA, Europe)/Sonic.cht", local, sizeof local,
	                      remote, sizeof remote),
	      "one name on both: nothing left that either cannot take (both at 100%%)");
	snprintf(p, sizeof p, "%s/Genesis/.libretro", pixel);
	CHECK(names_like(p, "Sonic The Hedgehog (USA, Europe).zyperos-new", got, sizeof got) == 0, "no temporary name left");

	/* A name from Syncthing is not trusted: no ".." or "." part, no
	 * absolute path, no empty part, no temporary name, no link followed,
	 * and a rename only of a plain file or folder in its own folder */
	{
		char out[1200], link[1200];

		snprintf(p, sizeof p, "%s/outside", scratch);
		mkdir(p, 0755);
		snprintf(p, sizeof p, "%s/outside/Sonic the Hedgehog (USA, Europe)", scratch);
		mkdir(p, 0755);
		CHECK(!synccase_clash(pixel, "../outside/Sonic The Hedgehog (USA, Europe)", local, sizeof local, remote,
		                      sizeof remote), "a \"..\" part is refused");
		CHECK(!synccase_clash(pixel, "Genesis/./.libretro/Sonic The Hedgehog (USA, Europe)/Sonic.cht", local,
		                      sizeof local, remote, sizeof remote), "a \".\" part is refused");
		snprintf(out, sizeof out, "%s/outside/Sonic The Hedgehog (USA, Europe)", scratch);
		CHECK(!synccase_clash(pixel, out, local, sizeof local, remote, sizeof remote), "an absolute name is refused");
		CHECK(!synccase_clash(pixel, "Genesis//.libretro/Sonic The Hedgehog (USA, Europe)", local, sizeof local, remote,
		                      sizeof remote), "an empty part is refused");
		/* A link in the folder to a folder outside it, where a name in
		 * another case is: never walked */
		snprintf(link, sizeof link, "%s/Genesis/away", pixel);
		snprintf(out, sizeof out, "%s/outside", scratch);
		CHECK(!symlink(out, link), "a link made");
		CHECK(!synccase_clash(pixel, "Genesis/away/Sonic The Hedgehog (USA, Europe)", local, sizeof local, remote,
		                      sizeof remote), "a link part stops the walk: nothing outside is looked at");
		snprintf(link, sizeof link, "%s/Genesis/.libretro/Streets", pixel);
		snprintf(out, sizeof out, "%s/outside/Sonic the Hedgehog (USA, Europe)", scratch);
		CHECK(!symlink(out, link), "a link made");
		CHECK(!synccase_clash(pixel, "Genesis/.libretro/STREETS", local, sizeof local, remote, sizeof remote),
		      "a link in another case is no clash");
		CHECK(!synccase_rename(pixel, "Genesis/.libretro/Streets", "Genesis/.libretro/STREETS"),
		      "a link is never renamed");
		CHECK(!synccase_rename(pixel, "../outside/Sonic the Hedgehog (USA, Europe)",
		                       "../outside/Sonic The Hedgehog (USA, Europe)"), "a \"..\" name is never renamed");
		CHECK(!synccase_rename(pixel, "Genesis/.libretro/Sonic The Hedgehog (USA, Europe)",
		                       "Genesis/Sonic The Hedgehog (USA, Europe)"), "nor moved to another folder");
		CHECK(!synccase_rename(pixel, "Genesis/.libretro/Sonic The Hedgehog (USA, Europe)",
		                       "Genesis/.libretro/Streets of Rage"), "nor renamed to another name");
		CHECK(!synccase_rename(pixel, "Genesis/away/Sonic the Hedgehog (USA, Europe)",
		                       "Genesis/away/Sonic The Hedgehog (USA, Europe)"), "nor anything through a link");
		snprintf(p, sizeof p, "%s/outside", scratch);
		CHECK(names_like(p, the, got, sizeof got) == 1 && !strcmp(got, the), "outside the folder, untouched: %s", got);
		CHECK(!synccase_clash(pixel, "Genesis/.libretro/Sonic The Hedgehog (USA, Europe).zyperos-new", local,
		                      sizeof local, remote, sizeof remote), "a temporary name is refused");
	}

	/* A save renamed to the shared name is found and kept under it: the
	 * game's own spelling finds it, a write under that spelling keeps the
	 * card's (on a card that ignores case; a disk that does not has no such
	 * clash) */
	snprintf(p, sizeof p, "%s/saves-case", scratch);
	mkdir(p, 0755);
	snprintf(p, sizeof p, "%s/saves-case/%s.srm", scratch, THE);
	write_file(p, "shared", 1797000000);
	snprintf(p, sizeof p, "%s/saves-case/%s.srm", scratch, the);
	insensitive = !stat(p, &st);
	if (insensitive) {
		CHECK(atomic_card_path(p, real, sizeof real) && strstr(real, THE), "the card's name for the game's: %s", real);
		if ((f = atomic_open(p, 0644))) {
			fputs("written by the game", f);
			CHECK(atomic_commit(f, p), "written");
		}
		snprintf(p, sizeof p, "%s/saves-case", scratch);
		CHECK(names_like(p, the, got, sizeof got) == 0 && names_like(p, THE ".srm", got, sizeof got) == 1 &&
		      !strcmp(got, "Sonic The Hedgehog (USA, Europe).srm"),
		      "a write under the game's spelling keeps the card's name: %s", got);
	} else {
		CHECK(!atomic_card_path(p, real, sizeof real) && !strcmp(real, p),
		      "a disk that tells case apart: the name as given");
	}
	/* Two saves of a game named in two cases: found, and the pick keeps
	 * the card's name */
	snprintf(p, sizeof p, "%s/saves-case/Sonic The Hedgehog (USA, Europe).sync-conflict-20261212-143012-PX27F2A.srm",
	         scratch);
	write_file(p, "other", 1797003000);
	snprintf(p, sizeof p, "%s/saves-case", scratch);
	{
		syncconfl_file two[2];

		CHECK(syncconfl_pair(p, "Sonic the Hedgehog (USA, Europe).srm", two) ||
		      !insensitive, "two saves found under the game's own spelling");
		CHECK(syncconfl_find(p, "Sonic the Hedgehog (USA, Europe).srm", two, 2) == 1,
		      "the conflict copy found in another case");
		CHECK(syncconfl_resolve(p, "Sonic the Hedgehog (USA, Europe).srm",
		                        "Sonic The Hedgehog (USA, Europe).sync-conflict-20261212-143012-PX27F2A.srm"),
		      "the pick kept");
		CHECK(names_like(p, THE ".srm", got, sizeof got) == 1 && !strcmp(got, "Sonic The Hedgehog (USA, Europe).srm"),
		      "under the shared name, never the game's other spelling: %s", got);
	}
}
#undef THE
#undef the

/* ---- two saves of one game -------------------------------------------- */

static void check_conflict(void)
{
	char dir[512], p[1024];
	syncconfl_file two[2], v[SYNCCONFL_MAX];
	DIR *d;
	int n;

	at("saves", dir, sizeof dir);
	mkdir(dir, 0755);
	snprintf(p, sizeof p, "%s/Moss Knight.srm", dir);
	write_file(p, "brick", 1797000000);
	snprintf(p, sizeof p, "%s/Moss Knight.sync-conflict-20261211-143012-PX27F2A.srm", dir);
	write_file(p, "pixel", 1797003000);
	snprintf(p, sizeof p, "%s/Sky Tide.srm", dir);
	write_file(p, "other", 1797000000);
	CHECK(syncconfl_find(dir, "Sky Tide.srm", v, SYNCCONFL_MAX) == 0, "another game has none");
	CHECK(syncconfl_pair(dir, "Moss Knight.srm", two) &&
	      !strcmp(two[0].name, "Moss Knight.sync-conflict-20261211-143012-PX27F2A.srm") &&
	      !strcmp(two[0].by, "PX27F2A") && !strcmp(two[1].name, "Moss Knight.srm"),
	      "both, newer first, the seven characters in the copy's name (whose change won against it): %s (%s)",
	      two[0].name, two[0].by);
	/* The player picks the newer, the conflict copy */
	CHECK(syncconfl_resolve(dir, "Moss Knight.srm", two[0].name), "the pick kept");
	snprintf(p, sizeof p, "%s/Sky Tide.srm", dir);
	CHECK(file_has(p, "other") && exists(p), "the other game untouched");
	snprintf(p, sizeof p, "%s/Moss Knight.srm", dir);
	CHECK(file_has(p, "pixel"), "the picked one has the save's name");
	n = syncconfl_versions(dir, "Moss Knight.srm", v, SYNCCONFL_MAX);
	CHECK(n == 1 && strstr(v[0].name, "Moss Knight~") && strstr(v[0].name, ".srm"),
	      "the other in the older copies: %d %s", n, n ? v[0].name : "");
	CHECK(syncconfl_find(dir, "Moss Knight.srm", v, SYNCCONFL_MAX) == 0, "no conflict copy left");
	/* Put back: the older one plays, and the one now is kept */
	n = syncconfl_versions(dir, "Moss Knight.srm", v, SYNCCONFL_MAX);
	CHECK(n == 1 && syncconfl_put_back(dir, "Moss Knight.srm", v[0].name), "put back");
	CHECK(file_has(p, "brick"), "the older save plays");
	n = syncconfl_versions(dir, "Moss Knight.srm", v, SYNCCONFL_MAX);
	CHECK(n == 1, "the one before is now the older copy: %d", n);
	/* Nothing else in the older copies */
	snprintf(p, sizeof p, "%s/.stversions", dir);
	if ((d = opendir(p))) {
		struct dirent *e;
		int k = 0;

		while ((e = readdir(d))) k += e->d_name[0] != '.';
		closedir(d);
		CHECK(k == 1, "one older copy, no half-written file: %d", k);
	}
}

/* Who played a version: each handheld's own sessions in its lists file
 * (src/synclists.h), the one whose session held the moment; and a file set
 * aside into the root older copies of its Syncthing folder */
static void check_who_played(void)
{
	char dir[512], p[1024], by[8];
	syncconfl_session s[16];
	FILE *f;
	int n;

	at("lists", dir, sizeof dir);
	mkdir(dir, 0755);
	snprintf(p, sizeof p, "%s/3TAAKFN.txt", dir);
	if ((f = fopen(p, "w"))) {
		fputs("zyperos-lists\t1\nname\tPixel 2 A3F6\n"
		      "sess\t1797475000.100.NDS\tMario Kart DS.zip\t60\tquit\n"
		      "sess\t1797475000.100.NDS\tMario Kart DS (USA).zip\t1440\tquit\n"
		      "sess\t1797479000.100.GBA\tMario Kart DS.zip\t60\tquit\n", f);
		fclose(f);
	}
	snprintf(p, sizeof p, "%s/LR4VC34.txt", dir);
	if ((f = fopen(p, "w"))) {
		fputs("zyperos-lists\t1\nname\tR36S A3F6\nsess\t1797476000.9.NDS\tMario Kart DS.zip\t100\tquit\n", f);
		fclose(f);
	}
	snprintf(p, sizeof p, "%s/notes.txt", dir);
	if ((f = fopen(p, "w"))) {
		fputs("sess\t1797476000.9.NDS\tMario Kart DS.zip\t100\tquit\n", f);
		fclose(f);
	}
	n = syncconfl_sessions(dir, NULL, "NDS", "Mario Kart DS.zip", s, 16);
	CHECK(n == 2, "the game's sessions, one a handheld, the same name on another system and in no "
	      "handheld's file left out: %d", n);
	CHECK(syncconfl_sessions(dir, "LR4VC34", "NDS", "Mario Kart DS.zip", s, 16) == 1 && !strcmp(s[0].by, "3TAAKFN"),
	      "this handheld's own file skipped (its library holds its own)");
	n = syncconfl_sessions(dir, NULL, "NDS", "Mario Kart DS.zip", s, 16);
	CHECK(syncconfl_played_at(s, n, 1797475030, by) && !strcmp(by, "3TAAKFN"), "in a session: %s", by);
	CHECK(syncconfl_played_at(s, n, 1797475062, by) && !strcmp(by, "3TAAKFN"),
	      "two seconds past its end (a card's step): still it");
	CHECK(!syncconfl_played_at(s, n, 1797475063, by) && !by[0], "three past: nobody");
	CHECK(syncconfl_played_at(s, n, 1797475998, by) && !strcmp(by, "LR4VC34"), "two before a start: that one");
	/* Two handhelds playing it at one moment: not known which */
	s[n] = s[0];
	s[n].start = 1797476050;
	snprintf(s[n].by, sizeof s[n].by, "3TAAKFN");
	CHECK(!syncconfl_played_at(s, n + 1, 1797476060, by) && !by[0], "two handhelds' sessions at once: no maker");

	/* Set aside into the folder's root older copies, folders made */
	at("states", dir, sizeof dir);
	snprintf(p, sizeof p, "mkdir -p '%s/nds'", dir);
	if (system(p)) { }
	snprintf(p, sizeof p, "%s/nds/Race.zip.auto.state", dir);
	write_file(p, "race", 1797000000);
	{
		char sub[600], vdir[700];

		snprintf(sub, sizeof sub, "%s/nds", dir);
		snprintf(vdir, sizeof vdir, "%s/.stversions/nds", dir);
		CHECK(syncconfl_set_aside(sub, vdir, "Race.zip.auto.state") && !exists(p), "a refused resume set aside");
		n = 0;
		{
			DIR *d = opendir(vdir);
			struct dirent *e;

			while (d && (e = readdir(d))) n += !strncmp(e->d_name, "Race.zip.auto~", 14);
			if (d) closedir(d);
		}
		CHECK(n == 1, "in .stversions/nds at the folder's root, under Syncthing's version name: %d", n);
		CHECK(!syncconfl_set_aside(sub, vdir, "Race.zip.auto.state"), "nothing there: nothing set aside");
	}
}

/* ---- who is trusted, the datagrams, the REST paths ----------------------- */

static void check_security(void)
{
	const char *a = "MFZWI3D-BONSGYC-YLTMRWG-C43ENR5-QXGZDMM-FZWI3DP-BONSGYY-LTMRWAD";
	const char *b = "P56IOI7-MZJNU2Y-IQGDREY-DM2MGTI-MGL3BXN-PQ6W5BM-TBBZ4TJ-XZWICQ2";
	const char *pc = "AIR6LPZ-7K4PTTV-UXQSMUU-CPQ5YWH-OEDFIIQ-JUG777G-2YQXXR5-YD6AWQR";
	char trusted[SYNCPEERS_TRUST_MAX] = "", msg[256], id[80], name[64], enc[256];

	/* A handheld being paired (added to Syncthing, not confirmed) and a
	 * computer not yet accepted: no folder */
	CHECK(!syncpeers_trusted(trusted, b, NULL) && !syncpeers_trusted(trusted, pc, NULL),
	      "nothing trusted before the player confirms");
	CHECK(syncpeers_trust_add(trusted, sizeof trusted, b) && syncpeers_trusted(trusted, b, NULL),
	      "the code confirmed: trusted");
	CHECK(!syncpeers_trusted(trusted, a, pc), "a handheld introduced by a computer not accepted: no folder");
	CHECK(syncpeers_trust_add(trusted, sizeof trusted, pc) && syncpeers_trusted(trusted, a, pc),
	      "a handheld introduced by an accepted computer: trusted");
	CHECK(!syncpeers_trust_add(trusted, sizeof trusted, pc), "once");
	CHECK(syncpeers_trust_del(trusted, sizeof trusted, pc) && !syncpeers_trusted(trusted, a, pc) &&
	      syncpeers_trusted(trusted, b, NULL), "the computer taken out, its introduced ones too");
	CHECK(!syncpeers_trust_add(trusted, sizeof trusted, "not an id"), "no ID, no trust");

	snprintf(msg, sizeof msg, "ZSYNC1\tHERE\t%s\tBrick\x1b[2J 0C11\n", b);
	CHECK(syncbeacon_parse(msg, id, sizeof id, name, sizeof name) == SB_HERE && !strcmp(name, "Brick[2J 0C11"),
	      "a name without its control characters: %s", name);
	snprintf(msg, sizeof msg, "ZSYNC1\tYES\t%s\tBrick 0C11", b);
	CHECK(syncbeacon_parse(msg, id, sizeof id, name, sizeof name) == SB_BAD, "a yes is taken from no datagram");
	snprintf(msg, sizeof msg, "ZSYNC1\tPAIR\tMFZWI3D-BONSGYC\tX");
	CHECK(syncbeacon_parse(msg, id, sizeof id, name, sizeof name) == SB_BAD, "a short ID is none");
	snprintf(msg, sizeof msg, "ZSYNC1\tNO\t%s\tBrick 0C11", b);
	CHECK(syncbeacon_parse(msg, id, sizeof id, name, sizeof name) == SB_NO, "a no is read");
	CHECK(syncbeacon_from_peer("192.168.1.20", "192.168.1.20") && !syncbeacon_from_peer("192.168.1.66", "192.168.1.20") &&
	      !syncbeacon_from_peer("192.168.1.20", ""), "and counts only from the pairing's address");

	CHECK(stapi_enc("Zelda & Link #2 (v1.1?) 100%\x01.srm", enc, sizeof enc) &&
	      !strcmp(enc, "Zelda%20%26%20Link%20%232%20%28v1.1%3F%29%20100%25%01.srm"), "encoded: %s", enc);
	CHECK(stapi_enc("Pokémon.srm", enc, sizeof enc) && !strcmp(enc, "Pok%C3%A9mon.srm"), "UTF-8 encoded: %s", enc);
	CHECK(stapi_path_ok("/rest/db/file?folder=zyperos-saves-gba&file=Zelda%20%26.srm"), "an encoded path goes");
	CHECK(!stapi_path_ok("/rest/db/file?folder=x&file=a b.srm") && !stapi_path_ok("/rest/db/file?file=a\r\nX: y") &&
	      !stapi_path_ok("/rest/db/file?file=a#b") && !stapi_path_ok("/other") && !stapi_path_ok(NULL),
	      "a space, a line break, a #, or no /rest/: refused");
	{
		stapi s = { 1, "k" };
		int st;

		CHECK(!stapi_req(&s, "GET", "/rest/x y", NULL, &st) && st == -1, "stapi_req refuses it before any connection");
	}
}

int main(void)
{
	snprintf(scratch, sizeof scratch, "/tmp/zyperos-sync-check-XXXXXX");
	if (!mkdtemp(scratch)) { perror("mkdtemp"); return 2; }
	check_pair();
	check_rule();
	check_lists();
	check_groups();
	check_folders();
	check_conflict();
	check_who_played();
	check_bios();
	check_case();
	check_security();
	{
		char cmd[300];

		snprintf(cmd, sizeof cmd, "rm -rf '%s'", scratch);
		if (system(cmd)) { }
	}
	if (failures) {
		fprintf(stderr, "sync-check: %d of %d failed\n", failures, checks);
		return 1;
	}
	printf("sync-check: %d checks passed\n", checks);
	return 0;
}
