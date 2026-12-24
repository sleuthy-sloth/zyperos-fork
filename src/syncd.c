/* SPDX-License-Identifier: GPL-3.0-only */
/* Sync's engine: Syncthing as the launcher's child (src/syncd.h) */
#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "db.h"
#include "device/profile.h"
#include "i18n.h"
#include "platform.h"
#include "rajson.h"
#include "atomic.h"
#include "stapi.h"
#include "syncbios.h"
#include "synccase.h"
#include "syncd.h"
#include "taskhold.h"
#include "syncfile.h"
#include "syncfolders.h"
#include "synclists.h"
#include "syncpair.h"
#include "syncpeers.h"
#include "wifi.h"

#define SYNCD_SYSTEMS 96
#define POLL_MS       1000     /* Sync's thread's own look, a second apart on the home */
#define EV_WAIT_S     25       /* the events asked with a long wait: answered as one comes, or after this */
#define ASK_MS        1000     /* a pairing datagram said again while unanswered */
#define NEAR_KEEP_MS  6000     /* a handheld not heard for this long is off the list */
#define FETCH_MS      250      /* a game's newer save asked about again while its start waits */
#define CASE_Q        16       /* paths Syncthing could not take for their case, looked at a pass */
#define CASE_KEPT     64       /* names renamed to another device's case, kept as they are */
#define CASE_NAME     1200     /* a clash's name on the card: synccase_clash's local and remote */
#define JOBS          16
#define RESULTS       64       /* the last jobs' results, by number */

typedef struct {
	char id[SYNCD_ID], name[SYNCD_NAME], addr[48];
	unsigned seen;
} near_hh;

typedef enum { JOB_ADD, JOB_REMOVE, JOB_UNPEND, JOB_SCAN, JOB_NOW } job_kind;

/* A device's word on one folder (fstate's) */
typedef struct {
	char dev[8];
	long long counted, heard;
	bool word;
} fdev;

typedef struct {
	char id[SYNCFOLDERS_ID];
	bool scanning;
	long need;
	/* in Syncthing's error state, and its words ("insufficient space on
	 * disk for database ...: current 12.3 MB < required 64 MB") */
	bool error;
	char why[160];
	/* What a game's start reads at once (launch_settled), as Syncthing's
	 * events keep it: `need` known from a summary of Syncthing's (its
	 * FolderSummary, or /rest/db/status), and for each device that sent an
	 * index of the folder or gave its word on it (by its first seven): the
	 * sequence of its index that summary counted, the newest a
	 * RemoteIndexUpdated said came in, and its word on the folder since it
	 * last connected (its remoteState not "unknown") */
	bool summed;
	fdev d[SYNCD_DEVICES];
	int nd;
	/* and whether that summary was made after the last index another
	 * device sent (`riu`, one more each): Syncthing makes a folder's
	 * summaries one after another, so the second said after an index came
	 * was begun after it, and so was one Sync asked for after it
	 * (/rest/db/status); the first may have been begun before it */
	unsigned riu;
	int sums;
	bool exact;
} fstate;

typedef struct {
	job_kind kind;
	char id[SYNCD_ID];            /* a device's, or for a scan the folder's */
	char name[SYNCD_NAME], addr[48];
	bool introducer;
	syncd_job n;
} job;

/* Who touches what. The launcher's thread: the switches, the facts, the
 * process's start and its stop for a game (fork and a signal, no wait), the
 * datagrams, the databases. Sync's thread: every REST request, Syncthing's
 * stop when Sync goes off (it waits for it), and the card's work that comes
 * with them. Everything here is under `mu`; Sync's thread lets go of it for
 * each request and each piece of the card's work, so the launcher's thread
 * never waits on either. */
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;

static struct {
	bool engine, on, started_once;
	unsigned mask;
	char name[SYNCD_NAME];
	char model[24];               /* this handheld's model, its device id */
	char *systems[SYNCD_SYSTEMS], *cores[SYNCD_SYSTEMS];
	int nsys;
	stapi api;
	char bin[512], home[600], log[600];
	long pid;
	bool stopped, ready, configured, failed;
	/* when the engine last went on (started, or continued after a stop),
	 * by plat_now_ms: a device away is named only once it had
	 * SYNCSTAT_AWAY_S to reach it (src/syncrule.h) */
	unsigned run_ms;
	char my_id[SYNCD_ID], my_short[SYNCPAIR_SHORT_MAX];
	syncstat st;
	long long ev_since, last_kept;
	/* the events' own thread: a request out with a long wait while
	 * Syncthing runs (the way its own web page follows it), so what the
	 * events say is here as they happen; live once one was answered with
	 * no event lost, for the Syncthing started last (ev_gen) */
	pthread_t ev_th;
	bool ev_on, ev_live;
	unsigned ev_gen;
	/* the devices Sync's folders are shared with (the last plan sent): a
	 * device they are not shared with has no copy of them to wait for */
	char peers[SYNCD_DEVICES][SYNCD_ID];
	int npeers;
	/* this Syncthing has Sync's folders as the plan (fp) says */
	bool planned;
	/* the devices connected as the events said (Sync's thread reads them
	 * all again only at its pass): a start counts these as well as the
	 * ones its last read found */
	char evconn[SYNCD_DEVICES][SYNCD_ID];
	int nevconn;
	/* the start's facts to read from Syncthing once (it started, an event
	 * was lost, the folders or the devices changed): Sync's thread's */
	bool settle_dirty;
	unsigned next_poll;
	sync_run run;
	bool in_game;
	syncd_device dev[SYNCD_DEVICES];
	int ndev;
	/* every device Syncthing has, the ones not shown too */
	char cfg_ids[SYNCD_DEVICES * 2][SYNCD_ID];
	int ncfg;
	bool folders_dirty, devices_dirty, lists_dirty, settings_dirty, pending_dirty, status_dirty;
	unsigned changed;
	/* each folder as Syncthing's events say: looking at it for changes,
	 * and the files this one still needs in it */
	fstate fs[SYNCFOLDERS_MAX];
	int nfs;
	/* the launchers' datagrams */
	int beacon;
	near_hh near[SYNCD_NEAR];
	int nnear;
	unsigned asked_at;
	/* a pairing this one started, or another asks */
	struct {
		syncd_pair_state state;
		char id[SYNCD_ID], name[SYNCD_NAME], addr[48];
		bool initiator;
		unsigned said_at;
		syncd_job add;
	} pair;
	struct {
		bool on, seen;          /* asked by datagram; seen in Syncthing's pending devices */
		char id[SYNCD_ID], name[SYNCD_NAME], addr[48];
	} in;
	/* a phone or a computer: what is found, and the one picked */
	bool looking, watching;
	syncd_found found[SYNCD_FOUND];
	int nfound;
	char hub_id[SYNCD_ID];
	syncd_hub_kind hub_state;
	bool hub_confirmed;
	/* the devices the player confirmed (src/syncpeers.h), sync.trusted */
	char trusted[SYNCPEERS_TRUST_MAX];
	/* a game's start: is a newer save on its way, and two saves met; its
	 * system's BIOS files on their way */
	struct {
		bool on, known, need, asking, bios_need;
		char folder[256], stem[512], base[512], from[SYNCD_NAME], bios[512];
		unsigned next;
		/* the newer copy the start waited for: its Syncthing folder and
		 * name, its version, the device that had it, and the game's file
		 * on the card (a conflict copy of it looked for there) */
		bool want, conflict_said;
		char want_fid[SYNCFOLDERS_ID], want_rel[1100], want_ver[512], want_dev[SYNCD_ID], want_name[SYNCD_NAME];
		char want_dir[900], want_file[600];
	} fetch;
	/* who last changed a game's auto state (syncd_state_by) */
	struct {
		bool on, known;
		char rel[1024], by[8];
	} by;
	/* What Syncs' BIOS group (src/syncbios.h): the firmware lines it judges
	 * by (set once, never changed: read without `mu`), Bios/ to be looked at
	 * again, the folder in Syncthing's config, files still held or of a
	 * wrong size (another device's list awaited), and what the last look
	 * saw, so an unchanged Bios/ is not scanned again */
	cfg_firmware fw[CFG_FIRMWARE];
	int nfw;
	bool bios_dirty, bios_folder, bios_waits;
	unsigned long long bios_seen;
	/* Sync's folders where they are on the card (the last plan sent), and
	 * the paths Syncthing could not take for their case (src/synccase.h) */
	struct { char id[SYNCFOLDERS_ID], path[SYNCFOLDERS_PATH]; } fp[SYNCFOLDERS_MAX];
	int nfp;
	struct { char folder[SYNCFOLDERS_ID], rel[1024]; } cq[CASE_Q];
	int ncq;
	/* the names this handheld renamed to another device's case, kept so
	 * as its game's files are written again under its own spelling
	 * (names_keep); set once at syncd_init and as Sync renames, read on the
	 * launcher's thread at a game's end, both under `mu` */
	struct { char root[SYNCFOLDERS_PATH], rel[CASE_NAME]; } kept[CASE_KEPT];
	int nkept;
	/* Sync's thread and its jobs */
	pthread_t th;
	bool th_on, th_exit, wake, quit_asked, quitting, copy_asked;
	job q[JOBS];
	int nq;
	syncd_job next_job, done_job;
	/* the last Sync Now, while it runs its row says so */
	syncd_job now_job;
	unsigned char result[RESULTS];
	/* what the launcher's thread last drew */
	char drawn[96];
	sync_mark drawn_mark;
	int drawn_pct;
	/* a shot's made-up state (syncd_shot): nothing runs, nothing is asked */
	bool shot;
	char shot_ask[SYNCD_NAME];
} g = { .beacon = -1 };

#define LOCK()   pthread_mutex_lock(&mu)
#define UNLOCK() pthread_mutex_unlock(&mu)

static int bios_prepare(bool hold_all, char (*was)[SYNCBIOS_REL], int nwas);
static void names_keep(void);
static void abs_after(struct timespec *ts, unsigned ms);

static long long now_s(void)
{
	return (long long)time(NULL);
}

/* Sync's thread told there is something to do now */
static void poke(void)
{
	g.wake = true;
	pthread_cond_broadcast(&cv);
}

/* A folder's line in g.fs, made at its first event */
static fstate *folder_state(const char *id)
{
	static fstate none;
	int i;

	for (i = 0; i < g.nfs; i++)
		if (!strcmp(g.fs[i].id, id)) return &g.fs[i];
	if (!id[0] || g.nfs >= SYNCFOLDERS_MAX) {
		memset(&none, 0, sizeof none);
		return &none;
	}
	memset(&g.fs[g.nfs], 0, sizeof g.fs[0]);
	snprintf(g.fs[g.nfs].id, sizeof g.fs[0].id, "%s", id);
	return &g.fs[g.nfs++];
}

/* A folder in Syncthing's error state: the first one's words, NULL for none */
static const char *any_error(void)
{
	int i;

	for (i = 0; i < g.nfs; i++)
		if (g.fs[i].error) return g.fs[i].why;
	return NULL;
}

static bool any_scanning(void)
{
	int i;

	for (i = 0; i < g.nfs; i++)
		if (g.fs[i].scanning) return true;
	return false;
}

/* A folder's line for a device (its first seven), made at its first word;
 * NULL when the line is full */
static fdev *fdev_of(fstate *fs, const char *dev, bool make)
{
	char sh[8];
	int i;

	snprintf(sh, sizeof sh, "%.7s", dev ? dev : "");
	if (!sh[0]) return NULL;
	for (i = 0; i < fs->nd; i++)
		if (!strcmp(fs->d[i].dev, sh)) return &fs->d[i];
	if (!make || fs->nd >= SYNCD_DEVICES) return NULL;
	memset(&fs->d[fs->nd], 0, sizeof fs->d[0]);
	snprintf(fs->d[fs->nd].dev, sizeof fs->d[0].dev, "%s", sh);
	return &fs->d[fs->nd++];
}

/* One of the devices Sync's folders are shared with */
static bool peer_is(const char *id)
{
	int i;

	for (i = 0; i < g.npeers; i++)
		if (syncpair_same(g.peers[i], id)) return true;
	return false;
}

static long need_here(void)
{
	long n = 0;
	int i;

	for (i = 0; i < g.nfs; i++) n += g.fs[i].need > 0 ? g.fs[i].need : 0;
	return n;
}

/* ---- paths -------------------------------------------------------------- */

static void path_of(char *out, size_t n, const char *base, const char *rel)
{
	snprintf(out, n, "%s/%s", base, rel);
}

static void lists_dir(char *out, size_t n)    { path_of(out, n, P_SHARED, "sync/lists"); }
static void settings_dir(char *out, size_t n) { path_of(out, n, P_SHARED, "sync/settings"); }
static void private_dir(char *out, size_t n)  { path_of(out, n, P_SHARED, "sync/private"); }

/* ---- the process --------------------------------------------------------- */

static bool alive(void)
{
	return g.pid > 0 && kill((pid_t)g.pid, 0) == 0;
}

/* A key for the REST API: 32 letters and digits from the kernel's random,
 * made once and kept in the handheld's database (sync.api.key, which
 * --dump does not show) */
static void api_key(void)
{
	static const char abc[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
	unsigned char r[32];
	int fd, i;

	if (db_get_str(db_dev(), "sync.api.key", g.api.key, sizeof g.api.key, "") && strlen(g.api.key) >= 32)
		return;
	if ((fd = open("/dev/urandom", O_RDONLY | O_CLOEXEC)) < 0) return;
	if (read(fd, r, sizeof r) == (ssize_t)sizeof r) {
		for (i = 0; i < 32; i++) g.api.key[i] = abc[r[i] % (sizeof abc - 1)];
		g.api.key[32] = '\0';
		db_set_str(db_dev(), "sync.api.key", g.api.key);
	}
	close(fd);
}

/* The launcher's thread: a fork and an exec, no wait on Syncthing (its
 * first answer is Sync's thread's to wait for) */
static void start(void)
{
	char addr[64], key[96], *argv[7];
	const char *env[5];
	char oom[64];
	FILE *f;

	if (alive()) return;
	api_key();
	if (!g.api.key[0]) return;
	/* Syncthing scans every folder as it starts: Bios/'s ignore lines right
	 * before it does, so a file of a wrong size put on the card meanwhile
	 * is never sent (src/syncbios.h) */
	if (g.mask & (1u << SG_BIOS)) bios_prepare(false, NULL, -1);
	/* and the names Sync shares in another case than the games' own, as a
	 * game left them if the handheld went off in it (names_keep) */
	names_keep();
	syncfile_mkdirs(g.home);
	path_of(oom, sizeof oom, P_USERDATA, "logs");
	syncfile_mkdirs(oom);
	snprintf(addr, sizeof addr, "STGUIADDRESS=http://127.0.0.1:%d", g.api.port);
	snprintf(key, sizeof key, "STGUIAPIKEY=%s", g.api.key);
	/* One process (STMONITORED: Syncthing's own monitor would be a second
	 * one, restarting it; the launcher is its owner here), its log in a file
	 * of its own; the key and the address in its environment, not on its
	 * command line */
	env[0] = "STMONITORED=yes";
	env[1] = "STNODEFAULTFOLDER=1";
	env[2] = addr;
	env[3] = key;
	env[4] = NULL;
	argv[0] = "/bin/sh";
	argv[1] = "-c";
	argv[2] = "exec \"$0\" serve --home=\"$1\" --no-browser --no-upgrade --no-port-probing > \"$2\" 2>&1";
	argv[3] = g.bin;
	argv[4] = g.home;
	argv[5] = g.log;
	argv[6] = NULL;
	g.pid = plat_spawn_detached_pid(argv, env, g.home);
	g.stopped = false;
	g.run_ms = plat_now_ms();
	g.ready = g.configured = g.failed = false;
	g.ev_since = 0;
	g.ev_gen++;
	g.ev_live = false;
	g.nevconn = 0;
	g.planned = false;
	/* What another Syncthing said of its folders is not this one's */
	g.nfs = 0;
	g.settle_dirty = true;
	g.folders_dirty = g.devices_dirty = g.lists_dirty = g.settings_dirty = true;
	/* and the devices checked once it answers, whatever its events say */
	g.status_dirty = true;
	if (g.pid <= 0) {
		fprintf(stderr, "sync: could not start %s\n", g.bin);
		g.pid = 0;
		g.failed = true;
		return;
	}
	/* First to go when a game needs the memory: started again on the home */
	snprintf(oom, sizeof oom, "/proc/%ld/oom_score_adj", g.pid);
	if ((f = fopen(oom, "w"))) {
		fputs("1000", f);
		fclose(f);
	}
	fprintf(stderr, "sync: Syncthing started (pid %ld)\n", g.pid);
	poke();
}

static void stop_process(void)
{
	if (!alive() || g.stopped || g.quitting) return;
	kill((pid_t)g.pid, SIGSTOP);
	g.stopped = true;
	syncstat_halt(&g.st, now_s());
}

static void cont_process(void)
{
	if (!alive() || !g.stopped) return;
	kill((pid_t)g.pid, SIGCONT);
	g.stopped = false;
	g.run_ms = plat_now_ms();
	/* What was up to date is not known after a stop (syncstat_halt): the
	 * devices checked again at once, so a short stop that changes nothing
	 * (no event at all) still ends in a check */
	g.status_dirty = true;
	poke();
}

/* Syncthing told to stop (it closes its database and goes), and waited
 * for; one that does not answer is told by its signal. Under `mu`, let go
 * of while it waits. */
static void quit_locked(void)
{
	long pid = g.pid;
	stapi api = g.api;
	int i;

	if (pid <= 0 || kill((pid_t)pid, 0)) {
		g.pid = 0;
		g.ready = g.configured = false;
		return;
	}
	g.quitting = true;
	if (g.stopped) {
		kill((pid_t)pid, SIGCONT);
		g.stopped = false;
	}
	UNLOCK();
	if (!stapi_do(&api, "POST", "/rest/system/shutdown", NULL)) kill((pid_t)pid, SIGTERM);
	for (i = 0; i < 100 && !kill((pid_t)pid, 0); i++) {
		struct timespec ts = { 0, 50 * 1000000L };

		nanosleep(&ts, NULL);
	}
	if (!kill((pid_t)pid, 0)) kill((pid_t)pid, SIGKILL);
	LOCK();
	if (g.pid == pid) g.pid = 0;
	g.ready = g.configured = g.quitting = false;
	fprintf(stderr, "sync: Syncthing stopped\n");
}

/* ---- Sync's thread: its requests ------------------------------------------ */

/* Syncthing running and not stopped: a request to one stopped for a game or
 * going away would only wait for its socket's end */
static bool can_ask(void)
{
	return !g.shot && g.run == SR_RUN && g.pid > 0 && !g.stopped && !g.quitting;
}

/* A request, `mu` let go of while it goes; its status into `status` (-1
 * when nothing answered, or it was not asked) */
static char *rest(const char *method, const char *path, const char *body, int *status)
{
	stapi api;
	char *b;
	int st = -1;

	if (status) *status = -1;
	if (!can_ask()) return NULL;
	api = g.api;
	UNLOCK();
	b = stapi_req(&api, method, path, body, &st);
	LOCK();
	if (status) *status = st;
	return b;
}

static char *get(const char *path)
{
	int st;
	char *b = rest("GET", path, NULL, &st);

	if (st != 200) { free(b); return NULL; }
	return b;
}

static bool rdo(const char *method, const char *path, const char *body)
{
	int st;
	char *b = rest(method, path, body, &st);

	free(b);
	return st >= 200 && st < 300;
}

static bool rpath(char *out, size_t n, const char *head, const char *a, const char *mid, const char *b);
static void trust_save(void);

/* ---- the launchers' datagrams (the launcher's thread) --------------------- */

static void beacon_open(void)
{
	struct sockaddr_in a;
	int one = 1, s;

	if (g.beacon >= 0) return;
	if ((s = socket(AF_INET, SOCK_DGRAM, 0)) < 0) return;
	fcntl(s, F_SETFD, FD_CLOEXEC);
	fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
	setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
	setsockopt(s, SOL_SOCKET, SO_BROADCAST, &one, sizeof one);
	memset(&a, 0, sizeof a);
	a.sin_family = AF_INET;
	a.sin_port = htons(SYNCD_BEACON_PORT);
	a.sin_addr.s_addr = htonl(INADDR_ANY);
	if (bind(s, (struct sockaddr *)&a, sizeof a) < 0) {
		close(s);
		return;
	}
	g.beacon = s;
}

static void beacon_close(void)
{
	if (g.beacon >= 0) close(g.beacon);
	g.beacon = -1;
	g.nnear = 0;
}

/* "ZSYNC1<TAB>word<TAB>this one's ID<TAB>its name", to `addr` or to all */
static void beacon_say(const char *word, const char *addr)
{
	struct sockaddr_in a;
	char msg[256];
	int n;

	if (g.beacon < 0 || !g.my_id[0]) return;
	n = snprintf(msg, sizeof msg, "ZSYNC1\t%s\t%s\t%s\n", word, g.my_id, g.name);
	if (n < 0 || (size_t)n >= sizeof msg) return;
	memset(&a, 0, sizeof a);
	a.sin_family = AF_INET;
	a.sin_port = htons(SYNCD_BEACON_PORT);
	if (!addr) a.sin_addr.s_addr = htonl(INADDR_BROADCAST);
	else if (inet_pton(AF_INET, addr, &a.sin_addr) != 1) return;
	sendto(g.beacon, msg, (size_t)n, 0, (struct sockaddr *)&a, sizeof a);
}

static void near_put(const char *id, const char *name, const char *addr, unsigned now)
{
	int i;

	for (i = 0; i < g.nnear; i++)
		if (syncpair_same(g.near[i].id, id)) break;
	if (i == g.nnear) {
		if (g.nnear >= SYNCD_NEAR) return;
		g.nnear++;
	}
	snprintf(g.near[i].id, sizeof g.near[i].id, "%s", id);
	snprintf(g.near[i].name, sizeof g.near[i].name, "%s", name);
	snprintf(g.near[i].addr, sizeof g.near[i].addr, "%s", addr);
	g.near[i].seen = now;
}

/* A job for Sync's thread: its number, 0 when the queue is full */
static syncd_job job_put(job_kind kind, const char *id, const char *name, const char *addr, bool introducer)
{
	job *j;

	if (g.nq >= JOBS) return 0;
	j = &g.q[g.nq++];
	memset(j, 0, sizeof *j);
	j->kind = kind;
	snprintf(j->id, sizeof j->id, "%s", id ? id : "");
	snprintf(j->name, sizeof j->name, "%s", name ? name : "");
	snprintf(j->addr, sizeof j->addr, "%s", addr ? addr : "");
	j->introducer = introducer;
	j->n = ++g.next_job;
	if (!j->n) j->n = ++g.next_job;   /* 0 is none */
	poke();
	return j->n;
}

static void beacon_read(unsigned now)
{
	char buf[512], from[48], id[SYNCD_ID], name[SYNCD_NAME];
	struct sockaddr_in a;
	socklen_t al;
	ssize_t n;

	if (g.beacon < 0) return;
	for (;;) {
		syncbeacon_kind k;

		al = sizeof a;
		n = recvfrom(g.beacon, buf, sizeof buf - 1, 0, (struct sockaddr *)&a, &al);
		if (n <= 0) break;
		buf[n] = '\0';
		if (!inet_ntop(AF_INET, &a.sin_addr, from, sizeof from)) continue;
		if ((k = syncbeacon_parse(buf, id, sizeof id, name, sizeof name)) == SB_BAD) continue;
		if (syncpair_same(id, g.my_id)) continue;   /* our own broadcast */
		if (k == SB_ASK) {
			near_put(id, name, from, now);
			beacon_say("HERE", from);
		} else if (k == SB_HERE) {
			near_put(id, name, from, now);
		} else if (k == SB_PAIR) {
			/* Another handheld picked this one: asked here only once its
			 * own Syncthing asked too, under that ID (syncd_incoming) */
			if (g.pair.state == SYNCD_PAIR_NONE && (!g.in.on || !syncpair_same(g.in.id, id))) {
				memset(&g.in, 0, sizeof g.in);
				g.in.on = true;
				snprintf(g.in.id, sizeof g.in.id, "%s", id);
				snprintf(g.in.name, sizeof g.in.name, "%s", name);
				snprintf(g.in.addr, sizeof g.in.addr, "%s", from);
				g.pending_dirty = true;
				poke();
			}
		} else if (k == SB_NO) {
			/* Only from the address the pairing is with */
			if (g.pair.state != SYNCD_PAIR_NONE && g.pair.state != SYNCD_PAIR_DONE &&
			    syncpair_same(g.pair.id, id) && syncbeacon_from_peer(from, g.pair.addr)) {
				g.pair.state = SYNCD_PAIR_REFUSED;
				if (syncpeers_trust_del(g.trusted, sizeof g.trusted, g.pair.id)) trust_save();
				job_put(JOB_REMOVE, g.pair.id, NULL, NULL, false);
			}
			if (g.in.on && syncpair_same(g.in.id, id) && syncbeacon_from_peer(from, g.in.addr))
				memset(&g.in, 0, sizeof g.in);
		}
	}
	/* The ones not heard lately are gone */
	{
		int i, k = 0;

		for (i = 0; i < g.nnear; i++)
			if (now - g.near[i].seen < NEAR_KEEP_MS) g.near[k++] = g.near[i];
		g.nnear = k;
	}
}

/* ---- Syncthing's config (Sync's thread) ----------------------------------- */

/* A REST path with a device's or a folder's ID, or a file's name, in it:
 * each part percent-encoded (src/stapi.h), never taken as it is */
static bool rpath(char *out, size_t n, const char *head, const char *a, const char *mid, const char *b)
{
	char ea[600], eb[1800];
	int w;

	if (!stapi_enc(a, ea, sizeof ea) || (b && !stapi_enc(b, eb, sizeof eb))) return false;
	w = snprintf(out, n, "%s%s%s%s", head, ea, mid ? mid : "", b ? eb : "");
	return w > 0 && (size_t)w < n;
}

/* A plain IPv4 address, "192.168.1.23", and nothing else: what came from
 * the network (discovery, a pending device's address) goes into a REST
 * body only so */
static bool plain_ipv4(const char *a)
{
	struct in_addr in;

	return a && *a && strlen(a) < 16 && inet_pton(AF_INET, a, &in) == 1;
}

/* The launcher's thread: the list into the database */
static void trust_save(void)
{
	db_set_str(db_dev(), "sync.trusted", g.trusted);
}

/* "2026-12-12T00:37:01.123Z" as unix time; 0 for none (Syncthing's zero,
 * year 1) */
static long long iso_time(const char *s)
{
	struct tm tm;
	int y, mo, d, h, mi, se;

	if (!s || sscanf(s, "%d-%d-%dT%d:%d:%d", &y, &mo, &d, &h, &mi, &se) != 6 || y < 2000) return 0;
	memset(&tm, 0, sizeof tm);
	tm.tm_year = y - 1900;
	tm.tm_mon = mo - 1;
	tm.tm_mday = d;
	tm.tm_hour = h;
	tm.tm_min = mi;
	tm.tm_sec = se;
	return (long long)timegm(&tm);
}

static bool configured_has(const char *id)
{
	int i;

	for (i = 0; i < g.ncfg; i++)
		if (syncpair_same(g.cfg_ids[i], id)) return true;
	return false;
}

static void devices_read(void)
{
	char *cfg = get("/rest/config/devices"), *con = get("/rest/system/connections");
	char *stats = get("/rest/stats/device");
	jsv it = { 0 }, e, v, conns = { 0 }, st = { 0 };
	syncd_device dev[SYNCD_DEVICES];
	char paused[SYNCD_DEVICES][SYNCD_ID];
	int n = 0, ncfg = 0, np = 0;

	if (!cfg) {
		free(con);
		free(stats);
		return;
	}
	if (stats) st = js_root(stats, strlen(stats));
	if (con) {
		jsv root = js_root(con, strlen(con));

		js_member(root, "connections", &conns);
	}
	{
		jsv root = js_root(cfg, strlen(cfg));

		while (js_next(root, &it, &e)) {
			syncd_device d;
			jsv c, cv;

			memset(&d, 0, sizeof d);
			if (!js_member(e, "deviceID", &v) || !js_str(v, d.id, sizeof d.id)) continue;
			if (syncpair_same(d.id, g.my_id)) continue;
			if (ncfg < SYNCD_DEVICES * 2) snprintf(g.cfg_ids[ncfg++], SYNCD_ID, "%s", d.id);
			/* Paused: only Sync Now pauses one, for the moment between its
			 * two requests (now_run); one left so (the handheld off between
			 * them) is resumed here, so no device stays unreached */
			if (js_member(e, "paused", &v) && js_is_true(v) && np < SYNCD_DEVICES)
				snprintf(paused[np++], SYNCD_ID, "%s", d.id);
			if (n >= SYNCD_DEVICES) continue;
			if (js_member(e, "name", &v)) js_str(v, d.name, sizeof d.name);
			if (js_member(e, "introducedBy", &v)) js_str(v, d.via, sizeof d.via);
			/* the folders are shared with it, by the trust rule itself
			 * (peers_all's), its introducer's ID still there */
			d.paired = syncpeers_trusted(g.trusted, d.id, d.via);
			if (conns.b && js_member(conns, d.id, &c) && js_member(c, "connected", &cv))
				d.connected = js_is_true(cv);
			if (st.b && js_member(st, d.id, &c) && js_member(c, "lastSeen", &cv)) {
				char t[40];

				if (js_str(cv, t, sizeof t)) d.seen = iso_time(t);
			}
			/* A device being added that never answered yet is not one of
			 * the player's devices */
			if (!d.name[0] && !d.connected) continue;
			dev[n++] = d;
		}
	}
	/* Who introduced each: its name, not its ID */
	{
		int i, k;

		for (i = 0; i < n; i++) {
			char via[SYNCD_NAME] = "";

			if (!dev[i].via[0]) continue;
			for (k = 0; k < n; k++)
				if (syncpair_same(dev[k].id, dev[i].via)) snprintf(via, sizeof via, "%s", dev[k].name);
			snprintf(dev[i].via, sizeof dev[i].via, "%s", via[0] ? via : "Syncthing");
		}
	}
	/* What the last devices_status said, kept for each still connected */
	{
		int i, k;

		for (i = 0; i < n; i++)
			for (k = 0; k < g.ndev && dev[i].connected; k++)
				if (syncpair_same(g.dev[k].id, dev[i].id) && g.dev[k].known) {
					dev[i].known = true;
					dev[i].to_send = g.dev[k].to_send;
					dev[i].to_get = g.dev[k].to_get;
				}
	}
	{
		int i, k;

		/* a device connected that the folders are shared with: its word
		 * on them, for a game's start */
		for (i = 0; i < n; i++)
			if (dev[i].connected && peer_is(dev[i].id)) g.settle_dirty = true;
		/* a paired device added or taken out (an introducer's, which comes
		 * with no event but ConfigSaved): the devices checked again */
		for (i = 0; i < n; i++) {
			for (k = 0; k < g.ndev && !syncpair_same(g.dev[k].id, dev[i].id); k++) { }
			if (dev[i].paired != (k < g.ndev && g.dev[k].paired)) g.status_dirty = true;
		}
		for (k = 0; k < g.ndev; k++) {
			for (i = 0; i < n && !syncpair_same(g.dev[k].id, dev[i].id); i++) { }
			if (g.dev[k].paired && i == n) g.status_dirty = true;
		}
	}
	memcpy(g.dev, dev, sizeof dev[0] * (size_t)n);
	g.ndev = n;
	g.ncfg = ncfg;
	free(cfg);
	free(con);
	free(stats);
	{
		int i;

		for (i = 0; i < np; i++) {
			char path[256];

			fprintf(stderr, "sync: %.7s was left paused; resumed\n", paused[i]);
			if (rpath(path, sizeof path, "/rest/system/resume?device=", paused[i], NULL, NULL))
				rdo("POST", path, NULL);
		}
	}
}

/* What each connected device still needs from this one (Syncthing's
 * completion over every folder shared with it) and what this one still
 * needs; then the check (src/syncrule.h's syncstat_check) of every paired
 * device this one has met: reached and needing nothing, with nothing left
 * here, every one of them, is Up to Date, its time renewed at every check,
 * whether anything moved or not; and the one not reached that was seen
 * longest ago is kept for the row */
static void devices_status(void)
{
	char ids[SYNCD_DEVICES][SYNCD_ID];
	long items_of[SYNCD_DEVICES];
	syncstat_dev sd[SYNCD_DEVICES];
	int nd = 0, ns = 0, i, d;
	long here = need_here();
	bool scanning = any_scanning();

	for (d = 0; d < g.ndev; d++)
		if (g.dev[d].connected) snprintf(ids[nd++], SYNCD_ID, "%s", g.dev[d].id);
	for (i = 0; i < nd; i++) {
		char path[256], *b;
		jsv root, v;
		long items = -1;

		items_of[i] = -1;
		if (!rpath(path, sizeof path, "/rest/db/completion?device=", ids[i], NULL, NULL) || !(b = get(path))) continue;
		root = js_root(b, strlen(b));
		if (js_member(root, "needItems", &v)) items = js_int(v);
		if (js_member(root, "needDeletes", &v) && items >= 0) {
			long dels = js_int(v);

			items += dels;
			free(b);
			b = NULL;
			/* A file deleted here that the other one keeps (Bios/: ignoreDelete,
			 * src/syncbios.h) is never sent: not left between the two */
			if (dels > 0 && g.bios_folder &&
			    rpath(path, sizeof path, "/rest/db/completion?folder=" SYNCBIOS_FOLDER "&device=", ids[i], NULL, NULL) &&
			    (b = get(path))) {
				jsv r2 = js_root(b, strlen(b));

				if (js_member(r2, "needDeletes", &v)) items -= js_int(v);
				if (items < 0) items = 0;
			}
		}
		free(b);
		if (items < 0) continue;
		items_of[i] = items;
		for (d = 0; d < g.ndev; d++)
			if (syncpair_same(g.dev[d].id, ids[i])) {
				g.dev[d].known = true;
				g.dev[d].to_send = (int)items;
				g.dev[d].to_get = (int)here;
			}
	}
	/* The check: the devices the folders are shared with, but a handheld a
	 * computer introduced that this one never met (it syncs through that
	 * computer, "Through Den PC" on Devices) */
	for (d = 0; d < g.ndev && ns < SYNCD_DEVICES; d++) {
		long items = -1;

		if (!g.dev[d].paired || (!g.dev[d].connected && g.dev[d].seen <= 0)) continue;
		for (i = 0; i < nd; i++)
			if (syncpair_same(ids[i], g.dev[d].id)) items = items_of[i];
		sd[ns].name = g.dev[d].name;
		sd[ns].reached = g.dev[d].connected && items >= 0;
		sd[ns].matched = sd[ns].reached && items == 0;
		sd[ns].seen = g.dev[d].seen;
		ns++;
	}
	syncstat_check(&g.st, sd, ns, !here && !scanning && !any_error(), now_s());
}

/* The devices the folders are shared with: the trusted ones
 * (src/syncpeers.h) that Syncthing knows; -1 when Syncthing did not say,
 * so no folder is sent with nobody in it */
static int peers_all(char ids[][SYNCD_ID], int max)
{
	char *cfg = get("/rest/config/devices");
	jsv it = { 0 }, e, v;
	int n = 0;

	if (!cfg) return -1;
	{
		jsv root = js_root(cfg, strlen(cfg));

		while (js_next(root, &it, &e) && n < max) {
			char by[SYNCD_ID] = "";

			if (!js_member(e, "deviceID", &v) || !js_str(v, ids[n], SYNCD_ID)) continue;
			if (syncpair_same(ids[n], g.my_id)) continue;
			if (js_member(e, "introducedBy", &v)) js_str(v, by, sizeof by);
			/* Only the ones the player confirmed here, and the handhelds a
			 * confirmed computer introduced: a handheld still being paired
			 * gets no folder */
			if (!syncpeers_trusted(g.trusted, ids[n], by)) continue;
			n++;
		}
	}
	free(cfg);
	return n;
}

/* The Roms folders with a folder of their own in Saves/, and the cores'
 * (g.systems never changes after syncd_init: no `mu` needed) */
static int save_dirs(const char *dirs[], int max, const char *cores[], int *ncores)
{
	char base[600], p[1200];
	struct stat st;
	int n = 0, i;

	snprintf(base, sizeof base, "%s/Saves", P_CARD);
	for (i = 0; i < g.nsys && n < max; i++) {
		snprintf(p, sizeof p, "%s/%s", base, g.systems[i]);
		if (!stat(p, &st) && S_ISDIR(st.st_mode)) dirs[n++] = g.systems[i];
	}
	*ncores = 0;
	for (i = 0; SYNCFOLDERS_CORE_DIRS[i]; i++) {
		snprintf(p, sizeof p, "%s/%s", base, SYNCFOLDERS_CORE_DIRS[i]);
		if (!stat(p, &st) && S_ISDIR(st.st_mode)) cores[(*ncores)++] = SYNCFOLDERS_CORE_DIRS[i];
	}
	return n;
}

/* "ZyperOS Cores.txt" in the states' folder: each system's cores, since a
 * state loads only in the core that made it (its DIATOMST header names it),
 * for whoever opens the folder on another device. Without `mu`. */
static void cores_note(unsigned mask)
{
	char p[700], line[256];
	char *t = NULL;
	size_t n = 0, cap = 0;
	int i;

	if (!(mask & (1u << SG_STATES))) return;
	for (i = 0; i <= g.nsys; i++) {
		int w = i < g.nsys ? snprintf(line, sizeof line, "%s: %s\n", g.systems[i], g.cores[i] ? g.cores[i] : "")
		                   : snprintf(line, sizeof line, "A save state loads only in the core that made it.\n");
		char *nt;

		if (w < 0) continue;
		if (n + (size_t)w + 1 > cap) {
			cap = (n + (size_t)w + 1) * 2;
			if (!(nt = realloc(t, cap))) { free(t); return; }
			t = nt;
		}
		memcpy(t + n, line, (size_t)w + 1);
		n += (size_t)w;
	}
	snprintf(p, sizeof p, "%s/.zyperos/ZyperOS Cores.txt", P_SHARED);
	if (t) syncfile_write_if_changed(p, t, n);
	free(t);
}

/* A growing text */
typedef struct {
	char *b;
	size_t n, cap;
	bool bad;
} text;

static void text_add(text *t, const char *s, size_t len)
{
	if (t->bad) return;
	if (t->n + len + 1 > t->cap) {
		size_t nc = (t->n + len + 1) * 2;
		char *nb = realloc(t->b, nc);

		if (!nb) { t->bad = true; return; }
		t->b = nb;
		t->cap = nc;
	}
	memcpy(t->b + t->n, s, len);
	t->n += len;
	t->b[t->n] = '\0';
}

/* Sync's folders as the plan says, sent as ONE change of Syncthing's config
 * (PUT /rest/config/folders, the whole list). Syncthing saves its whole
 * config.xml to the card, synced, and restarts what changed at every change
 * asked of it: a request a folder had a handheld wait a save of it per
 * folder, twenty and more on a card with saves of many systems, as Sync was
 * turned on and again as each device was added. A folder already as the
 * plan has it goes back as Syncthing gave it, so it is not restarted; one
 * that is not Sync's goes back untouched. Under `mu`, let go of for the
 * requests and the card's work. False when Syncthing did not take it. */
static bool folders_apply(void)
{
	static sync_folder plan[SYNCFOLDERS_MAX], where[SYNCFOLDERS_MAX];
	static char peers[SYNCD_DEVICES][SYNCD_ID], json[8192];
	static bool changed[SYNCFOLDERS_MAX], present[SYNCFOLDERS_MAX], ignores[SYNCFOLDERS_MAX];
	const char *dirs[SYNCD_SYSTEMS], *cores[8], *pp[SYNCD_DEVICES];
	syncfolders_card c = { P_CARD, P_SHARED };
	char my_id[SYNCD_ID], dropped[SYNCFOLDERS_MAX][SYNCFOLDERS_ID];
	unsigned mask = g.mask;
	int nd, nc, np, n, i, ndrop = 0;
	bool change = false, ok = true, first = true;
	text body = { 0 };
	char *have;
	jsv root, it = { 0 }, e, v;

	snprintf(my_id, sizeof my_id, "%s", g.my_id);
	if (!my_id[0] || !(have = get("/rest/config/folders"))) return false;
	if ((np = peers_all(peers, SYNCD_DEVICES)) < 0) {
		free(have);
		return false;
	}
	for (i = 0; i < np; i++) pp[i] = peers[i];
	UNLOCK();
	nd = save_dirs(dirs, SYNCD_SYSTEMS, cores, &nc);
	n = syncfolders_plan(&c, mask, dirs, nd, cores, nc, plan);
	memcpy(where, plan, sizeof plan[0] * (size_t)n);
	memset(present, 0, sizeof present);
	root = js_root(have, strlen(have));
	text_add(&body, "[", 1);
	/* What is there: the folders that are not Sync's as they are, Sync's
	 * that the plan has as they are when nothing changed, and the ones a
	 * group turned off left out (their files stay where they are) */
	while (js_next(root, &it, &e)) {
		char id[SYNCFOLDERS_ID], fp[SYNCFOLDERS_PATH];
		int k = n;

		if (js_member(e, "id", &v) && js_str(v, id, sizeof id) && syncfolders_group_of(id) != SG_COUNT) {
			for (k = 0; k < n && strcmp(plan[k].id, id); k++) { }
			if (k < n) present[k] = true;
			if (k == n) {
				if (ndrop < SYNCFOLDERS_MAX) snprintf(dropped[ndrop++], SYNCFOLDERS_ID, "%s", id);
				change = true;
				continue;
			}
			{
				jsv dl, dit = { 0 }, de;
				int nd2 = 0;

				jsv mf = { 0 }, mv;
				char unit[8] = "";

				if (js_member(e, "devices", &dl)) while (js_next(dl, &dit, &de)) nd2++;
				/* its free space in MB as Sync keeps it, not a config's 1% */
				if (js_member(e, "minDiskFree", &mf) && js_member(mf, "unit", &mv)) js_str(mv, unit, sizeof unit);
				if (!js_member(e, "path", &v) || !js_str(v, fp, sizeof fp) || strcmp(fp, plan[k].path) ||
				    nd2 != np + 1 || strcmp(unit, "MB") || !js_member(mf, "value", &mv) ||
				    js_int(mv) != SYNCFOLDERS_MIN_FREE_MB)
					continue;   /* sent as the plan has it, below */
			}
			plan[k].id[0] = '\0';   /* as it is: nothing to send for it */
		}
		if (!first) text_add(&body, ",", 1);
		text_add(&body, e.b, (size_t)(e.e - e.b));
		first = false;
	}
	for (i = 0; i < n; i++) {
		ignores[i] = changed[i] = plan[i].id[0] != '\0';
		if (!changed[i]) {
			/* Its config as it was, its ignore lines perhaps an earlier
			 * version's */
			char p[SYNCFOLDERS_PATH + 16], *t;
			size_t tn;

			snprintf(p, sizeof p, "%s/.stignore", where[i].path);
			t = syncfile_read(p, 1 << 20, &tn);
			ignores[i] = !syncfolders_ignored(where[i].group, t);
			free(t);
			continue;
		}
		change = true;
		syncfile_mkdirs(plan[i].path);
		/* Bios/ going to Syncthing for the first time: every file there held
		 * from its first scan, until another device's list is in
		 * (src/syncbios.h) */
		if (plan[i].group == SG_BIOS && !present[i]) bios_prepare(true, NULL, -1);
		if (!syncfolders_json(&plan[i], my_id, pp, np, json, sizeof json)) { body.bad = true; break; }
		if (!first) text_add(&body, ",", 1);
		text_add(&body, json, strlen(json));
		first = false;
	}
	text_add(&body, "]", 1);
	LOCK();
	if (change && !body.bad) ok = rdo("PUT", "/rest/config/folders", body.b);
	else if (body.bad) ok = false;
	/* The ignore lines of each changed folder, and of one that lacks some:
	 * a file Syncthing writes in the folder (.stignore), no change of its
	 * config */
	for (i = 0; ok && i < n; i++) {
		char path[256];

		if (!ignores[i] || !syncfolders_ignores_json(&where[i], json, sizeof json)) continue;
		if (rpath(path, sizeof path, "/rest/db/ignores?folder=", where[i].id, NULL, NULL)) rdo("POST", path, json);
	}
	if (ok) {
		bool bios = false;

		/* who the folders are shared with, and their facts for a start */
		for (g.npeers = 0; g.npeers < np; g.npeers++)
			snprintf(g.peers[g.npeers], SYNCD_ID, "%s", peers[g.npeers]);
		g.planned = true;
		g.settle_dirty = true;
		for (i = 0; i < n; i++) bios |= plan[i].group == SG_BIOS;
		/* where each of Sync's folders is, for a clash of case */
		for (g.nfp = 0; g.nfp < n; g.nfp++) {
			snprintf(g.fp[g.nfp].id, sizeof g.fp[0].id, "%s", where[g.nfp].id);
			snprintf(g.fp[g.nfp].path, sizeof g.fp[0].path, "%s", where[g.nfp].path);
		}
		/* Bios/ looked at once Syncthing has it, then as it changes */
		if (bios && !g.bios_folder) g.bios_dirty = true;
		g.bios_folder = bios;
	}
	if (ok)
		for (i = 0; i < ndrop; i++) {
			int k;

			syncstat_drop_folder(&g.st, dropped[i]);
			/* and what it last said of itself: a folder gone is not scanning */
			for (k = 0; k < g.nfs; k++)
				if (!strcmp(g.fs[k].id, dropped[i])) g.fs[k--] = g.fs[--g.nfs];
		}
	free(have);
	free(body.b);
	UNLOCK();
	cores_note(mask);
	LOCK();
	if (ok && change) fprintf(stderr, "sync: %d folders, sent as one change\n", n);
	return ok;
}

/* A folder another device offers that is one of Sync's, with its group on
 * here: taken, at the path Sync keeps it in */
static void pending_folders(void)
{
	char *b = get("/rest/cluster/pending/folders");
	jsv root, it = { 0 }, k, v;
	bool any = false;
	int i;

	if (!b) return;
	root = js_root(b, strlen(b));
	while (js_next_member(root, &it, &k, &v)) {
		char id[SYNCFOLDERS_ID], slug[64], p[1024];
		sync_group grp;

		if (!js_str(k, id, sizeof id) || (grp = syncfolders_group_of(id)) == SG_COUNT) continue;
		if (grp == SG_LOOK) grp = SG_LOOK;   /* the settings' folder: any settings group */
		if (!(g.mask & (1u << grp)) && grp != SG_LOOK) continue;
		if (grp != SG_SAVES) { any = true; continue; }
		/* A system's saves this card has no folder for yet */
		for (i = 0; i < g.nsys; i++) {
			if (!syncfolders_slug(g.systems[i], slug, sizeof slug)) continue;
			snprintf(p, sizeof p, "zyperos-saves-%s", slug);
			if (strcmp(p, id)) continue;
			snprintf(p, sizeof p, "%s/Saves/%s", P_CARD, g.systems[i]);
			syncfile_mkdirs(p);
			any = true;
		}
	}
	free(b);
	if (any) g.folders_dirty = true;
}

/* Its ID, and its name and options as the handheld's. Syncthing answering
 * with anything but its ID (a key it does not take) is a start that
 * failed. */
static void configure(void)
{
	char path[256], body[256], esc[128], name[SYNCD_NAME];
	int st;
	char *b = rest("GET", "/rest/system/status", NULL, &st);

	if (st > 0 && st != 200) {
		if (!g.failed) fprintf(stderr, "sync: Syncthing answered %d; see %s\n", st, g.log);
		g.failed = true;
	}
	if (st != 200) { free(b); return; }
	{
		jsv root = js_root(b, strlen(b)), v;

		if (js_member(root, "myID", &v)) js_str(v, g.my_id, sizeof g.my_id);
	}
	free(b);
	if (!g.my_id[0]) return;
	syncpair_short(g.my_id, g.my_short, sizeof g.my_short);
	/* Its name the handheld's; no usage or crash reports; no browser.
	 * Global discovery, relays and NAT traversal stay as Syncthing ships
	 * them, so paired devices meet from any network with no port opened
	 * by hand: a direct connection where one reaches, QUIC through both
	 * NATs where STUN finds the way, a relay (which cannot read what it
	 * carries) where nothing else does. natEnabled stays on although a
	 * handheld on a hotel's or a school's Wi-Fi gains little from asking
	 * its router for a port (UPnP, NAT-PMP, which such routers refuse):
	 * Syncthing turns STUN off with it (OptionsConfiguration.
	 * IsStunDisabled), and with STUN off a handheld behind a NAT meets the
	 * others through a relay alone, and relays differ: measured, an
	 * 18.6 MB state took 3.7 s over one public relay and 101 s over
	 * another (a save about a second over both), and one relay's session
	 * port did not answer at all; with STUN on, a handheld behind a NAT
	 * moved from its relay to a direct QUIC connection by itself. */
	snprintf(name, sizeof name, "%s", g.name);
	syncfolders_json_str(name, esc, sizeof esc);
	snprintf(body, sizeof body, "{\"name\":\"%s\"}", esc);
	if (rpath(path, sizeof path, "/rest/config/devices/", g.my_id, NULL, NULL)) rdo("PATCH", path, body);
	/* The database's free space in MB, not Syncthing's 1%: 1.2 GB of a
	 * 118 GB card, which a full game card does not have, and then no
	 * folder is scanned at all (SYNCFOLDERS_MIN_FREE_MB); every start, so a
	 * config made before says so too */
	snprintf(body, sizeof body, "{\"urAccepted\":-1,\"crashReportingEnabled\":false,\"startBrowser\":false,"
	         "\"minHomeDiskFree\":{\"value\":%d,\"unit\":\"MB\"}}", SYNCFOLDERS_MIN_FREE_MB);
	rdo("PATCH", "/rest/config/options", body);
	g.configured = true;
	/* the events' thread starts following it */
	pthread_cond_broadcast(&cv);
}

/* ---- the merges (the launcher's thread: the databases) -------------------- */

static void lists_merge(const char *my_short, const char *name, unsigned mask)
{
	char dir[600];
	synclists_result r;

	if (!(mask & (1u << SG_LISTS)) || !my_short[0]) return;
	lists_dir(dir, sizeof dir);
	syncfile_mkdirs(dir);
	if (synclists_merge(db_lib(), dir, my_short, name, now_s(), &r) && (r.favs_on || r.favs_off || r.sessions))
		g.changed |= 1u << SG_LISTS;
}

static void settings_merge(const char *my_short, const char *name, unsigned mask)
{
	char dir[600], conf[700];
	syncgroups_result r;
	unsigned m = mask & ~((1u << SG_SAVES) | (1u << SG_STATES) | (1u << SG_LISTS) | (1u << SG_BIOS) | (1u << SG_PRIVATE));
	int k;

	if (!my_short[0]) return;
	if (m) {
		settings_dir(dir, sizeof dir);
		syncfile_mkdirs(dir);
		if (syncgroups_merge(db_dev(), db_lib(), m, dir, my_short, name, g.model, now_s(), NULL, 0, NULL, NULL, &r))
			for (k = 0; k < SG_COUNT; k++)
				if (r.changed[k]) g.changed |= 1u << k;
	}
	if (mask & (1u << SG_PRIVATE)) {
		sync_net nets[SYNCGROUPS_NETS], add[SYNCGROUPS_NETS];
		int nnets = 0, nadd = 0, i;
		char *t;

		path_of(conf, sizeof conf, P_USERDATA, "wifi/wpa_supplicant.conf");
		if ((t = syncfile_read(conf, 1u << 20, NULL))) {
			nnets = syncgroups_wpa_parse(t, nets, SYNCGROUPS_NETS);
			free(t);
		}
		private_dir(dir, sizeof dir);
		syncfile_mkdirs(dir);
		if (syncgroups_merge(db_dev(), db_lib(), 1u << SG_PRIVATE, dir, my_short, name, g.model, now_s(), nets, nnets,
		                     add, &nadd, &r)) {
			if (r.changed[SG_PRIVATE]) g.changed |= 1u << SG_PRIVATE;
			for (i = 0; i < nadd; i++)
				if (wifi_remember(add[i].ssid, add[i].key_mgmt, add[i].psk)) g.changed |= 1u << SG_PRIVATE;
		}
	}
}

unsigned syncd_changed_take(void)
{
	unsigned c = g.changed;

	g.changed = 0;
	return c;
}

/* ---- the events (Sync's thread) ------------------------------------------- */


/* A folder's summary (its FolderSummary event's, or /rest/db/status's):
 * the files it still needs, and the sequence of each device's index it
 * counted, so an index that came in after it is known not to be in it */
static void summary_take(const char *folder, jsv sum)
{
	fstate *fs = folder_state(folder);
	jsv v, rs, it = { 0 }, k, sv;

	if (js_member(sum, "needFiles", &v)) fs->need = js_int(v);
	fs->summed = js_member(sum, "needFiles", &v);
	if (js_member(sum, "remoteSequence", &rs))
		while (js_next_member(rs, &it, &k, &sv)) {
			char dev[SYNCD_ID];
			fdev *d;

			if (js_str(k, dev, sizeof dev) && (d = fdev_of(fs, dev, true))) d->counted = js_int(sv);
		}
}

/* Every folder's word forgotten (an event lost): read again from
 * Syncthing by Sync's thread before a start trusts it */
static void words_forget(void)
{
	int i, k;

	for (i = 0; i < g.nfs; i++) {
		g.fs[i].summed = g.fs[i].exact = false;
		for (k = 0; k < g.fs[i].nd; k++) g.fs[i].d[k].word = false;
	}
	g.settle_dirty = true;
}

/* The events' answer `b` (the events' thread, under `mu`): true when one
 * of them is work for Sync's thread */
static bool events_take(const char *b)
{
	jsv root, it = { 0 }, e, v, d;
	bool any = false, first = true;

	root = js_root(b, strlen(b));
	while (js_next(root, &it, &e)) {
		char type[40], folder[SYNCFOLDERS_ID] = "", dev[SYNCD_ID] = "";
		long long id;

		if (!js_member(e, "id", &v)) continue;
		id = js_int(v);
		/* Syncthing numbers the events of one kind of request one after
		 * another: one skipped was dropped from its buffer (a thousand),
		 * and what it said is not known here any more */
		if (first && id > g.ev_since + 1) {
			if (g.ev_since) fprintf(stderr, "sync: events %lld to %lld lost; read again\n", g.ev_since + 1, id - 1);
			words_forget();
		}
		first = false;
		if (id > g.ev_since) g.ev_since = id;
		if (!js_member(e, "type", &v) || !js_str(v, type, sizeof type) || !js_member(e, "data", &d)) continue;
		any = true;
		if (js_member(d, "folder", &v)) js_str(v, folder, sizeof folder);
		if (strcmp(type, "ItemFinished") && strcmp(type, "ConfigSaved") && strcmp(type, "RemoteIndexUpdated"))
			g.status_dirty = true;
		/* Bios/: a file come in (a conflict copy goes, src/syncbios.h), or
		 * another device's list while a file waits on it */
		if (!strcmp(folder, SYNCBIOS_FOLDER) &&
		    (!strcmp(type, "ItemFinished") || (g.bios_waits && !strcmp(type, "FolderCompletion"))))
			g.bios_dirty = true;
		if (g.bios_waits && !strcmp(type, "DeviceConnected")) g.bios_dirty = true;
		if (!strcmp(type, "DeviceConnected") || !strcmp(type, "DeviceDisconnected")) {
			if (js_member(d, "id", &v) && js_str(v, dev, sizeof dev)) {
				int i;

				syncstat_peer_set(&g.st, dev, type[6] == 'C', now_s());
				/* Connected again: its word on each folder is to come */
				if (type[6] == 'C')
					for (i = 0; i < g.nfs; i++) {
						fdev *fd = fdev_of(&g.fs[i], dev, false);

						if (fd) fd->word = false;
					}
				/* and the start counts it connected from now, as the events
				 * say, before Sync's thread reads the devices again */
				for (i = 0; i < g.nevconn && !syncpair_same(g.evconn[i], dev); i++) { }
				if (type[6] == 'C' && i == g.nevconn && g.nevconn < SYNCD_DEVICES)
					snprintf(g.evconn[g.nevconn++], SYNCD_ID, "%s", dev);
				else if (type[6] == 'D' && i < g.nevconn)
					memmove(g.evconn[i], g.evconn[i + 1], sizeof g.evconn[0] * (size_t)(--g.nevconn - i));
			}
			g.devices_dirty = true;
		} else if (!strcmp(type, "RemoteIndexUpdated")) {
			/* Another device's index of a folder came in: a file of it may
			 * be newer there, and the folder's summary says so only once it
			 * counted this index (its remoteSequence) */
			fdev *fd;

			if (folder[0]) {
				fstate *fs = folder_state(folder);

				fs->riu++;
				fs->sums = 0;
				fs->exact = false;
				if (js_member(d, "device", &v) && js_str(v, dev, sizeof dev) && js_member(d, "sequence", &v) &&
				    (fd = fdev_of(fs, dev, true)) && js_int(v) > fd->heard)
					fd->heard = js_int(v);
			}
		} else if (!strcmp(type, "FolderCompletion")) {
			jsv nb, gb;

			char rs[16] = "";
			bool listed;

			/* Its list of the folder in: else Syncthing counts every file
			 * as needed by it (0%), yet nothing moves; and Bios/ while its
			 * files wait on another device's list (src/syncbios.h) moves
			 * nothing either */
			if (js_member(d, "remoteState", &v)) js_str(v, rs, sizeof rs);
			listed = (!rs[0] || !strcmp(rs, "valid")) && !(g.bios_waits && !strcmp(folder, SYNCBIOS_FOLDER));
			if (js_member(d, "device", &v) && js_str(v, dev, sizeof dev)) {
				fdev *fd = fdev_of(folder_state(folder), dev, true);

				/* its word on the folder: it shares it, or said it does not */
				if (fd) fd->word = rs[0] && strcmp(rs, "unknown");
				if (js_member(d, "needBytes", &nb) && js_member(d, "globalBytes", &gb))
					syncstat_remote(&g.st, folder, dev, js_int(nb), js_int(gb), listed, now_s());
			}
		} else if (!strcmp(type, "FolderSummary")) {
			jsv s, nb, gb;

			if (js_member(d, "summary", &s) && js_member(s, "needBytes", &nb) && js_member(s, "globalBytes", &gb))
				syncstat_local(&g.st, folder, js_int(nb), js_int(gb), now_s());
			if (js_member(d, "summary", &s)) {
				fstate *fs = folder_state(folder);
				char st[32] = "";
				jsv sv;

				summary_take(folder, s);
				/* the second since an index came in was begun after it; the
				 * first is asked for again (settle_pass) */
				if (++fs->sums >= 2) fs->exact = true;
				else if (!fs->exact) g.settle_dirty = true;
				/* The folder's whole state, sent after each of its changes:
				 * what the row says follows it, so a state change missed in
				 * the events (an event dropped by Syncthing's buffer, one sent
				 * before this asked) never leaves it saying Scanning */
				if (js_member(s, "state", &sv) && js_str(sv, st, sizeof st) && st[0]) {
					fs->scanning = !strcmp(st, "scanning") || !strcmp(st, "scan-waiting");
					fs->error = !strcmp(st, "error");
					fs->why[0] = '\0';
					if (fs->error && js_member(s, "error", &sv)) js_str(sv, fs->why, sizeof fs->why);
				}
			}
		} else if (!strcmp(type, "StateChanged")) {
			char to[32] = "";

			if (js_member(d, "to", &v)) js_str(v, to, sizeof to);
			syncstat_state(&g.st, folder, !strcmp(to, "syncing") || !strcmp(to, "sync-preparing"), now_s());
			{
				fstate *fs = folder_state(folder);

				fs->scanning = !strcmp(to, "scanning") || !strcmp(to, "scan-waiting");
				/* Its error, said on the Sync page in plain words; gone as
				 * the folder leaves the error state */
				fs->error = !strcmp(to, "error");
				fs->why[0] = '\0';
				if (fs->error && js_member(d, "error", &v)) js_str(v, fs->why, sizeof fs->why);
				if (fs->error) fprintf(stderr, "sync: %s: %s\n", folder, fs->why);
			}
		} else if (!strcmp(type, "ItemFinished")) {
			/* Another device's file arrived: read into this one's */
			if (!strcmp(folder, "zyperos-lists")) g.lists_dirty = true;
			if (!strcmp(folder, "zyperos-settings") || !strcmp(folder, "zyperos-private")) g.settings_dirty = true;
		} else if (!strcmp(type, "FolderErrors") && syncfolders_group_of(folder) != SG_COUNT) {
			/* A path Syncthing could not take: one this card has in
			 * another case is made one name (src/synccase.h) */
			jsv errs, eit = { 0 }, ee;

			if (js_member(d, "errors", &errs))
				while (js_next(errs, &eit, &ee) && g.ncq < CASE_Q) {
					char rel[1024];
					int k;

					/* The card says whether it is a clash of case, not the
					 * error's words */
					if (!js_member(ee, "path", &v) || !js_str(v, rel, sizeof rel)) continue;
					for (k = 0; k < g.ncq && (strcmp(g.cq[k].folder, folder) || strcmp(g.cq[k].rel, rel)); k++) { }
					if (k < g.ncq) continue;
					snprintf(g.cq[g.ncq].folder, sizeof g.cq[0].folder, "%s", folder);
					snprintf(g.cq[g.ncq].rel, sizeof g.cq[0].rel, "%s", rel);
					g.ncq++;
				}
		} else if (!strcmp(type, "PendingDevicesChanged") || !strcmp(type, "PendingFoldersChanged")) {
			g.pending_dirty = true;
		} else if (!strcmp(type, "ConfigSaved")) {
			g.devices_dirty = true;
		}
	}
	return any;
}

/* The events' own thread. A request with a long wait is out while
 * Syncthing runs, as Syncthing's own web page follows it: Syncthing answers
 * it as an event comes (or with none after EV_WAIT_S), so what a game's
 * start reads is what Syncthing said a moment ago, with no request of the
 * start's own and nothing asked a second apart while nothing happens. The
 * first request after a start, a stop for a game longer than the wait or a
 * failed one asks with no wait, to catch up at once. One that fails while
 * Syncthing runs is asked again a second later, as Sync's thread looks. */
static void *events_worker(void *arg)
{
	(void)arg;
	LOCK();
	while (!g.th_exit) {
		char path[300], *b;
		stapi api;
		unsigned gen;
		int st, wait_s;

		if (!can_ask() || !g.configured) {
			g.ev_live = false;
			pthread_cond_wait(&cv, &mu);
			continue;
		}
		api = g.api;
		gen = g.ev_gen;
		wait_s = g.ev_live ? EV_WAIT_S : 0;
		snprintf(path, sizeof path, "/rest/events?since=%lld&timeout=%d&events=DeviceConnected,DeviceDisconnected,"
		         "FolderCompletion,FolderSummary,StateChanged,ItemFinished,PendingDevicesChanged,"
		         "PendingFoldersChanged,ConfigSaved,FolderErrors,RemoteIndexUpdated", g.ev_since, wait_s);
		UNLOCK();
		b = stapi_wait(&api, path, (wait_s + 5) * 1000, &st);
		LOCK();
		/* Another Syncthing since: what this one said is not its */
		if (gen != g.ev_gen) {
			free(b);
			continue;
		}
		if (st != 200 || !b) {
			struct timespec ts;

			free(b);
			g.ev_live = false;
			if (!g.th_exit && can_ask()) {
				abs_after(&ts, POLL_MS);
				pthread_cond_timedwait(&cv, &mu, &ts);
			}
			continue;
		}
		if (events_take(b)) poke();
		g.ev_live = true;
		free(b);
	}
	UNLOCK();
	return NULL;
}

/* Another handheld asked to pair, and this one's Syncthing saw its device
 * ask too: its ID proved by TLS, its name its own */
static void pending_devices(void)
{
	char *b;
	jsv root, v;

	if (!g.in.on) return;
	if (!(b = get("/rest/cluster/pending/devices"))) return;
	root = js_root(b, strlen(b));
	{
		jsv it = { 0 }, k;

		while (g.in.on && js_next_member(root, &it, &k, &v)) {
			char id[SYNCD_ID];
			jsv n;

			if (!js_str(k, id, sizeof id) || !syncpair_same(id, g.in.id)) continue;
			g.in.seen = true;
			snprintf(g.in.id, sizeof g.in.id, "%s", id);
			if (js_member(v, "name", &n)) js_str(n, g.in.name, sizeof g.in.name);
		}
	}
	free(b);
}

/* `id` connected now, and sharing at least one of Sync's folders back:
 * Syncthing's own word, over TLS, that the other side's player said yes */
static bool peer_shares(const char *who)
{
	char *cfg, path[600], id[SYNCD_ID];
	jsv root, it = { 0 }, e, v;
	bool yes = false;
	int d;

	snprintf(id, sizeof id, "%s", who);
	devices_read();
	for (d = 0; d < g.ndev; d++)
		if (syncpair_same(g.dev[d].id, id)) break;
	if (d == g.ndev || !g.dev[d].connected || !(cfg = get("/rest/config/folders"))) return false;
	root = js_root(cfg, strlen(cfg));
	while (!yes && js_next(root, &it, &e)) {
		char fid[SYNCFOLDERS_ID], st[32] = "", *b;
		jsv r;

		if (!js_member(e, "id", &v) || !js_str(v, fid, sizeof fid) || syncfolders_group_of(fid) == SG_COUNT) continue;
		if (!rpath(path, sizeof path, "/rest/db/completion?folder=", fid, "&device=", id) || !(b = get(path)))
			continue;
		r = js_root(b, strlen(b));
		if (js_member(r, "remoteState", &v)) js_str(v, st, sizeof st);
		yes = !strcmp(st, "valid");
		free(b);
	}
	free(cfg);
	return yes;
}

/* What is found for Add a Phone or Computer: the devices Syncthing's local
 * discovery heard and the ones asking to connect, less this one, the ones
 * Syncthing has already and the handhelds with Sync on; kept in the order
 * first found */
static void found_read(void)
{
	char *disc = get("/rest/system/discovery"), *pend = get("/rest/cluster/pending/devices");
	syncd_found now[SYNCD_FOUND * 2];
	int n = 0, i, k;
	jsv root, it, key, v;

	if (!disc && !pend) return;
	/* Asking already: its name and where it asked from */
	if (pend) {
		root = js_root(pend, strlen(pend));
		memset(&it, 0, sizeof it);
		while (n < SYNCD_FOUND * 2 && js_next_member(root, &it, &key, &v)) {
			syncd_found *f = &now[n];
			char a[128] = "";
			jsv nm, av;

			memset(f, 0, sizeof *f);
			if (!js_str(key, f->id, sizeof f->id)) continue;
			if (js_member(v, "name", &nm)) js_str(nm, f->name, sizeof f->name);
			/* "192.168.1.23:22000", or a relay's or an IPv6 one, not
			 * shown */
			if (js_member(v, "address", &av) && js_str(av, a, sizeof a)) {
				char *colon = strrchr(a, ':');

				if (colon) *colon = '\0';
				if (plain_ipv4(a)) snprintf(f->addr, sizeof f->addr, "%.15s", a);
			}
			f->asks = true;
			n++;
		}
	}
	/* Heard on the Wi-Fi: its first IPv4 address, "tcp://192.168.1.23:22000" */
	if (disc) {
		root = js_root(disc, strlen(disc));
		memset(&it, 0, sizeof it);
		while (js_next_member(root, &it, &key, &v)) {
			char id[SYNCD_ID], a[128] = "";
			jsv addrs, ait = { 0 }, ae;

			if (!js_str(key, id, sizeof id)) continue;
			if (js_member(v, "addresses", &addrs))
				while (js_next(addrs, &ait, &ae)) {
					char s[128], *h, *colon;

					if (!js_str(ae, s, sizeof s) || (strncmp(s, "tcp://", 6) && strncmp(s, "quic://", 7))) continue;
					h = strstr(s, "://") + 3;
					if (*h == '[') continue;
					if ((colon = strrchr(h, ':'))) *colon = '\0';
					snprintf(a, sizeof a, "%s", h);
					break;
				}
			for (k = 0; k < n && !syncpair_same(now[k].id, id); k++) { }
			if (k == n) {
				if (n >= SYNCD_FOUND * 2) continue;
				memset(&now[n], 0, sizeof now[n]);
				snprintf(now[n].id, sizeof now[n].id, "%s", id);
				n++;
			}
			/* A plain IPv4 address, or none */
			if (!now[k].addr[0] && plain_ipv4(a)) snprintf(now[k].addr, sizeof now[k].addr, "%.15s", a);
		}
	}
	free(disc);
	free(pend);
	/* Not this one, not one Syncthing has, not a handheld */
	for (i = k = 0; i < n; i++) {
		bool skip = !syncpair_id_norm(now[i].id, (char[SYNCPAIR_ID_LEN + 1]){ 0 }, SYNCPAIR_ID_LEN + 1) ||
		            syncpair_same(now[i].id, g.my_id) || configured_has(now[i].id) ||
		            (g.in.on && syncpair_same(g.in.id, now[i].id));
		int h;

		for (h = 0; h < g.nnear && !skip; h++) skip = syncpair_same(g.near[h].id, now[i].id);
		if (skip) continue;
		syncpair_short(now[i].id, now[i].short_id, sizeof now[i].short_id);
		now[k++] = now[i];
	}
	n = k;
	/* The ones found before, where they were; the new ones after them */
	{
		syncd_found keep[SYNCD_FOUND];
		int nk = 0;

		for (i = 0; i < g.nfound; i++)
			for (k = 0; k < n; k++)
				if (now[k].id[0] && syncpair_same(now[k].id, g.found[i].id)) {
					keep[nk++] = now[k];
					now[k].id[0] = '\0';
					break;
				}
		for (k = 0; k < n && nk < SYNCD_FOUND; k++)
			if (now[k].id[0]) keep[nk++] = now[k];
		memcpy(g.found, keep, sizeof keep[0] * (size_t)nk);
		g.nfound = nk;
	}
}

/* `rel`, a game's file in a folder at `root`, as the card spells it: the
 * name Syncthing's index has it by when another handheld named the game in
 * another case (src/synccase.h). Card work, without `mu`. */
static void card_rel(const char *root, char *rel, size_t n)
{
	char p[1600], real[1600];
	size_t l = strlen(root);

	if (snprintf(p, sizeof p, "%s/%s", root, rel) >= (int)sizeof p || !atomic_card_path(p, real, sizeof real) ||
	    strncmp(real, root, l) || real[l] != '/')
		return;
	snprintf(rel, n, "%s", real + l + 1);
}

/* The file's local and global versions in a folder: needed when the
 * global one is newer, not a delete, and a device this one reaches has it;
 * that version's text (`ver`) and the device's ID (`dev`) when needed */
static bool file_needed(const char *folder_id, const char *rel, char *from, size_t fn, char *ver, size_t vn,
                        char *dev, size_t dn)
{
	char path[1200], *b;
	jsv root, gl, lo, av, v1, v2, it = { 0 }, e;
	bool need = false;

	if (!rpath(path, sizeof path, "/rest/db/file?folder=", folder_id, "&file=", rel) || !(b = get(path))) return false;
	root = js_root(b, strlen(b));
	if (js_member(root, "global", &gl) && js_member(root, "local", &lo) && js_member(gl, "sequence", &v1) &&
	    js_member(lo, "sequence", &v2)) {
		jsv del, gv, lv;
		char gs[256] = "", ls[256] = "";

		/* The version vectors differ, and the global one is no delete */
		if (js_member(gl, "version", &gv)) snprintf(gs, sizeof gs, "%.*s", (int)(gv.e - gv.b), gv.b);
		if (js_member(lo, "version", &lv)) snprintf(ls, sizeof ls, "%.*s", (int)(lv.e - lv.b), lv.b);
		need = strcmp(gs, ls) && !(js_member(gl, "deleted", &del) && js_is_true(del));
		if (need && ver && vn) snprintf(ver, vn, "%s", gs);
	}
	if (need) {
		need = false;
		if (js_member(root, "availability", &av))
			while (js_next(av, &it, &e)) {
				char id[SYNCD_ID];
				jsv iv;
				int d;

				if (!js_member(e, "id", &iv) || !js_str(iv, id, sizeof id)) continue;
				for (d = 0; d < g.ndev; d++)
					if (syncpair_same(g.dev[d].id, id) && g.dev[d].connected) {
						need = true;
						if (from && fn) snprintf(from, fn, "%s", g.dev[d].name);
						if (dev && dn) snprintf(dev, dn, "%s", g.dev[d].id);
					}
			}
	}
	free(b);
	return need;
}

/* A version vector as Syncthing's REST answers it: an array of counters,
 * each {"id": ..., "value": n} (or "ID:n"), or an object holding them as
 * "counters". Its counters, at most `max`. */
typedef struct {
	char id[24];
	unsigned long long v;
} vcount;

static int vec_read(const char *text, vcount *out, int max)
{
	jsv root = js_root(text, strlen(text)), arr = root, it = { 0 }, e;
	int n = 0;

	js_member(root, "counters", &arr);
	while (n < max && js_next(arr, &it, &e)) {
		jsv iv, vv;
		char word[64], *colon;

		memset(&out[n], 0, sizeof out[n]);
		if (js_member(e, "id", &iv) && js_member(e, "value", &vv)) {
			int k = 0;
			const char *c;

			/* the ID as it is written, a number or a string */
			for (c = iv.b; c < iv.e && k < (int)sizeof out[n].id - 1; c++)
				if (*c != '"') out[n].id[k++] = *c;
			out[n].v = strtoull(vv.b, NULL, 10);
			n++;
		} else if (js_str(e, word, sizeof word) && (colon = strrchr(word, ':'))) {
			/* the ID cut to its field, as the one above is (memset
			 * left its end) */
			size_t l;

			*colon = '\0';
			l = strnlen(word, sizeof out[n].id - 1);
			memcpy(out[n].id, word, l);
			out[n].v = strtoull(colon + 1, NULL, 10);
			n++;
		}
	}
	return n;
}

/* `a` has every change `b` has: each of b's counters at least as far in a */
static bool vec_covers(const vcount *a, int na, const vcount *b, int nb)
{
	int i, k;

	for (i = 0; i < nb; i++) {
		for (k = 0; k < na && strcmp(a[k].id, b[i].id); k++) {}
		if (k == na || a[k].v < b[i].v) return false;
	}
	return true;
}

/* The file's local version's text, "" when Syncthing has none */
static void file_local(const char *folder_id, const char *rel, char *out, size_t n)
{
	char path[1200], *b;
	jsv root, lo, v;

	out[0] = '\0';
	if (!rpath(path, sizeof path, "/rest/db/file?folder=", folder_id, "&file=", rel) || !(b = get(path))) return;
	root = js_root(b, strlen(b));
	if (js_member(root, "local", &lo) && js_member(lo, "version", &v))
		snprintf(out, n, "%.*s", (int)(v.e - v.b), v.b);
	free(b);
}

/* The newer copy a start waited for, and the file here now: two changes
 * made apart (neither version has all of the other's), so Syncthing keeps
 * one under the game's name and the other as a conflict copy, which a
 * device makes and sends on (2026-12-18: an R36S whose own save had
 * changed since kept its own, and the Pixel 2's came 20 s later as the
 * conflict copy). True while that copy is still to come: the device that
 * had the newer one connected, and no conflict copy of the file on the
 * card yet. Under `mu`, let go of for the request and the card. */
static bool conflict_coming(void)
{
	char fid[SYNCFOLDERS_ID], rel[1100], want[512], here[512], dir[900], file[600];
	vcount w[16], l[16];
	syncconfl_file c[1];
	int nw, nl, d, found;
	bool connected = false;

	if (!g.fetch.want) return false;
	for (d = 0; d < g.ndev && !connected; d++)
		connected = syncpair_same(g.dev[d].id, g.fetch.want_dev) && g.dev[d].connected;
	if (!connected) return false;
	snprintf(fid, sizeof fid, "%s", g.fetch.want_fid);
	snprintf(rel, sizeof rel, "%s", g.fetch.want_rel);
	snprintf(want, sizeof want, "%s", g.fetch.want_ver);
	snprintf(dir, sizeof dir, "%s", g.fetch.want_dir);
	snprintf(file, sizeof file, "%s", g.fetch.want_file);
	file_local(fid, rel, here, sizeof here);
	nw = vec_read(want, w, 16);
	nl = vec_read(here, l, 16);
	/* The one waited for is here, or what is here came after it, or
	 * nothing here to compare: nothing more on its way */
	if (!nw || !nl || vec_covers(l, nl, w, nw) || vec_covers(w, nw, l, nl)) return false;
	UNLOCK();
	found = syncconfl_find(dir, file, c, 1);
	LOCK();
	return found == 0;
}

/* Who last changed a file, as Syncthing's database says (its first seven) */
static void modified_by(const char *folder_id, const char *rel, char *out, size_t n)
{
	char path[1200], *b;
	jsv root, gl, v;

	if (!rpath(path, sizeof path, "/rest/db/file?folder=", folder_id, "&file=", rel) || !(b = get(path))) return;
	root = js_root(b, strlen(b));
	if (js_member(root, "global", &gl) && js_member(gl, "modifiedBy", &v)) js_str(v, out, n);
	free(b);
}

/* A game's folders and names: its save in its system's folder, its auto
 * state and picture in the states', and where each folder keeps its older
 * copies (the root .stversions of its Syncthing folder: Syncthing neither
 * syncs nor keeps them past 30 days elsewhere) */
static void confl_dirs(const char *folder, const char *stem, const char *state_base, char *sdir, size_t sdn,
                       char *sfile, size_t sfn, char *tdir, size_t tdn, char *tfile, size_t tfn)
{
	snprintf(sdir, sdn, "%s/Saves/%s", P_CARD, folder);
	snprintf(sfile, sfn, "%.500s.srm", stem);
	snprintf(tdir, tdn, "%s/.zyperos/%s", P_SHARED, folder);
	snprintf(tfile, tfn, "%.500s.auto.state", state_base ? state_base : "");
}

/* A game's start: a newer save or state on its way */
static void fetch_read(void)
{
	char folder[256], stem[512], base[512], slug[64], id[SYNCFOLDERS_ID], rel[1100], from[SYNCD_NAME] = "";
	char wfid[SYNCFOLDERS_ID] = "", wrel[1100] = "", wver[512] = "", wdev[SYNCD_ID] = "";
	char sdir_c[900], sfile_c[600], tdir_c[900], tfile_c[600];
	unsigned mask = g.mask;
	bool need = false, asking, bios_need = false, want_state = false, conflict = false;
	int i;

	snprintf(folder, sizeof folder, "%s", g.fetch.folder);
	snprintf(stem, sizeof stem, "%s", g.fetch.stem);
	snprintf(base, sizeof base, "%s", g.fetch.base);
	devices_read();
	if ((mask & (1u << SG_SAVES)) && syncfolders_slug(folder, slug, sizeof slug)) {
		char sdir[900];

		snprintf(id, sizeof id, "zyperos-saves-%s", slug);
		snprintf(rel, sizeof rel, "%s.srm", stem);
		/* by the name the card has it (another case: src/synccase.h) */
		snprintf(sdir, sizeof sdir, "%s/Saves/%s", P_CARD, folder);
		UNLOCK();
		card_rel(sdir, rel, sizeof rel);
		LOCK();
		if (file_needed(id, rel, from, sizeof from, wver, sizeof wver, wdev, sizeof wdev)) {
			need = true;
			snprintf(wfid, sizeof wfid, "%s", id);
			snprintf(wrel, sizeof wrel, "%s", rel);
		}
	}
	if (!need && (mask & (1u << SG_STATES)) && base[0]) {
		char tdir[700];

		snprintf(rel, sizeof rel, "%s/%s.auto.state", folder, base);
		snprintf(tdir, sizeof tdir, "%s/.zyperos", P_SHARED);
		UNLOCK();
		card_rel(tdir, rel, sizeof rel);
		LOCK();
		if (file_needed("zyperos-states", rel, from, sizeof from, wver, sizeof wver, wdev, sizeof wdev)) {
			need = want_state = true;
			snprintf(wfid, sizeof wfid, "zyperos-states");
			snprintf(wrel, sizeof wrel, "%s", rel);
		}
	}
	/* The system's BIOS files on their way (a DS state made with dumps
	 * loads only with them): only while the folder still needs a file */
	if (!need && (mask & (1u << SG_BIOS)) && g.fetch.bios[0] && folder_state(SYNCBIOS_FOLDER)->need > 0) {
		char bios[512], *s, *save = NULL;

		snprintf(bios, sizeof bios, "%s", g.fetch.bios);
		for (s = strtok_r(bios, ",", &save); s && !need; s = strtok_r(NULL, ",", &save))
			if (file_needed(SYNCBIOS_FOLDER, s, from, sizeof from, NULL, 0, NULL, 0)) need = bios_need = true;
	}
	/* A device connected whose index of the game's folders has not come yet
	 * (it just connected; Syncthing has not had its word on the folders):
	 * its newer save could be there, so the start waits for that word. Only
	 * a device the folders are shared with: Syncthing says "unknown" of a
	 * folder it does not share with a device (a computer picked and not
	 * confirmed yet), for good, and that one has no copy to wait for. */
	asking = false;
	for (i = 0; !need && i < g.ndev && !asking; i++) {
		char did[SYNCD_ID], name[SYNCD_NAME], path[600], *b;
		int k;

		if (!g.dev[i].connected || !peer_is(g.dev[i].id)) continue;
		snprintf(did, sizeof did, "%s", g.dev[i].id);
		snprintf(name, sizeof name, "%s", g.dev[i].name);
		for (k = 0; k < 2 && !asking; k++) {
			char st[32] = "";
			jsv r, v;

			if (k == 0 && (!(mask & (1u << SG_STATES)) || !base[0])) continue;
			if (k == 1 && (!(mask & (1u << SG_SAVES)) || !syncfolders_slug(folder, slug, sizeof slug))) continue;
			if (k == 1) snprintf(id, sizeof id, "zyperos-saves-%s", slug);
			if (!rpath(path, sizeof path, "/rest/db/completion?folder=", k ? id : "zyperos-states", "&device=", did) ||
			    !(b = get(path)))
				continue;
			r = js_root(b, strlen(b));
			if (js_member(r, "remoteState", &v)) js_str(v, st, sizeof st);
			free(b);
			if (!strcmp(st, "unknown")) {
				asking = true;
				snprintf(from, sizeof from, "%s", name);
			}
		}
	}
	/* The newer copy waited for turned out a change made apart from this
	 * one's own: its conflict copy is on its way (conflict_coming) */
	if (!need && !asking && conflict_coming()) {
		need = conflict = true;
		snprintf(from, sizeof from, "%s", g.fetch.want_name);
	}
	/* Still the same start's question */
	if (!g.fetch.on || strcmp(folder, g.fetch.folder) || strcmp(stem, g.fetch.stem)) return;
	if (wfid[0] && wver[0] && wdev[0]) {
		/* the copy waited for, kept for the time it is no longer needed */
		confl_dirs(folder, stem, base, sdir_c, sizeof sdir_c, sfile_c, sizeof sfile_c, tdir_c, sizeof tdir_c, tfile_c,
		           sizeof tfile_c);
		g.fetch.want = true;
		snprintf(g.fetch.want_fid, sizeof g.fetch.want_fid, "%s", wfid);
		snprintf(g.fetch.want_rel, sizeof g.fetch.want_rel, "%s", wrel);
		snprintf(g.fetch.want_ver, sizeof g.fetch.want_ver, "%s", wver);
		snprintf(g.fetch.want_dev, sizeof g.fetch.want_dev, "%s", wdev);
		snprintf(g.fetch.want_name, sizeof g.fetch.want_name, "%s", from);
		snprintf(g.fetch.want_dir, sizeof g.fetch.want_dir, "%s", want_state ? tdir_c : sdir_c);
		snprintf(g.fetch.want_file, sizeof g.fetch.want_file, "%s", want_state ? tfile_c : sfile_c);
	} else if (!need) {
		g.fetch.want = false;
	}
	if (conflict && !g.fetch.conflict_said) {
		fprintf(stderr, "sync: %s's newer copy from %s and this one's own were made apart: waiting for its "
		        "conflict copy\n", stem, from);
		g.fetch.conflict_said = true;
	}
	g.fetch.need = need || asking;
	g.fetch.asking = asking && !need;
	g.fetch.bios_need = bios_need;
	snprintf(g.fetch.from, sizeof g.fetch.from, "%s", from);
	g.fetch.known = true;
	g.fetch.next = plat_now_ms() + FETCH_MS;
}

/* Add `id` as a device of Syncthing's, at `addr` too where known */
static bool device_add(const char *id, const char *name, const char *addr, bool introducer)
{
	char path[256], body[1200], esc[SYNCD_NAME * 6 + 8], where[96] = "", aj[64];
	char idj[SYNCD_ID * 2];

	if (!syncpair_id_norm(id, (char[SYNCPAIR_ID_LEN + 1]){ 0 }, SYNCPAIR_ID_LEN + 1) ||
	    !syncfolders_json_str(id, idj, sizeof idj) || !rpath(path, sizeof path, "/rest/config/devices/", id, NULL, NULL))
		return false;
	if (!syncfolders_json_str(name ? name : "", esc, sizeof esc)) esc[0] = '\0';
	/* Where it was heard: a plain IPv4 address only (it came from the
	 * network), escaped as every word of the body is */
	if (plain_ipv4(addr) && syncfolders_json_str(addr, aj, sizeof aj))
		snprintf(where, sizeof where, ",\"tcp://%s:22000\"", aj);
	/* A computer or a server is the handhelds' introducer (Syncthing's):
	 * every other handheld it syncs ZyperOS's folders with is added here
	 * too, and taken out here when it is taken out there */
	snprintf(body, sizeof body, "{\"deviceID\":\"%s\",\"name\":\"%s\",\"addresses\":[\"dynamic\"%s],"
	         "\"introducer\":%s}", idj, esc, where, introducer ? "true" : "false");
	return rdo("PUT", path, body);
}

/* Sync Now (syncd_sync_now), on Sync's thread. Every paired device that is
 * not connected dialled at once: Syncthing dials a device the moment it goes
 * from paused to not paused (lib/connections/service.go,
 * checkAndSignalConnectLoopOnUpdatedDevices), and has no other request that
 * does, so each is paused and resumed (POST /rest/system/pause and resume,
 * as Syncthing's own page does them); one left paused is resumed at the
 * next read of the devices (devices_read). Dialled first, as a dial takes a
 * while: then every folder of Sync's looked at for changes (POST
 * /rest/db/scan, answered once Syncthing looked), Bios/ by its own look
 * first (bios_pass: its ignore lines before Syncthing reads it, as at a
 * game's end). Then the devices read and checked again. False when
 * Syncthing did not take one. Under `mu`, let go of for each request. */
static bool now_run(void)
{
	static char fid[SYNCFOLDERS_MAX][SYNCFOLDERS_ID], away[SYNCD_DEVICES][SYNCD_ID];
	char path[256];
	int nf = 0, na = 0, i;
	bool ok = true;

	for (i = 0; i < g.ndev; i++)
		if (g.dev[i].paired && !g.dev[i].connected) snprintf(away[na++], SYNCD_ID, "%s", g.dev[i].id);
	for (i = 0; i < g.nfp; i++) {
		if (!strcmp(g.fp[i].id, SYNCBIOS_FOLDER)) {
			g.bios_dirty = true;
			continue;
		}
		snprintf(fid[nf++], SYNCFOLDERS_ID, "%s", g.fp[i].id);
	}
	for (i = 0; i < na; i++) {
		bool paused = rpath(path, sizeof path, "/rest/system/pause?device=", away[i], NULL, NULL) &&
		              rdo("POST", path, NULL);

		ok &= paused && rpath(path, sizeof path, "/rest/system/resume?device=", away[i], NULL, NULL) &&
		      rdo("POST", path, NULL);
	}
	for (i = 0; i < nf; i++)
		ok &= rpath(path, sizeof path, "/rest/db/scan?folder=", fid[i], NULL, NULL) && rdo("POST", path, NULL);
	g.devices_dirty = g.status_dirty = true;
	return ok;
}

/* The jobs left since the last pass, in order; then the folders they
 * change, once for all of them. Their numbers are done only then. */
static void jobs_run(void)
{
	job q[JOBS];
	bool ok[JOBS], folders = false;
	int nq = g.nq, i;

	if (!nq) return;
	memcpy(q, g.q, sizeof q[0] * (size_t)nq);
	g.nq = 0;
	for (i = 0; i < nq; i++) {
		char path[256];

		switch (q[i].kind) {
		case JOB_ADD:
			ok[i] = device_add(q[i].id, q[i].name, q[i].addr, q[i].introducer);
			folders = true;
			break;
		case JOB_REMOVE:
			ok[i] = rpath(path, sizeof path, "/rest/config/devices/", q[i].id, NULL, NULL) &&
			        rdo("DELETE", path, NULL);
			folders = true;
			break;
		case JOB_UNPEND:
			ok[i] = rpath(path, sizeof path, "/rest/cluster/pending/devices?device=", q[i].id, NULL, NULL) &&
			        rdo("DELETE", path, NULL);
			break;
		case JOB_SCAN:
			/* Syncthing answers once it has looked; a long look outlasts
			 * the request, and the folder's state says it still scans */
			ok[i] = rpath(path, sizeof path, "/rest/db/scan?folder=", q[i].id, NULL, NULL) && rdo("POST", path, NULL);
			break;
		case JOB_NOW:
			ok[i] = now_run();
			break;
		}
	}
	/* A device added or taken out: who the folders are shared with */
	if (folders) {
		bool fok = folders_apply();

		g.folders_dirty = !fok && !can_ask();
		for (i = 0; i < nq; i++)
			if (q[i].kind == JOB_ADD || q[i].kind == JOB_REMOVE) ok[i] = ok[i] && fok;
		devices_read();
		g.devices_dirty = false;
	}
	for (i = 0; i < nq; i++) {
		g.result[q[i].n % RESULTS] = ok[i] ? SYNCD_JOB_DONE : SYNCD_JOB_FAILED;
		if (!ok[i] && q[i].kind != JOB_SCAN)
			fprintf(stderr, "sync: Syncthing did not take a change (%d)\n", (int)q[i].kind);
		/* A pairing whose device Syncthing did not take is no pairing */
		if (!ok[i] && q[i].n == g.pair.add && g.pair.state != SYNCD_PAIR_NONE && g.pair.state != SYNCD_PAIR_DONE)
			g.pair.state = SYNCD_PAIR_REFUSED;
		if (q[i].n > g.done_job || g.done_job - q[i].n > (1u << 30)) g.done_job = q[i].n;
	}
}

/* The jobs that cannot run: Syncthing off, gone, or waiting on the network,
 * the battery or the heat. A scan waits for it; the rest fail, so a screen
 * waiting on one says so. */
static void jobs_fail(void)
{
	int i, k = 0;

	for (i = 0; i < g.nq; i++) {
		if (g.q[i].kind == JOB_SCAN) { g.q[k++] = g.q[i]; continue; }
		g.result[g.q[i].n % RESULTS] = SYNCD_JOB_FAILED;
		if (g.q[i].n > g.done_job || g.done_job - g.q[i].n > (1u << 30)) g.done_job = g.q[i].n;
		if (g.q[i].n == g.pair.add && g.pair.state != SYNCD_PAIR_NONE && g.pair.state != SYNCD_PAIR_DONE)
			g.pair.state = SYNCD_PAIR_REFUSED;
	}
	g.nq = k;
}


/* ---- the names renamed to another device's case, kept (src/synccase.h) ---- */

static void kept_path(char *out, size_t n) { path_of(out, n, P_USERDATA, "sync/case-names.txt"); }

/* The list as the card has it: "<folder's root>\t<path in it>" a line.
 * Without `mu` (card work); `mu` held only to copy. */
static void kept_load(void)
{
	char p[700], *b, *s, *save = NULL;
	size_t n = 0;

	kept_path(p, sizeof p);
	if (!(b = syncfile_read(p, 1 << 20, &n))) return;
	LOCK();
	g.nkept = 0;
	for (s = strtok_r(b, "\n", &save); s && g.nkept < CASE_KEPT; s = strtok_r(NULL, "\n", &save)) {
		char *tab = strchr(s, '\t');

		if (!tab) continue;
		*tab = '\0';
		snprintf(g.kept[g.nkept].root, sizeof g.kept[0].root, "%s", s);
		snprintf(g.kept[g.nkept].rel, sizeof g.kept[0].rel, "%s", tab + 1);
		g.nkept++;
	}
	UNLOCK();
	free(b);
}

/* One more name kept, the list written whole. Under `mu`, let go of for
 * the card. */
static void kept_add(const char *root, const char *rel)
{
	char p[700], line[SYNCFOLDERS_PATH + CASE_NAME + 2], *text;
	size_t len = 0;
	int i;

	for (i = 0; i < g.nkept; i++)
		if (!strcmp(g.kept[i].root, root) && !strcasecmp(g.kept[i].rel, rel)) break;
	if (i == g.nkept && g.nkept < CASE_KEPT) g.nkept++;
	else if (i == g.nkept) i = 0;
	snprintf(g.kept[i].root, sizeof g.kept[0].root, "%s", root);
	snprintf(g.kept[i].rel, sizeof g.kept[0].rel, "%s", rel);
	if (!(text = malloc((size_t)g.nkept * sizeof line + 1))) return;
	text[0] = '\0';
	for (i = 0; i < g.nkept; i++) {
		int w = snprintf(line, sizeof line, "%s\t%s\n", g.kept[i].root, g.kept[i].rel);

		if (w > 0 && (size_t)w < sizeof line) {
			memcpy(text + len, line, (size_t)w);
			len += (size_t)w;
		}
	}
	UNLOCK();
	kept_path(p, sizeof p);
	syncfile_mkdirs(g.home);
	if (syncfile_write_if_changed(p, text, len) < 0) fprintf(stderr, "sync: could not write %s\n", p);
	free(text);
	LOCK();
}

/* Each kept name as Sync shares it again, where a write under the game's
 * own spelling renamed it (Linux's exfat names a file replaced by a rename
 * as the name it last looked the file up by, the game's own: measured on a
 * loop-mounted exFAT, 2026-12-12). Run as a game ends and as Syncthing
 * starts, before it looks at the folders, so it never sees the other
 * spelling. Under `mu` (Syncthing stopped or not started: nothing waits). */
static void names_keep(void)
{
	int n = g.nkept, i;

	for (i = 0; i < n; i++) {
		char local[CASE_NAME], remote[CASE_NAME];

		if (!synccase_clash(g.kept[i].root, g.kept[i].rel, local, sizeof local, remote, sizeof remote)) continue;
		if (synccase_rename(g.kept[i].root, local, remote))
			fprintf(stderr, "sync: \"%s\" written as \"%s\": the shared name kept\n", remote, local);
	}
}

/* ---- one name for files that differ only in case (src/synccase.h) -------- */

/* A path's global time in a folder, as Syncthing's index has it; false when
 * it has none, or it is deleted */
static bool global_time(const char *folder, const char *rel, long long *t)
{
	char path[1400], when[48] = "", *b;
	jsv r, gl, v;
	bool ok = false;

	if (!rpath(path, sizeof path, "/rest/db/file?folder=", folder, "&file=", rel) || !(b = get(path))) return false;
	r = js_root(b, strlen(b));
	if (js_member(r, "global", &gl) && !(js_member(gl, "deleted", &v) && js_is_true(v)) &&
	    js_member(gl, "modified", &v) && js_str(v, when, sizeof when) && (*t = iso_time(when)) > 0)
		ok = true;
	free(b);
	return ok;
}

/* The paths Syncthing could not take for their case: each that this card
 * has in another case made one name, the one every device keeps. Under `mu`,
 * let go of for the requests and the card's work. */
static void case_pass(void)
{
	struct { char folder[SYNCFOLDERS_ID], rel[1024]; } q[CASE_Q];
	int nq = g.ncq, i, k;

	memcpy(q, g.cq, sizeof q[0] * (size_t)nq);
	g.ncq = 0;
	for (i = 0; i < nq; i++) {
		char root[SYNCFOLDERS_PATH] = "", local[CASE_NAME], remote[CASE_NAME], path[256];
		long long lt = 0, rt = 0;
		bool clash, done;

		for (k = 0; k < g.nfp; k++)
			if (!strcmp(g.fp[k].id, q[i].folder)) snprintf(root, sizeof root, "%s", g.fp[k].path);
		if (!root[0]) continue;
		UNLOCK();
		clash = synccase_clash(root, q[i].rel, local, sizeof local, remote, sizeof remote);
		LOCK();
		if (!clash || !global_time(q[i].folder, local, &lt) || !global_time(q[i].folder, remote, &rt)) continue;
		if (!synccase_keep_remote(lt, rt, local, remote)) {
			fprintf(stderr, "sync: %s: \"%s\" stays; the other device takes this name for \"%s\"\n", q[i].folder,
			        local, remote);
			continue;
		}
		UNLOCK();
		done = synccase_rename(root, local, remote);
		LOCK();
		fprintf(stderr, "sync: %s: \"%s\" %s \"%s\", the name the other device has\n", q[i].folder, local,
		        done ? "renamed" : "could not be renamed", remote);
		/* and kept so as the game writes its files again */
		if (done) kept_add(root, remote);
		if (done && rpath(path, sizeof path, "/rest/db/scan?folder=", q[i].folder, NULL, NULL)) rdo("POST", path, NULL);
	}
}

/* ---- What Syncs' BIOS group (src/syncbios.h) ------------------------------ */

/* A Bios/ name into one of a list's slots (SYNCBIOS_REL): false, and the
 * slot not taken, for a name that does not fit. None is longer:
 * syncbios_list keeps each under SYNCBIOS_REL, as a slot is */
static bool bios_slot(char *slot, const char *rel)
{
	int w = snprintf(slot, SYNCBIOS_REL, "%s", rel);

	return w >= 0 && w < SYNCBIOS_REL;
}

/* Bios/'s `rel` under `root`, its path on the card: false for one too
 * long for `out`, which is then no path to use */
static bool bios_path(char *out, size_t n, const char *root, const char *rel)
{
	int w = snprintf(out, n, "%s/%s", root, rel);

	return w >= 0 && (size_t)w < n;
}

static void bios_root(char *out, size_t n) { path_of(out, n, P_CARD, "Bios"); }

/* Bios/'s ignore lines from what is there: the held files still there
 * (every file, `hold_all`, as the folder first goes to Syncthing; else the
 * ones in `was`, or with `nwas` -1 the ones the lines held) and the ones of
 * a wrong size. Card work only, no request, no `mu` needed (g.fw never
 * changes after it is set). How many it keeps from Syncthing. */
static int bios_prepare(bool hold_all, char (*was)[SYNCBIOS_REL], int nwas)
{
	static syncbios_file files[SYNCBIOS_MAX];
	static char held[SYNCBIOS_MAX][SYNCBIOS_REL], keep[SYNCBIOS_MAX][SYNCBIOS_REL], bad[SYNCBIOS_MAX][SYNCBIOS_REL];
	static pthread_mutex_t one = PTHREAD_MUTEX_INITIALIZER;
	char root[600], ign[700], *old, *text;
	size_t on = 0, tn;
	int n, nh = 0, nk = 0, nb = 0, i, k;

	bios_root(root, sizeof root);
	if (!syncfile_mkdirs(root)) return 0;
	pthread_mutex_lock(&one);
	n = syncbios_list(root, files, SYNCBIOS_MAX);
	snprintf(ign, sizeof ign, "%s/.stignore", root);
	old = syncfile_read(ign, 1 << 20, &on);
	if (!hold_all && nwas >= 0)
		for (nh = 0; nh < nwas && nh < SYNCBIOS_MAX; nh++) snprintf(held[nh], SYNCBIOS_REL, "%s", was[nh]);
	else if (!hold_all && old)
		nh = syncbios_held(old, held, SYNCBIOS_MAX);
	for (i = 0; i < n; i++) {
		if (files[i].conflict) continue;
		for (k = 0; !hold_all && k < nh && strcmp(held[k], files[i].rel); k++) { }
		if ((hold_all || k < nh) && bios_slot(keep[nk], files[i].rel)) nk++;
		if (syncbios_judge(g.fw, g.nfw, files[i].rel, files[i].size) == SBJ_BAD && bios_slot(bad[nb], files[i].rel))
			nb++;
	}
	if ((text = malloc(64 + (size_t)(nk + nb) * (SYNCBIOS_REL * 2 + 2) + 256))) {
		tn = syncbios_ignores(text, 64 + (size_t)(nk + nb) * (SYNCBIOS_REL * 2 + 2) + 256, keep, nk, bad, nb);
		if (syncfile_write_if_changed(ign, text, tn) > 0)
			fprintf(stderr, "sync: Bios: %d held, %d of a wrong size, not sent\n", nk, nb);
		free(text);
	}
	free(old);
	pthread_mutex_unlock(&one);
	return nk + nb;
}

/* A file's global copy in the folder, from /rest/db/browse's tree: its size
 * and time, false when it is not there */
static bool browse_find(jsv tree, const char *rel, long long *size, long long *mtime)
{
	const char *slash = strchr(rel, '/');
	size_t l = slash ? (size_t)(slash - rel) : strlen(rel);
	jsv it = { 0 }, e, v;

	while (js_next(tree, &it, &e)) {
		char name[SYNCBIOS_REL], ty[48] = "", when[48] = "";

		if (!js_member(e, "name", &v) || !js_str(v, name, sizeof name)) continue;
		if (strlen(name) != l || strncmp(name, rel, l)) continue;
		if (slash) {
			jsv kids;

			if (js_member(e, "children", &kids)) return browse_find(kids, slash + 1, size, mtime);
			return false;
		}
		if (js_member(e, "type", &v)) js_str(v, ty, sizeof ty);
		if (strstr(ty, "DIRECTORY")) return false;
		*size = js_member(e, "size", &v) ? js_int(v) : -1;
		if (js_member(e, "modTime", &v)) js_str(v, when, sizeof when);
		*mtime = iso_time(when);
		return true;
	}
	return false;
}

/* Another device's list of the folder is in: one connected device that
 * shares it has given its list, and none that shares it is still to */
static bool bios_lists_in(void)
{
	char ids[SYNCD_DEVICES][SYNCD_ID];
	int nd = 0, i, d, valid = 0, unknown = 0;

	for (d = 0; d < g.ndev; d++)
		if (g.dev[d].connected) snprintf(ids[nd++], SYNCD_ID, "%s", g.dev[d].id);
	for (i = 0; i < nd; i++) {
		char path[256], st[32] = "", *b;
		jsv r, v;

		if (!rpath(path, sizeof path, "/rest/db/completion?folder=" SYNCBIOS_FOLDER "&device=", ids[i], NULL, NULL) ||
		    !(b = get(path)))
			return false;
		r = js_root(b, strlen(b));
		if (js_member(r, "remoteState", &v)) js_str(v, st, sizeof st);
		free(b);
		if (!strcmp(st, "valid")) valid++;
		else if (!strcmp(st, "unknown")) unknown++;
	}
	return valid > 0 && !unknown;
}

/* One look at Bios/ on Sync's thread: conflict copies put away, the held
 * files and the ones of a wrong size decided once another device's list
 * is in, the ignore lines written, and a scan asked when anything changed.
 * Under `mu`, let go of for the requests and the card's work. */
static void bios_pass(void)
{
	static syncbios_file files[SYNCBIOS_MAX];
	static char held[SYNCBIOS_MAX][SYNCBIOS_REL];
	char root[600], ign[700], p[SYNCBIOS_REL + 700], q[SYNCBIOS_REL + 700], name[SYNCBIOS_REL];
	char *old, *tree_b = NULL;
	unsigned long long seen = 1469598103934665603ull;
	bool moved = false, waits = false, in, p_ok;
	size_t on = 0;
	int n, nh = 0, i, k, left;
	jsv tree = { 0 };

	g.bios_dirty = false;
	if (!(g.mask & (1u << SG_BIOS)) || !g.bios_folder) return;
	bios_root(root, sizeof root);
	UNLOCK();
	/* A conflict copy: the older copies, or the name when it is good and
	 * the file under the name is not */
	n = syncbios_list(root, files, SYNCBIOS_MAX);
	for (i = 0; i < n; i++) {
		struct stat st;
		bool there;
		syncbios_judged cj, nj = SBJ_ANY;

		if (!files[i].conflict || !syncbios_conflict_of(files[i].rel, name, sizeof name)) continue;
		if (!bios_path(p, sizeof p, root, name) || !bios_path(q, sizeof q, root, files[i].rel)) continue;
		there = !stat(p, &st) && S_ISREG(st.st_mode);
		cj = syncbios_judge(g.fw, g.nfw, name, files[i].size);
		if (there) nj = syncbios_judge(g.fw, g.nfw, name, (long long)st.st_size);
		if (syncbios_copy_wins(cj, there, nj)) {
			if (syncbios_aside(root, name, st.st_mtime) && !rename(q, p))
				fprintf(stderr, "sync: Bios/%s: the good copy kept, the wrong size in the older copies\n", name);
		} else if (syncbios_aside(root, files[i].rel, files[i].mtime))
			fprintf(stderr, "sync: Bios/%s: a conflict copy put in the older copies\n", name);
		moved = true;
	}
	bios_prepare(false, NULL, -1);
	snprintf(ign, sizeof ign, "%s/.stignore", root);
	old = syncfile_read(ign, 1 << 20, &on);
	nh = old ? syncbios_held(old, held, SYNCBIOS_MAX) : 0;
	free(old);
	n = syncbios_list(root, files, SYNCBIOS_MAX);
	LOCK();
	/* The held ones and the wrong sizes, once another device's list is in */
	left = 0;
	for (i = 0; i < n; i++) {
		bool h = false;

		for (k = 0; k < nh && !h; k++) h = !strcmp(held[k], files[i].rel);
		if (h || syncbios_judge(g.fw, g.nfw, files[i].rel, files[i].size) == SBJ_BAD) left++;
	}
	in = left && bios_lists_in();
	if (in && (tree_b = get("/rest/db/browse?folder=" SYNCBIOS_FOLDER "&levels=6"))) tree = js_root(tree_b, strlen(tree_b));
	for (i = 0; in && tree_b && i < n; i++) {
		syncbios_global gl = { 0 };
		syncbios_judged lj = syncbios_judge(g.fw, g.nfw, files[i].rel, files[i].size);
		long long gsize = -1, gtime = 0;
		bool h = false;
		syncbios_step step;

		if (files[i].conflict) continue;
		for (k = 0; k < nh && !h; k++) h = !strcmp(held[k], files[i].rel);
		if (!h && lj != SBJ_BAD) continue;
		gl.there = browse_find(tree, files[i].rel, &gsize, &gtime);
		gl.size = gsize;
		gl.judged = gl.there ? syncbios_judge(g.fw, g.nfw, files[i].rel, gsize) : SBJ_ANY;
		/* The same bytes? Syncthing's blocksHash against this file's */
		if (gl.there && gsize == files[i].size && lj != SBJ_BAD) {
			char path[SYNCBIOS_REL * 3 + 128], want[64] = "", have[64] = "", *b;
			jsv r, gv, v;

			if (rpath(path, sizeof path, "/rest/db/file?folder=" SYNCBIOS_FOLDER "&file=", files[i].rel, NULL, NULL) &&
			    (b = get(path))) {
				r = js_root(b, strlen(b));
				if (js_member(r, "global", &gv) && js_member(gv, "blocksHash", &v)) js_str(v, want, sizeof want);
				free(b);
			}
			UNLOCK();
			gl.same = want[0] && bios_path(p, sizeof p, root, files[i].rel) &&
			          syncbios_blocks_hash(p, have, sizeof have) && !strcmp(want, have);
			LOCK();
		}
		step = syncbios_decide(lj, &gl);
		UNLOCK();
		/* its path, for the newer time below */
		p_ok = bios_path(p, sizeof p, root, files[i].rel);
		switch (step) {
		case SBS_HOLD:
			waits = true;
			break;
		case SBS_SHARE:
			fprintf(stderr, "sync: Bios/%s: shared\n", files[i].rel);
			moved = true;
			break;
		case SBS_ASIDE:
			if (syncbios_aside(root, files[i].rel, files[i].mtime))
				fprintf(stderr, "sync: Bios/%s: %s, this one in the older copies\n", files[i].rel,
				        lj == SBJ_BAD ? "a wrong size; the good one comes" : "another one is shared; it comes");
			moved = true;
			break;
		case SBS_SHARE_NEWER: {
			/* The newer of the two by its time, as Syncthing picks */
			struct timeval tv[2];
			long long t = (long long)time(NULL);

			if (t <= gtime + 2) t = gtime + 3;
			tv[0].tv_sec = tv[1].tv_sec = (time_t)t;
			tv[0].tv_usec = tv[1].tv_usec = 0;
			if (p_ok) utimes(p, tv);
			fprintf(stderr, "sync: Bios/%s: shared over a wrong size\n", files[i].rel);
			moved = true;
			break;
		}
		}
		/* No longer held */
		if (step != SBS_HOLD && h)
			for (k = 0; k < nh; k++)
				if (!strcmp(held[k], files[i].rel)) {
					snprintf(held[k], SYNCBIOS_REL, "%s", held[--nh]);
					break;
				}
		LOCK();
	}
	free(tree_b);
	if (left && !in) waits = true;
	UNLOCK();
	/* The ones still held, and the wrong sizes there now */
	if (in) bios_prepare(false, held, nh);
	/* What is there now, so an unchanged Bios/ is not scanned again */
	n = syncbios_list(root, files, SYNCBIOS_MAX);
	for (i = 0; i < n; i++) {
		const unsigned char *c = (const unsigned char *)files[i].rel;

		for (; *c; c++) seen = (seen ^ *c) * 1099511628211ull;
		seen = (seen ^ (unsigned long long)files[i].size) * 1099511628211ull;
		seen = (seen ^ (unsigned long long)files[i].mtime) * 1099511628211ull;
	}
	{
		char *now = syncfile_read(ign, 1 << 20, &on);
		const unsigned char *c = (const unsigned char *)(now ? now : "");

		for (; *c; c++) seen = (seen ^ *c) * 1099511628211ull;
		free(now);
	}
	LOCK();
	g.bios_waits = waits;
	if (moved || seen != g.bios_seen) {
		g.bios_seen = seen;
		rdo("POST", "/rest/db/scan?folder=" SYNCBIOS_FOLDER, NULL);
	}
}

/* What a game's start reads, from Syncthing once (src/syncd.h's
 * syncd_fetching): each folder a start looks at, its summary where no
 * event gave one yet, and the word on it of each connected device it is
 * shared with that has not given it yet. From then on the events keep it.
 * Sync's thread, under `mu`. */
static void settle_pass(void)
{
	int k, d;

	g.settle_dirty = false;
	for (k = 0; k < g.nfp && can_ask(); k++) {
		char id[SYNCFOLDERS_ID], path[300], *b;
		sync_group grp;

		snprintf(id, sizeof id, "%s", g.fp[k].id);
		grp = syncfolders_group_of(id);
		if (grp != SG_SAVES && grp != SG_STATES && grp != SG_BIOS) continue;
		if (!folder_state(id)->summed || !folder_state(id)->exact) {
			unsigned riu = folder_state(id)->riu;

			if (!rpath(path, sizeof path, "/rest/db/status?folder=", id, NULL, NULL) || !(b = get(path))) {
				g.settle_dirty = true;
				continue;
			}
			/* asked after the last index that came in, if none came meanwhile */
			if (folder_state(id)->riu == riu) {
				summary_take(id, js_root(b, strlen(b)));
				folder_state(id)->exact = folder_state(id)->summed;
			} else g.settle_dirty = true;
			free(b);
		}
		for (d = 0; d < g.ndev; d++) {
			char did[SYNCD_ID], rs[16] = "";
			fdev *fd;
			jsv v;

			if (!g.dev[d].connected || !peer_is(g.dev[d].id)) continue;
			snprintf(did, sizeof did, "%s", g.dev[d].id);
			if ((fd = fdev_of(folder_state(id), did, false)) && fd->word) continue;
			if (!rpath(path, sizeof path, "/rest/db/completion?folder=", id, "&device=", did) || !(b = get(path))) {
				g.settle_dirty = true;
				continue;
			}
			if (js_member(js_root(b, strlen(b)), "remoteState", &v)) js_str(v, rs, sizeof rs);
			free(b);
			if ((fd = fdev_of(folder_state(id), did, true))) fd->word = rs[0] && strcmp(rs, "unknown");
		}
	}
}

/* One pass of Sync's thread, Syncthing running */
static void pass(void)
{
	unsigned now = plat_now_ms();
	bool read = false;

	g.next_poll = now + POLL_MS;
	if (!g.configured) configure();
	if (!g.configured) return;
	g.ready = true;
	/* A start that asks first: nothing of the rest waits on it (a game's
	 * end puts its folders' scans, each answered once Syncthing looked) */
	if (g.fetch.on && (int)(now - g.fetch.next) >= 0) fetch_read();
	jobs_run();
	if (g.pending_dirty || (g.in.on && !g.in.seen)) {
		g.pending_dirty = false;
		pending_folders();
		pending_devices();
	}
	/* Not sent because Syncthing was stopped meanwhile (a game): sent at
	 * the next pass it runs */
	if (g.folders_dirty) {
		g.folders_dirty = false;
		if (!folders_apply() && !can_ask()) g.folders_dirty = true;
	}
	if (g.devices_dirty || g.watching || g.looking || g.hub_id[0]) {
		g.devices_dirty = false;
		devices_read();
		read = true;
	}
	if (g.looking) found_read();
	if (g.watching || g.status_dirty) {
		g.status_dirty = false;
		/* The check on the devices as they are now: read again when an
		 * event came while they were read (each request lets go of `mu`),
		 * else it stands on the list from before that event, and nothing
		 * checks again until the next event */
		if (!read || g.devices_dirty) {
			g.devices_dirty = false;
			devices_read();
		}
		devices_status();
	}
	/* Done when Syncthing says so: the other one connected under its own
	 * ID and sharing the folders back, which it does only once its player
	 * confirmed the code there */
	if (g.pair.state == SYNCD_PAIR_WAITING && now - g.pair.said_at >= ASK_MS) {
		char id[SYNCD_ID];

		g.pair.said_at = now;
		snprintf(id, sizeof id, "%s", g.pair.id);
		if (peer_shares(id) && g.pair.state == SYNCD_PAIR_WAITING && syncpair_same(g.pair.id, id)) {
			g.pair.state = SYNCD_PAIR_DONE;
			g.folders_dirty = g.devices_dirty = true;
			g.next_poll = now;
		}
	}
	/* The computer picked: connected once its player added this one
	 * there (its ID then for the player to check here); once the player
	 * confirmed it, the folders offered; linked once it shares one back */
	if (g.hub_id[0] && g.hub_state != SYNCD_HUB_LINKED) {
		char id[SYNCD_ID];
		int d;

		snprintf(id, sizeof id, "%s", g.hub_id);
		for (d = 0; d < g.ndev; d++)
			if (syncpair_same(g.dev[d].id, id) && g.dev[d].connected) {
				bool back = g.hub_confirmed && peer_shares(id);

				if (syncpair_same(g.hub_id, id))
					g.hub_state = !g.hub_confirmed ? SYNCD_HUB_CONNECTED : back ? SYNCD_HUB_LINKED : SYNCD_HUB_SHARING;
				break;
			}
	}
	if (g.settle_dirty) settle_pass();
	/* Who last changed a starting game's auto state */
	if (g.by.on && !g.by.known) {
		char rel[1024], by[8] = "";

		char tdir[700];

		snprintf(rel, sizeof rel, "%s", g.by.rel);
		snprintf(tdir, sizeof tdir, "%s/.zyperos", P_SHARED);
		UNLOCK();
		card_rel(tdir, rel, sizeof rel);
		LOCK();
		modified_by("zyperos-states", rel, by, sizeof by);
		snprintf(g.by.by, sizeof g.by.by, "%s", by);
		g.by.known = true;
	}
	if (g.bios_dirty && g.bios_folder) bios_pass();
	if (g.ncq) case_pass();
}

/* The saves of the games in one Roms folder, and in its folders (a set
 * kept in folders, a game's discs), into its system's folder of Saves/:
 * each <game>.srm the card has flat in Saves/ that is not there yet, and
 * its .rtc with it (over a clock alone there, which goes with no save); a
 * .rtc with no save copied, only where there is none. How many it copied. */
static int copy_dir_saves(const char *roms, const char *dir, int depth)
{
	static const char *const EXT[] = { ".srm", ".rtc" };
	char from[1400], to[1400], sub[1400];
	DIR *d;
	struct dirent *e;
	int made = 0, k;

	if (!(d = opendir(roms))) return 0;
	while ((e = readdir(d))) {
		char stem[512];
		const char *dot = strrchr(e->d_name, '.');
		struct stat st;
		bool srm_in;

		if (e->d_name[0] == '.') continue;
		if (snprintf(sub, sizeof sub, "%s/%s", roms, e->d_name) >= (int)sizeof sub) continue;
		if (depth < 3 && !stat(sub, &st) && S_ISDIR(st.st_mode)) {
			made += copy_dir_saves(sub, dir, depth + 1);
			continue;
		}
		snprintf(stem, sizeof stem, "%.*s", (int)(dot && dot != e->d_name ? dot - e->d_name
		                                                                 : (long)strlen(e->d_name)), e->d_name);
		for (k = 0, srm_in = false; k < 2; k++) {
			if (snprintf(from, sizeof from, "%s/Saves/%s%s", P_CARD, stem, EXT[k]) >= (int)sizeof from ||
			    snprintf(to, sizeof to, "%s/%s%s", dir, stem, EXT[k]) >= (int)sizeof to)
				continue;
			if (stat(from, &st) || !S_ISREG(st.st_mode) || (!stat(to, &st) && !srm_in)) continue;
			if (!made++) syncfile_mkdirs(dir);
			if (!syncfile_copy(from, to)) fprintf(stderr, "sync: could not copy %s into %s\n", from, dir);
			else if (k == 0) srm_in = true;
		}
	}
	closedir(d);
	return made;
}

/* The card's saves for the games of each system copied into the system's
 * folder of Saves/ where there is none there yet, as Sync starts syncing
 * saves: Syncthing shares them from the first sync (a card from before
 * Sync keeps every save flat in Saves/, which no folder shares). The games
 * in a Roms folder's own folders too, as their saves go in the system's
 * folder (game_folder). The ones in Saves/ stay as they were; nothing of
 * the player's is moved. A game's save is copied again at its start only
 * if this missed it (syncd_save_dir). Sync's thread, without `mu`: a card
 * of thousands of games is thousands of looks into Saves/. */
static void copy_flat_saves(unsigned mask)
{
	char roms[700], dir[1400];
	int i, made;

	if (!(mask & (1u << SG_SAVES))) return;
	for (i = 0; i < g.nsys; i++) {
		snprintf(roms, sizeof roms, "%s/Roms/%s", P_CARD, g.systems[i]);
		snprintf(dir, sizeof dir, "%s/Saves/%s", P_CARD, g.systems[i]);
		if ((made = copy_dir_saves(roms, dir, 0)))
			fprintf(stderr, "sync: %d of %s's saves copied into its folder\n", made, g.systems[i]);
	}
}

static void abs_after(struct timespec *ts, unsigned ms)
{
	struct timeval tv;

	gettimeofday(&tv, NULL);
	ts->tv_sec = tv.tv_sec + (time_t)(ms / 1000);
	ts->tv_nsec = (long)tv.tv_usec * 1000L + (long)(ms % 1000) * 1000000L;
	if (ts->tv_nsec >= 1000000000L) {
		ts->tv_sec++;
		ts->tv_nsec -= 1000000000L;
	}
}

static void *worker(void *arg)
{
	(void)arg;
	LOCK();
	while (!g.th_exit) {
		unsigned now = plat_now_ms(), wait = POLL_MS;
		bool runs = g.run == SR_RUN && g.pid > 0 && !g.stopped && !g.quitting;

		if (g.quit_asked) {
			g.quit_asked = false;
			quit_locked();
			continue;
		}
		if (g.copy_asked) {
			unsigned mask = g.mask;

			g.copy_asked = false;
			UNLOCK();
			copy_flat_saves(mask);
			LOCK();
			g.folders_dirty = true;
			g.wake = true;
			continue;
		}
		/* Jobs for a Syncthing that is not running, nor starting */
		if (g.nq && !(runs && (g.ready || !g.failed)) && !(g.run == SR_GAME && g.pid > 0)) jobs_fail();
		if (runs && !g.failed &&
		    (g.wake || (g.nq && g.ready) || (int)(now - g.next_poll) >= 0 ||
		     (g.fetch.on && g.ready && (int)(now - g.fetch.next) >= 0))) {
			g.wake = false;
			pass();
			continue;
		}
		if (runs) {
			if ((int)(g.next_poll - now) > 0 && g.next_poll - now < wait) wait = g.next_poll - now;
			if (g.fetch.on && (int)(g.fetch.next - now) > 0 && g.fetch.next - now < wait) wait = g.fetch.next - now;
		}
		if (!g.wake) {
			struct timespec ts;

			abs_after(&ts, wait);
			pthread_cond_timedwait(&cv, &mu, &ts);
		}
		g.wake = false;
	}
	UNLOCK();
	return NULL;
}

/* Sync's thread, at its first need */
static void worker_up(void)
{
	if (g.th_on || g.shot) return;
	g.th_exit = false;
	if (pthread_create(&g.th, NULL, worker, NULL) == 0) g.th_on = true;
	else fprintf(stderr, "sync: no thread of its own: %s\n", strerror(errno));
	if (!g.ev_on && g.th_on) {
		if (pthread_create(&g.ev_th, NULL, events_worker, NULL) == 0) g.ev_on = true;
		else fprintf(stderr, "sync: no thread for the events: %s\n", strerror(errno));
	}
}

/* ---- the pass (the launcher's thread) ------------------------------------- */

void syncd_init(const char *name, bool engine, const char *const *systems, const char *const *cores, int nsys)
{
	const char *bin = getenv("ZYPEROS_SYNCTHING"), *port = getenv("ZYPEROS_SYNC_PORT");
	char last[32];
	int i;

	LOCK();
	snprintf(g.name, sizeof g.name, "%s", name && *name ? name : "ZyperOS");
	snprintf(g.bin, sizeof g.bin, "%s", bin && *bin ? bin : "/usr/bin/syncthing");
	g.engine = engine || (bin && *bin);
	g.api.port = port && *port ? atoi(port) : SYNCD_PORT;
	path_of(g.home, sizeof g.home, P_USERDATA, "sync");
	path_of(g.log, sizeof g.log, P_USERDATA, "logs/syncthing.log");
	for (i = 0; i < g.nsys; i++) { free(g.systems[i]); free(g.cores[i]); }
	g.nsys = 0;
	for (i = 0; i < nsys && g.nsys < SYNCD_SYSTEMS; i++)
		if (systems[i] && *systems[i]) {
			g.cores[g.nsys] = strdup(cores && cores[i] ? cores[i] : "");
			g.systems[g.nsys++] = strdup(systems[i]);
		}
	g.on = db_get_int(db_dev(), "sync.on", 0) == 1;
	db_get_str(db_dev(), "sync.trusted", g.trusted, sizeof g.trusted, "");
	g.mask = syncgroups_mask(db_dev());
	db_get_str(db_dev(), "sync.last", last, sizeof last, "0");
	g.last_kept = strtoll(last, NULL, 10);
	syncstat_init(&g.st, g.last_kept);
	g.run = g.engine ? (g.on ? SR_NO_NETWORK : SR_OFF) : SR_NO_ENGINE;
	UNLOCK();
	kept_load();
}

/* Sync at work now, from its own state: files moving between this one and a
 * device, a folder scanned, a pairing open (either side), a computer being
 * linked, a game's start waiting on a newer save or a BIOS file. Only while
 * Syncthing runs: in a game it is stopped and holds nothing. Under `mu`. */
static bool busy_locked(void)
{
	if (g.run != SR_RUN || !alive() || g.stopped) return false;
	return syncstat_moving(&g.st) || any_scanning() || g.fetch.on || g.by.on ||
	       g.pair.state == SYNCD_PAIR_ASKED || g.pair.state == SYNCD_PAIR_WAITING || g.in.on ||
	       (g.hub_id[0] && g.hub_state != SYNCD_HUB_LINKED);
}

/* The row's words: Starting while Syncthing comes up, Could Not Start when
 * it ended or refused before it answered, else the run's (src/syncrule.h).
 * Under `mu`. */
static void value_locked(char *out, size_t n)
{
	const char *why = g.on && g.engine && g.ready ? any_error() : NULL;

	if (g.on && g.engine && g.run == SR_RUN && g.failed) snprintf(out, n, "%s", T(S_SYNC_START_FAILED));
	/* A folder Syncthing will not sync: said, never Not Synced Yet */
	else if (why) snprintf(out, n, "%s", strstr(why, "insufficient space") ? T(S_SYNC_VALUE_CARD_FULL)
	                                                                     : T(S_SYNC_VALUE_FOLDER_ERROR));
	else if (g.on && g.engine && g.run == SR_RUN && !g.ready) snprintf(out, n, "%s", T(S_SYNC_STARTING));
	else {
		/* How long the engine has run since it last went on: a made-up
		 * shot's as long as a device away needs to be named */
		long long ran = g.shot ? SYNCSTAT_AWAY_S
		              : g.run == SR_RUN && g.pid > 0 && !g.stopped ? (long long)(unsigned)(plat_now_ms() - g.run_ms) / 1000
		              : 0;

		syncstat_value(&g.st, g.run, now_s(), ran, out, n);
	}
}

bool syncd_tick(const syncd_facts *f, unsigned now_ms)
{
	char my_short[SYNCPAIR_SHORT_MAX], name[SYNCD_NAME], now_value[96];
	bool lists = false, settings = false, redraw;
	unsigned mask;
	int pct;
	sync_mark mark;

	if (g.shot) return false;
	LOCK();
	{
		sync_facts sf = { g.on, g.engine, f->radio, f->network, g.in_game, f->battery, f->charging, f->hot };
		sync_run was = g.run;

		g.run = syncrule_run(&sf);
		if (g.run == SR_RUN) {
			worker_up();
			/* Started as it comes to run (Sync turned on, a game's end, the
			 * network, the battery or the heat as they allow it), never
			 * again and again: a Syncthing that ended by itself while it ran
			 * (its log says why) is started at the next of those, not at
			 * every pass. One being stopped goes first. */
			if (!g.quitting && !g.quit_asked) {
				if (!alive()) {
					if (was != SR_RUN || !g.started_once) start();
					else if (g.pid) {
						fprintf(stderr, "sync: Syncthing ended by itself; see %s\n", g.log);
						if (!g.ready) g.failed = true;
						g.pid = 0;
						g.ready = g.configured = false;
					}
				} else cont_process();
				g.started_once = true;
			}
			beacon_open();
		} else {
			if (g.run == SR_OFF || g.run == SR_NO_ENGINE) {
				if (alive() && !g.quitting && !g.quit_asked) {
					worker_up();
					g.quit_asked = true;
					poke();
				}
			} else stop_process();
			if (g.run != SR_GAME) beacon_close();
		}
		if (g.run != was) poke();
	}
	if (g.run == SR_RUN && g.ready) {
		beacon_read(now_ms);
		/* The ask said again while the other one has not answered: a
		 * datagram can be lost on the Wi-Fi, as the Link Cable's hello */
		if (g.pair.state == SYNCD_PAIR_ASKED && g.pair.initiator && now_ms - g.pair.said_at >= ASK_MS) {
			g.pair.said_at = now_ms;
			beacon_say("PAIR", g.pair.addr);
		}
		/* Another device's lists or settings arrived, or Sync came up:
		 * merged here, where the databases are */
		lists = g.lists_dirty;
		settings = g.settings_dirty;
		g.lists_dirty = g.settings_dirty = false;
	}
	/* Auto Off waits while Sync works (src/taskhold.h): said each pass it
	 * works, so it stops holding the moment the work ends */
	if (busy_locked()) task_note(TASK_SYNC, now_ms);
	snprintf(my_short, sizeof my_short, "%s", g.my_short);
	snprintf(name, sizeof name, "%s", g.name);
	mask = g.mask;
	value_locked(now_value, sizeof now_value);
	mark = syncstat_mark(&g.st, g.run, &pct);
	redraw = strcmp(now_value, g.drawn) || mark != g.drawn_mark || pct != g.drawn_pct;
	snprintf(g.drawn, sizeof g.drawn, "%s", now_value);
	g.drawn_mark = mark;
	g.drawn_pct = pct;
	{
		long long last = g.st.last_done;

		UNLOCK();
		if (last > 0 && last != g.last_kept) {
			char v[32];

			snprintf(v, sizeof v, "%lld", last);
			db_set_str(db_dev(), "sync.last", v);
			g.last_kept = last;
		}
	}
	if (lists) lists_merge(my_short, name, mask);
	if (settings) settings_merge(my_short, name, mask);
	return redraw;
}

void syncd_set_model(const char *model)
{
	snprintf(g.model, sizeof g.model, "%s", model ? model : "");
}

bool syncd_on(void) { return g.on; }
bool syncd_engine(void) { return g.engine; }
sync_run syncd_run(void) { return g.run; }
unsigned syncd_groups(void) { return g.mask; }
const char *syncd_self_name(void) { return g.name; }

const char *syncd_self_id(void)
{
	static char id[SYNCD_ID];

	LOCK();
	snprintf(id, sizeof id, "%s", g.my_id);
	UNLOCK();
	return id;
}

bool syncd_starting(void)
{
	bool s;

	LOCK();
	s = g.on && g.engine && g.run == SR_RUN && !g.ready && !g.failed;
	UNLOCK();
	return s;
}

bool syncd_failed(void)
{
	bool f;

	LOCK();
	f = g.on && g.engine && g.run == SR_RUN && g.failed;
	UNLOCK();
	return f;
}

void syncd_set_on(bool on)
{
	db_set_int(db_dev(), "sync.on", on ? 1 : 0);
	LOCK();
	g.on = on;
	g.started_once = false;
	g.failed = false;
	worker_up();
	if (!on && alive()) g.quit_asked = true;
	if (on) {
		g.folders_dirty = g.devices_dirty = g.lists_dirty = g.settings_dirty = true;
		g.copy_asked = true;
	}
	g.next_poll = 0;
	poke();
	UNLOCK();
}

void syncd_set_group(sync_group grp, bool on)
{
	syncgroups_set(db_dev(), grp, on);
	LOCK();
	g.mask = syncgroups_mask(db_dev());
	g.folders_dirty = true;
	if (grp == SG_SAVES && on && g.on) g.copy_asked = true;
	if (grp == SG_LISTS) g.lists_dirty = true;
	else if (grp != SG_SAVES && grp != SG_STATES) g.settings_dirty = true;
	g.next_poll = 0;
	poke();
	UNLOCK();
}

void syncd_value(char *out, size_t n)
{
	LOCK();
	value_locked(out, n);
	UNLOCK();
}

sync_mark syncd_mark(int *pct)
{
	sync_mark m;

	LOCK();
	m = syncstat_mark(&g.st, g.run, pct);
	UNLOCK();
	return m;
}

syncd_job syncd_job_last(void)
{
	syncd_job j;

	LOCK();
	j = g.next_job;
	UNLOCK();
	return j;
}

syncd_job_state syncd_job_now(syncd_job j)
{
	syncd_job_state s;

	if (!j) return SYNCD_JOB_FAILED;
	LOCK();
	/* Numbers go round: done when the last done is at or past it */
	s = (int)(g.done_job - j) < 0 ? SYNCD_JOB_RUNNING : (syncd_job_state)g.result[j % RESULTS];
	UNLOCK();
	return s;
}

/* ---- devices ------------------------------------------------------------- */

int syncd_devices(syncd_device *out, int max)
{
	int i;

	LOCK();
	for (i = 0; i < g.ndev && i < max; i++) out[i] = g.dev[i];
	UNLOCK();
	return i;
}

void syncd_watch(bool on)
{
	LOCK();
	g.watching = on;
	if (on) poke();
	UNLOCK();
}

syncd_job syncd_device_remove(const char *id)
{
	syncd_job j;

	LOCK();
	if (syncpeers_trust_del(g.trusted, sizeof g.trusted, id)) trust_save();
	j = job_put(JOB_REMOVE, id, NULL, NULL, false);
	UNLOCK();
	return j;
}

/* The last Sync Now not done yet. Under `mu`. */
static bool now_running_locked(void)
{
	return g.now_job && (int)(g.done_job - g.now_job) < 0;
}

syncd_job syncd_sync_now(void)
{
	syncd_job j = 0;

	LOCK();
	if (now_running_locked()) j = g.now_job;
	/* Only with Syncthing running or starting: a job for one waiting on
	 * the battery or the network would run only when it goes on */
	else if (!g.shot && g.on && g.engine && g.run == SR_RUN && !g.failed) {
		worker_up();
		j = g.now_job = job_put(JOB_NOW, NULL, NULL, NULL, false);
		g.next_poll = 0;
	}
	UNLOCK();
	return j;
}

bool syncd_sync_now_running(void)
{
	bool r;

	LOCK();
	r = now_running_locked();
	UNLOCK();
	return r;
}

syncd_trouble_kind syncd_trouble(long *free_mb, long *need_mb)
{
	syncd_trouble_kind k = SYNCD_TROUBLE_NONE;
	const char *why, *cur;

	if (free_mb) *free_mb = -1;
	if (need_mb) *need_mb = SYNCFOLDERS_MIN_FREE_MB;
	LOCK();
	if (g.ready && (why = any_error())) {
		k = strstr(why, "insufficient space") ? SYNCD_TROUBLE_SPACE : SYNCD_TROUBLE_FOLDER;
		/* "current 12.3 MB < required 64 MB": what Syncthing found free */
		if (k == SYNCD_TROUBLE_SPACE && free_mb && (cur = strstr(why, "current "))) {
			double v;
			char unit[4] = "";

			if (sscanf(cur + 8, "%lf %3s", &v, unit) == 2 && unit[0] != '%')
				*free_mb = (long)(unit[0] == 'G' ? v * 1000 : unit[0] == 'K' || unit[0] == 'k' ? v / 1000
				                : unit[0] == 'M' ? v : v / 1e6);
		}
	}
	UNLOCK();
	return k;
}

bool syncd_scanning(void)
{
	bool s;

	LOCK();
	s = g.ready && g.run == SR_RUN && any_scanning();
	UNLOCK();
	return s;
}

/* ---- pairing ------------------------------------------------------------- */

int syncd_near(syncd_device *out, int max)
{
	unsigned now = plat_now_ms();
	int i, n = 0, k;

	LOCK();
	if (g.shot) {
		for (i = 0; i < g.nnear && i < max; i++) {
			snprintf(out[i].id, sizeof out[i].id, "%s", g.near[i].id);
			snprintf(out[i].name, sizeof out[i].name, "%s", g.near[i].name);
			out[i].via[0] = '\0';
			out[i].connected = false;
		}
		UNLOCK();
		return i;
	}
	if (g.beacon >= 0 && now - g.asked_at >= ASK_MS) {
		g.asked_at = now;
		beacon_say("ASK", NULL);
	}
	beacon_read(now);
	for (i = 0; i < g.nnear && n < max; i++) {
		bool paired = false;

		for (k = 0; k < g.ndev && !paired; k++) paired = syncpair_same(g.dev[k].id, g.near[i].id);
		if (paired) continue;
		snprintf(out[n].id, sizeof out[n].id, "%s", g.near[i].id);
		snprintf(out[n].name, sizeof out[n].name, "%s", g.near[i].name);
		out[n].connected = false;
		n++;
	}
	UNLOCK();
	return n;
}

bool syncd_pair_pick(const char *id)
{
	int i;
	bool ok = false;

	LOCK();
	for (i = 0; i < g.nnear; i++)
		if (syncpair_same(g.near[i].id, id)) break;
	if (i < g.nnear && g.ready) {
		memset(&g.pair, 0, sizeof g.pair);
		snprintf(g.pair.id, sizeof g.pair.id, "%s", g.near[i].id);
		snprintf(g.pair.name, sizeof g.pair.name, "%s", g.near[i].name);
		snprintf(g.pair.addr, sizeof g.pair.addr, "%s", g.near[i].addr);
		g.pair.initiator = true;
		/* Its Syncthing sees this one's ask (its pending devices), with
		 * no folder shared until both say yes; Sync's thread adds it */
		if ((g.pair.add = job_put(JOB_ADD, g.pair.id, "", g.pair.addr, false))) {
			g.pair.state = SYNCD_PAIR_ASKED;
			beacon_say("PAIR", g.pair.addr);
			g.pair.said_at = plat_now_ms();
			ok = true;
		}
	}
	UNLOCK();
	return ok;
}

void syncd_pair_yes(void)
{
	LOCK();
	/* The asked one says yes to the one asking */
	if (g.pair.state == SYNCD_PAIR_NONE && g.in.on && g.in.seen) {
		memset(&g.pair, 0, sizeof g.pair);
		snprintf(g.pair.id, sizeof g.pair.id, "%s", g.in.id);
		snprintf(g.pair.name, sizeof g.pair.name, "%s", g.in.name);
		snprintf(g.pair.addr, sizeof g.pair.addr, "%s", g.in.addr);
		memset(&g.in, 0, sizeof g.in);
	}
	if (g.pair.state == SYNCD_PAIR_NONE || g.pair.state == SYNCD_PAIR_ASKED) {
		g.pair.add = job_put(JOB_ADD, g.pair.id, g.pair.name, g.pair.addr, false);
		g.pair.state = SYNCD_PAIR_WAITING;
		g.pair.said_at = plat_now_ms();
		/* The player confirmed the code here: the folders are shared with
		 * it from now (they move once the other one shares them back) */
		if (syncpeers_trust_add(g.trusted, sizeof g.trusted, g.pair.id)) trust_save();
	}
	UNLOCK();
}

void syncd_pair_no(void)
{
	LOCK();
	if (g.in.on) {
		beacon_say("NO", g.in.addr);
		job_put(JOB_UNPEND, g.in.id, NULL, NULL, false);
		memset(&g.in, 0, sizeof g.in);
	}
	if (g.pair.state == SYNCD_PAIR_ASKED || g.pair.state == SYNCD_PAIR_WAITING) {
		beacon_say("NO", g.pair.addr);
		if (syncpeers_trust_del(g.trusted, sizeof g.trusted, g.pair.id)) trust_save();
		job_put(JOB_REMOVE, g.pair.id, NULL, NULL, false);
	}
	memset(&g.pair, 0, sizeof g.pair);
	UNLOCK();
}

syncd_pair_state syncd_pair_now(char *name, size_t nn, char *code, size_t cn)
{
	syncd_pair_state s;

	LOCK();
	if (name && nn) snprintf(name, nn, "%s", g.pair.name);
	if (code && cn && !syncpair_code(g.my_id, g.pair.id, code, cn)) code[0] = '\0';
	s = g.pair.state;
	UNLOCK();
	return s;
}

bool syncd_incoming(char *name, size_t nn, char *code, size_t cn)
{
	bool yes = false;

	LOCK();
	if (g.shot ? g.in.on && g.pair.state == SYNCD_PAIR_NONE
	           : g.in.on && g.in.seen && g.pair.state == SYNCD_PAIR_NONE) {
		if (name && nn) snprintf(name, nn, "%s", g.in.name);
		yes = !(code && cn && !syncpair_code(g.my_id, g.in.id, code, cn));
	}
	UNLOCK();
	return yes;
}

/* ---- a phone or a computer ----------------------------------------------- */

void syncd_look(bool on)
{
	LOCK();
	g.looking = on;
	if (on) poke();
	UNLOCK();
}

int syncd_found_list(syncd_found *out, int max)
{
	int i;

	LOCK();
	for (i = 0; i < g.nfound && i < max; i++) out[i] = g.found[i];
	UNLOCK();
	return i;
}

syncd_job syncd_hub_pick(const syncd_found *d)
{
	syncd_job j;

	LOCK();
	snprintf(g.hub_id, sizeof g.hub_id, "%s", d->id);
	g.hub_state = SYNCD_HUB_WAITING;
	g.hub_confirmed = false;
	/* Added, and nothing more: a device on the Wi-Fi can tell any name, a
	 * computer's too. No folder, and no introducer, until the player
	 * checks its ID here once it connected (syncd_hub_confirm) */
	j = job_put(JOB_ADD, d->id, d->asks ? d->name : "", d->addr, false);
	UNLOCK();
	return j;
}

syncd_job syncd_hub_confirm(void)
{
	syncd_job j = 0;

	LOCK();
	if (g.hub_id[0] && g.hub_state == SYNCD_HUB_CONNECTED) {
		/* Its ID is the one its page shows: trusted, the folders shared
		 * with it, and it the handhelds' introducer */
		if (syncpeers_trust_add(g.trusted, sizeof g.trusted, g.hub_id)) trust_save();
		g.hub_confirmed = true;
		g.hub_state = SYNCD_HUB_SHARING;
		j = job_put(JOB_ADD, g.hub_id, "", "", true);
	}
	UNLOCK();
	return j;
}

syncd_hub_kind syncd_hub_state(char *name, size_t n, char *id, size_t in)
{
	syncd_hub_kind s;
	int i;

	LOCK();
	s = g.hub_state;
	if (name && n) {
		name[0] = '\0';
		for (i = 0; i < g.ndev; i++)
			if (syncpair_same(g.dev[i].id, g.hub_id)) snprintf(name, n, "%s", g.dev[i].name);
	}
	if (id && in) snprintf(id, in, "%s", g.hub_id);
	UNLOCK();
	return s;
}

void syncd_hub_stop(void)
{
	LOCK();
	/* Not linked: no longer trusted, and taken out again; linked, only no
	 * longer watched */
	if (g.hub_id[0] && g.hub_state != SYNCD_HUB_LINKED) {
		if (syncpeers_trust_del(g.trusted, sizeof g.trusted, g.hub_id)) trust_save();
		job_put(JOB_REMOVE, g.hub_id, NULL, NULL, false);
	}
	g.hub_id[0] = '\0';
	g.hub_state = SYNCD_HUB_WAITING;
	g.hub_confirmed = false;
	UNLOCK();
}

/* ---- a game's edges ------------------------------------------------------- */

static bool sync_saves(void)
{
	return g.engine && g.on && (g.mask & (1u << SG_SAVES));
}

static bool there(const char *path)
{
	struct stat st;

	return !stat(path, &st);
}

void syncd_save_dir(const char *folder, const char *stem, char *out, size_t n)
{
	char sys[700], sys_srm[1400], sys_rtc[1400], flat_srm[1400], flat_rtc[1400];
	bool in_sys, in_flat;

	snprintf(sys, sizeof sys, "%s/Saves/%s", P_CARD, folder ? folder : "");
	snprintf(sys_srm, sizeof sys_srm, "%s/%s.srm", sys, stem);
	snprintf(flat_srm, sizeof flat_srm, "%s/Saves/%s.srm", P_CARD, stem);
	if (!folder || !*folder) {
		snprintf(out, n, "%s/Saves", P_CARD);
		return;
	}
	/* The battery save says where the game's save is, never its clock
	 * alone: Diatom writes a cartridge's clock (.rtc) on every way out of a
	 * game that has one, saved or not, so a clock alone in the system's
	 * folder said nothing of where the save was, and a save put in Saves/
	 * after it was never read nor copied in. The clock decides only for a
	 * game with no save anywhere, so a clock kept there stays its own. */
	in_sys = there(sys_srm);
	in_flat = !in_sys && there(flat_srm);
	snprintf(sys_rtc, sizeof sys_rtc, "%s/%s.rtc", sys, stem);
	if (in_sys || (!in_flat && there(sys_rtc))) {
		snprintf(out, n, "%s", sys);
		return;
	}
	if (!sync_saves()) {
		snprintf(out, n, "%s/Saves", P_CARD);
		return;
	}
	/* Its system's folder, the first time with the save the card had in
	 * Saves/ copied in, its clock with it (over a clock alone there, which
	 * goes with no save); a clock with no save, only where there is none.
	 * The ones in Saves/ stay as they were (src/syncsaves.h's rule:
	 * nothing of the player's is moved). */
	snprintf(flat_rtc, sizeof flat_rtc, "%s/Saves/%s.rtc", P_CARD, stem);
	syncfile_mkdirs(sys);
	if (in_flat && !syncfile_copy(flat_srm, sys_srm))
		fprintf(stderr, "sync: could not copy %s into %s\n", flat_srm, sys);
	if (there(flat_rtc) && (in_flat || !there(sys_rtc)) && !syncfile_copy(flat_rtc, sys_rtc))
		fprintf(stderr, "sync: could not copy %s into %s\n", flat_rtc, sys);
	LOCK();
	g.folders_dirty = true;
	UNLOCK();
	snprintf(out, n, "%s", sys);
}

/* A game's start, answered from what the events keep, with no request:
 * nothing can be on its way when each folder the game reads (its system's
 * saves, the states, Bios/ when its system takes BIOS files) needs no file
 * by Syncthing's last summary of it, that summary counted every index
 * another device sent of it since, and every connected device the folders
 * are shared with gave its word on it since it connected. A folder
 * Syncthing does not have holds nothing. Any of it not known, or a file
 * needed: false, and the start asks Syncthing of the game's own files
 * (fetch_read). Under `mu`. */
static bool launch_settled(const char *folder, const char *base, const char *bios)
{
	char ids[3][SYNCFOLDERS_ID], slug[64];
	int n = 0, i, k, d;

	/* the events followed, and Syncthing's folders as Sync sent them */
	if (!g.ev_live || !g.planned) return false;
	if ((g.mask & (1u << SG_SAVES)) && syncfolders_slug(folder, slug, sizeof slug))
		snprintf(ids[n++], SYNCFOLDERS_ID, "zyperos-saves-%s", slug);
	if ((g.mask & (1u << SG_STATES)) && base && base[0]) snprintf(ids[n++], SYNCFOLDERS_ID, "zyperos-states");
	if ((g.mask & (1u << SG_BIOS)) && bios && bios[0]) snprintf(ids[n++], SYNCFOLDERS_ID, "%s", SYNCBIOS_FOLDER);
	for (i = 0; i < n; i++) {
		fstate *fs = NULL;
		bool sent = false;

		for (k = 0; k < g.nfp && !sent; k++) sent = !strcmp(g.fp[k].id, ids[i]);
		if (!sent) continue;
		for (k = 0; k < g.nfs && !fs; k++)
			if (!strcmp(g.fs[k].id, ids[i])) fs = &g.fs[k];
		if (!fs || !fs->summed || !fs->exact || fs->need > 0) return false;
		for (k = 0; k < fs->nd; k++)
			if (fs->d[k].heard > fs->d[k].counted) return false;
		/* connected as Sync's thread last read, or as the events said since */
		for (d = 0; d < g.ndev + g.nevconn; d++) {
			const char *id = d < g.ndev ? g.dev[d].id : g.evconn[d - g.ndev];
			fdev *fd;

			if ((d < g.ndev && !g.dev[d].connected) || !peer_is(id)) continue;
			if (!(fd = fdev_of(fs, id, false)) || !fd->word) return false;
		}
	}
	return true;
}

int syncd_fetching(const char *folder, const char *stem, const char *state_base, const char *bios, char *from,
                   size_t fn, int *pct)
{
	int r;

	if (pct) *pct = -1;
	if (!folder) return 0;
	LOCK();
	if (g.run != SR_RUN || !g.ready || g.shot) {
		UNLOCK();
		return 0;
	}
	/* Nothing on its way, as the events already said: no question */
	if ((!g.fetch.on || strcmp(g.fetch.folder, folder) || strcmp(g.fetch.stem, stem)) &&
	    launch_settled(folder, state_base, bios)) {
		UNLOCK();
		return 0;
	}
	if (!g.fetch.on || strcmp(g.fetch.folder, folder) || strcmp(g.fetch.stem, stem)) {
		memset(&g.fetch, 0, sizeof g.fetch);
		g.fetch.on = true;
		snprintf(g.fetch.folder, sizeof g.fetch.folder, "%s", folder);
		snprintf(g.fetch.stem, sizeof g.fetch.stem, "%s", stem);
		snprintf(g.fetch.base, sizeof g.fetch.base, "%s", state_base ? state_base : "");
		snprintf(g.fetch.bios, sizeof g.fetch.bios, "%s", bios ? bios : "");
		g.fetch.next = plat_now_ms();
		poke();
	}
	r = !g.fetch.known ? -1 : g.fetch.asking ? 2 : g.fetch.bios_need ? 3 : g.fetch.need ? 1 : 0;
	if (r >= 1 && from && fn) snprintf(from, fn, "%s", g.fetch.from);
	UNLOCK();
	return r;
}

void syncd_fetch_done(void)
{
	LOCK();
	g.fetch.on = false;
	UNLOCK();
}

static void name_of(const char *who, char *out, size_t n);

int syncd_state_by(const char *rel, char *name, size_t n)
{
	char by[8] = "", mine[SYNCPAIR_SHORT_MAX];

	if (name && n) name[0] = '\0';
	if (!rel || !*rel || !name) return 0;
	LOCK();
	if (g.run != SR_RUN || !g.ready || g.shot || !(g.mask & (1u << SG_STATES))) {
		UNLOCK();
		return 0;
	}
	if (!g.by.on || strcmp(g.by.rel, rel)) {
		memset(&g.by, 0, sizeof g.by);
		g.by.on = true;
		snprintf(g.by.rel, sizeof g.by.rel, "%s", rel);
		poke();
	}
	if (!g.by.known) {
		UNLOCK();
		return -1;
	}
	snprintf(by, sizeof by, "%s", g.by.by);
	snprintf(mine, sizeof mine, "%s", g.my_short);
	g.by.on = false;
	UNLOCK();
	if (!by[0] || !strncmp(by, mine, 7)) return 0;
	name_of(by, name, n);
	return name[0] ? 1 : 0;
}

void syncd_bios_sizes(const cfg_firmware *fw, int n)
{
	LOCK();
	g.nfw = 0;
	for (; fw && g.nfw < n && g.nfw < CFG_FIRMWARE; g.nfw++) g.fw[g.nfw] = fw[g.nfw];
	UNLOCK();
}

void syncd_bios_look(void)
{
	LOCK();
	if (g.bios_folder) {
		g.bios_dirty = true;
		poke();
	}
	UNLOCK();
}

/* Seven base32 characters, as a device's short ID is: anything else (a
 * copy's name made up by another device) names no file */
static bool short_ok(const char *who)
{
	int i;

	for (i = 0; i < 7; i++)
		if (!who || !((who[i] >= 'A' && who[i] <= 'Z') || (who[i] >= '2' && who[i] <= '7'))) return false;
	return who[7] == '\0';
}

/* A device's name from the first seven of its ID: this one's, a paired
 * one's, or the name its lists file carries */
static void name_of(const char *who, char *out, size_t n)
{
	char path[800], line[256];
	FILE *f;
	int d;

	out[0] = '\0';
	if (!short_ok(who)) return;
	LOCK();
	if (!strncmp(g.my_short, who, 7)) snprintf(out, n, "%s", g.name);
	for (d = 0; d < g.ndev && !out[0]; d++)
		if (!strncmp(g.dev[d].id, who, 7)) snprintf(out, n, "%s", g.dev[d].name);
	UNLOCK();
	if (out[0]) return;
	lists_dir(path, sizeof path);
	snprintf(path + strlen(path), sizeof path - strlen(path), "/%s.txt", who);
	if ((f = fopen(path, "r"))) {
		while (fgets(line, sizeof line, f))
			if (!strncmp(line, "name\t", 5)) {
				size_t l;

				line[strcspn(line, "\r\n")] = '\0';
				/* A name longer than the room is shown as far as it goes */
				l = strlen(line + 5);
				if (l >= n) l = n - 1;
				memcpy(out, line + 5, l);
				out[l] = '\0';
				break;
			}
		fclose(f);
	}
}

/* The most sessions of one game the question reads, every handheld's */
#define SYNCD_SESSIONS 1024

/* This handheld's own sessions of a game, from its library (its lists file
 * may be older: it is written as Sync runs), but the ones another
 * handheld's file lists (synclists adds the others' to the library too) */
typedef struct {
	syncconfl_session *s;
	int n, max, theirs;
	const char *me, *want;
} own_sess;

static bool own_sess_row(const char *key, const char *value, void *ctx)
{
	own_sess *c = ctx;
	size_t kl = strlen(key), wl = strlen(c->want);
	long long start;
	long secs;
	char *end;
	int i;

	/* "sess.<start>.<clock>.<tag>\t<file>" = "<seconds>\t<how it ended>" */
	if (c->n >= c->max) return false;
	if (kl <= wl || strcmp(key + kl - wl, c->want)) return true;
	start = strtoll(key + 5, &end, 10);
	if (end == key + 5 || *end != '.') return true;
	secs = strtol(value, NULL, 10);
	for (i = 0; i < c->theirs; i++)
		if (c->s[i].start == start && c->s[i].seconds == secs) return true;
	memset(&c->s[c->n], 0, sizeof c->s[c->n]);
	snprintf(c->s[c->n].by, sizeof c->s[c->n].by, "%s", c->me);
	c->s[c->n].start = start;
	c->s[c->n].seconds = secs;
	c->n++;
	return true;
}

/* Every handheld's sessions of the game: the others' from their lists
 * files, this one's from its library. Launcher's thread (the library's). */
static int game_sessions(const char *tag, const char *file, syncconfl_session *s, int max)
{
	char dir[600], me[SYNCPAIR_SHORT_MAX], want[700];
	own_sess c;
	int n;

	lists_dir(dir, sizeof dir);
	LOCK();
	snprintf(me, sizeof me, "%.7s", g.my_short);
	UNLOCK();
	n = syncconfl_sessions(dir, me[0] ? me : NULL, tag, file, s, max);
	if (!me[0] || !db_lib()) return n;
	snprintf(want, sizeof want, ".%s\t%s", tag, file);
	c = (own_sess){ s, n, max, n, me, want };
	db_each_prefix(db_lib(), "sess.", own_sess_row, &c);
	return c.n;
}

bool syncd_conflict_find(const char *folder, const char *stem, const char *state_base, const char *tag,
                         const char *file, syncd_conflict out[2])
{
	char sdir[800], sfile[SYNCCONFL_NAME], tdir[800], tfile[SYNCCONFL_NAME], bfile[SYNCCONFL_NAME];
	char me[SYNCPAIR_SHORT_MAX];
	syncconfl_session *ss;
	syncconfl_version v[2];
	bool has_state = state_base && *state_base;
	int ns, n, i;

	if (!folder || !(g.mask & ((1u << SG_SAVES) | (1u << SG_STATES)))) return false;
	confl_dirs(folder, stem, state_base, sdir, sizeof sdir, sfile, sizeof sfile, tdir, sizeof tdir, tfile, sizeof tfile);
	snprintf(bfile, sizeof bfile, "%.500s.auto.bmp", has_state ? state_base : "");
	/* The card's files alone: who played each version is Play Time's
	 * record, not a copy's name (src/syncconfl.h) */
	if (!(ss = calloc(SYNCD_SESSIONS, sizeof *ss))) return false;
	ns = tag && file ? game_sessions(tag, file, ss, SYNCD_SESSIONS) : 0;
	n = syncconfl_game_versions(&(syncconfl_game){ sdir, sfile, has_state ? tdir : NULL, has_state ? tfile : NULL,
	                                               bfile },
	                            ss, ns, v, 2);
	free(ss);
	if (n < 2) return false;
	LOCK();
	snprintf(me, sizeof me, "%.7s", g.my_short);
	UNLOCK();
	for (i = 0; i < 2; i++) {
		memset(&out[i], 0, sizeof out[i]);
		/* The same sizes both sides (SYNCCONFL_NAME), each ended */
		out[i].f.mtime = v[i].when;
		memcpy(out[i].f.name, v[i].state[0] ? v[i].state : v[i].save, sizeof out[i].f.name);
		memcpy(out[i].save, v[i].save, sizeof out[i].save);
		memcpy(out[i].state, v[i].state, sizeof out[i].state);
		memcpy(out[i].bmp, v[i].bmp, sizeof out[i].bmp);
		memcpy(out[i].by, v[i].by, sizeof out[i].by);
		out[i].resumes = v[i].resumes;
		out[i].mine = v[i].by[0] && !strcmp(v[i].by, me);
		name_of(v[i].by, out[i].where, sizeof out[i].where);
	}
	return true;
}

void syncd_conflict_picture(const char *folder, const syncd_conflict *c, char *out, size_t n)
{
	out[0] = '\0';
	if (folder && c && c->bmp[0]) snprintf(out, n, "%s/.zyperos/%s/%s", P_SHARED, folder, c->bmp);
}

/* `keep` in `dir` (the file's own name, or one of its conflict copies)
 * still there: the question was asked a moment ago, and a file renamed or
 * gone since is never acted on by its old name */
static bool keep_ok(const char *dir, const char *keep)
{
	char p[1600];
	struct stat st;

	snprintf(p, sizeof p, "%s/%s", dir, keep);
	if (!stat(p, &st) && S_ISREG(st.st_mode)) return true;
	fprintf(stderr, "sync: %s is not there any more: nothing moved\n", keep);
	return false;
}

bool syncd_conflict_pick(const char *folder, const char *stem, const char *state_base, const syncd_conflict *pick)
{
	char sdir[800], sfile[SYNCCONFL_NAME], tdir[800], tfile[SYNCCONFL_NAME], bfile[SYNCCONFL_NAME];
	char sv[900], tv[900];
	bool ok = true, has_state = state_base && *state_base;

	if (!folder || !pick) return false;
	confl_dirs(folder, stem, state_base, sdir, sizeof sdir, sfile, sizeof sfile, tdir, sizeof tdir, tfile, sizeof tfile);
	snprintf(bfile, sizeof bfile, "%.500s.auto.bmp", has_state ? state_base : "");
	snprintf(sv, sizeof sv, "%s/.stversions", sdir);
	snprintf(tv, sizeof tv, "%s/.zyperos/.stversions/%s", P_SHARED, folder);
	/* Each file of the version looked at first: one gone since the
	 * question moves nothing at all */
	if ((pick->save[0] && !keep_ok(sdir, pick->save)) || (pick->state[0] && !keep_ok(tdir, pick->state)) ||
	    (pick->bmp[0] && !keep_ok(tdir, pick->bmp)))
		return false;
	/* Its save, its auto state and its picture under the game's own names,
	 * every other copy into the older copies. A version with no state of
	 * its own (a save alone) takes every state away with it: the game
	 * starts from that save, as picked. */
	if (pick->save[0]) ok &= syncconfl_resolve_into(sdir, sv, sfile, pick->save);
	else ok &= syncconfl_resolve_into(sdir, sv, sfile, sfile);
	if (has_state) {
		ok &= syncconfl_resolve_into(tdir, tv, tfile, pick->state[0] ? pick->state : NULL);
		ok &= syncconfl_resolve_into(tdir, tv, bfile, pick->state[0] && pick->bmp[0] ? pick->bmp : NULL);
	}
	return ok;
}

void syncd_game_begin(void)
{
	LOCK();
	g.in_game = true;
	g.fetch.on = false;
	if (g.run == SR_RUN) g.run = SR_GAME;
	stop_process();
	UNLOCK();
}

void syncd_game_over(void)
{
	if (g.in_game) syncd_game_end(NULL);
}

void syncd_game_end(const char *folder)
{
	char my_short[SYNCPAIR_SHORT_MAX], name[SYNCD_NAME], slug[64];
	unsigned mask;

	LOCK();
	/* The names Sync renamed to another device's case, as they were
	 * before the game wrote its files: before Syncthing goes on */
	if (g.engine && g.on) names_keep();
	g.in_game = false;
	if (!g.engine || !g.on) { UNLOCK(); return; }
	g.lists_dirty = g.settings_dirty = true;
	if (!alive() || !g.ready) { UNLOCK(); return; }
	cont_process();
	g.run = SR_RUN;
	g.lists_dirty = g.settings_dirty = false;
	snprintf(my_short, sizeof my_short, "%s", g.my_short);
	snprintf(name, sizeof name, "%s", g.name);
	mask = g.mask;
	UNLOCK();
	/* Favorites, Play Time and the settings out first, then the game's
	 * folders scanned at once (Sync's thread asks): its save leaves as the
	 * game ends */
	lists_merge(my_short, name, mask);
	settings_merge(my_short, name, mask);
	LOCK();
	if (folder && syncfolders_slug(folder, slug, sizeof slug) && (mask & (1u << SG_SAVES))) {
		char id[SYNCFOLDERS_ID];

		snprintf(id, sizeof id, "zyperos-saves-%s", slug);
		job_put(JOB_SCAN, id, NULL, NULL, false);
	}
	if (mask & (1u << SG_STATES)) job_put(JOB_SCAN, "zyperos-states", NULL, NULL, false);
	if (mask & (1u << SG_LISTS)) job_put(JOB_SCAN, "zyperos-lists", NULL, NULL, false);
	job_put(JOB_SCAN, "zyperos-settings", NULL, NULL, false);
	/* A core may write in Bios/ (a Dreamcast's settings): looked at, then
	 * scanned, by Sync's own look */
	if (mask & (1u << SG_BIOS)) g.bios_dirty = true;
	g.next_poll = 0;
	UNLOCK();
}

/* ---- pairing from away --------------------------------------------------- */

bool syncd_away_pending(char *id, size_t in, char *name, size_t nn)
{
	bool found = false;
	int i;

	LOCK();
	if (g.shot) {
		if (g.shot_ask[0]) {
			snprintf(id, in, "%s", g.my_id);
			snprintf(name, nn, "%s", g.shot_ask);
			found = true;
		}
		UNLOCK();
		return found;
	}
	/* What Sync's thread found asking (a handheld asking is the handhelds'
	 * own question, syncd_incoming: not in the list) */
	for (i = 0; i < g.nfound && !found; i++) {
		if (!g.found[i].asks) continue;
		snprintf(id, in, "%s", g.found[i].id);
		snprintf(name, nn, "%s", g.found[i].name[0] ? g.found[i].name : "Syncthing");
		found = true;
	}
	UNLOCK();
	return found;
}

syncd_job syncd_away_accept(const char *id, const char *name)
{
	syncd_job j;

	LOCK();
	/* The player accepted it by name, after it reached this one */
	if (syncpeers_trust_add(g.trusted, sizeof g.trusted, id)) trust_save();
	j = job_put(JOB_ADD, id, name, NULL, true);
	UNLOCK();
	return j;
}

void syncd_away_dismiss(const char *id)
{
	LOCK();
	job_put(JOB_UNPEND, id, NULL, NULL, false);
	UNLOCK();
}

long syncd_engine_pid(void)
{
	long p;

	LOCK();
	p = alive() ? g.pid : 0;
	UNLOCK();
	return p;
}

bool syncd_ready(void)
{
	bool r;

	LOCK();
	r = g.run == SR_RUN && g.ready;
	UNLOCK();
	return r;
}

void syncd_quit(void)
{
	bool th, ev;

	LOCK();
	th = g.th_on;
	ev = g.ev_on;
	g.th_exit = true;
	pthread_cond_broadcast(&cv);
	UNLOCK();
	if (th) pthread_join(g.th, NULL);
	LOCK();
	g.th_on = false;
	/* Syncthing's stop ends the events' wait too (its connections close) */
	quit_locked();
	UNLOCK();
	if (ev) pthread_join(g.ev_th, NULL);
	g.ev_on = false;
}

/* ---- shots --------------------------------------------------------------- */

/* IDs that are no device's, for the made-up ones */
#define SHOT_SELF  "MFZWI3D-BONSGYC-YLTMRWG-C43ENR5-QXGZDMM-FZWI3DP-BONSGYY-LTMRWAD"
#define SHOT_BRICK "P56IOI7-MZJNU2Y-IQGDREY-DM2MGTI-MGL3BXN-PQ6W5BM-TBBZ4TJ-XZWICQ2"
#define SHOT_OTHER "I6KAH76-66SLLLB-5PFXSOA-UFJCDZC-YAOMLEK-CP2GB32-BV5RQST-3PSROAU"
#define SHOT_PC    "AIR6LPZ-7K4PTTV-UXQSMUU-CPQ5YWH-OEDFIIQ-JUG777G-2YQXXR5-YD6AWQR"
#define SHOT_NAS   "VK3ZQ2M-TD5RWXA-H7QJ4LC-BN2PYEO-6MFUGKS-ZW3QD7R-XC4AHVN-TPL2WQY"
#define SHOT_PHONE "Q4TGW7N-RJ2MPXE-5KZHCYA-DL3WQVS-N6BEUFR-7XTAJ2M-HQG5ZPC-WK3RENA"

static void shot_found(int i, const char *id, const char *name, const char *addr, bool asks)
{
	syncd_found *f = &g.found[i];

	memset(f, 0, sizeof *f);
	snprintf(f->id, sizeof f->id, "%s", id);
	snprintf(f->name, sizeof f->name, "%s", name);
	snprintf(f->addr, sizeof f->addr, "%s", addr);
	syncpair_short(id, f->short_id, sizeof f->short_id);
	f->asks = asks;
}

/* The other handheld the shots name: "Brick 0C11", or ZYPEROS_SHOT_SYNC_PEER's
 * name, for a shot of the same pairing on the other one */
static const char *shot_peer(void)
{
	const char *p = getenv("ZYPEROS_SHOT_SYNC_PEER");

	return p && *p ? p : "Brick 0C11";
}

void syncd_shot(const char *kind)
{
	long long now = now_s();

	g.shot = true;
	g.engine = true;
	g.on = strcmp(kind, "off") != 0;
	g.ready = strcmp(kind, "value-starting") && strcmp(kind, "value-failed") && strcmp(kind, "computer-starting") &&
	          strcmp(kind, "page-starting") && strcmp(kind, "page-failed");
	g.failed = !strcmp(kind, "value-failed") || !strcmp(kind, "page-failed");
	/* A card too full for it; a folder in error */
	g.nfs = 0;
	if (!strcmp(kind, "page-card-full") || !strcmp(kind, "value-card-full") || !strcmp(kind, "page-folder-error") ||
	    !strcmp(kind, "status-card-full") || !strcmp(kind, "status-card-full-unknown") ||
	    !strcmp(kind, "status-folder-error")) {
		fstate *fs = folder_state("zyperos-states");

		fs->error = true;
		snprintf(fs->why, sizeof fs->why, "%s", strstr(kind, "folder-error") ? "folder path missing"
		         : !strcmp(kind, "status-card-full-unknown") ? "insufficient space in folder"
		         : "insufficient space on disk for database (/mnt/SDCARD/.userdata/pixel2/sync/index-v2): "
		           "current 12.3 MB < required 64 MB");
	}
	/* A folder looked at for changes (the connected rows say Scanning) */
	if (!strcmp(kind, "devices-busy")) folder_state("zyperos-states")->scanning = true;
	g.run = !g.on ? SR_OFF : !strcmp(kind, "value-needs-wifi") ? SR_NEEDS_WIFI
	      : !strcmp(kind, "value-battery") ? SR_WAIT_BATTERY : !strcmp(kind, "value-hot") ? SR_WAIT_HEAT
	      : !strcmp(kind, "computer-wifi-off") ? SR_NO_NETWORK
	      : SR_RUN;
	g.mask = syncgroups_mask(db_dev());
	snprintf(g.my_id, sizeof g.my_id, "%s", SHOT_SELF);
	syncpair_short(g.my_id, g.my_short, sizeof g.my_short);
	g.ndev = 3;
	memset(g.dev, 0, sizeof g.dev);
	snprintf(g.dev[0].id, sizeof g.dev[0].id, "%s", SHOT_BRICK);
	snprintf(g.dev[0].name, sizeof g.dev[0].name, "%s", shot_peer());
	g.dev[0].connected = true;
	/* Connected with three saves still to go to it; Up to Date once none;
	 * one to send, and one and four to get on two more connected ones */
	g.dev[0].known = true;
	g.dev[0].to_send = !strcmp(kind, "devices-up-to-date") ? 0 : !strcmp(kind, "devices-one") ? 1 : 3;
	snprintf(g.dev[1].id, sizeof g.dev[1].id, "%s", SHOT_PC);
	snprintf(g.dev[1].name, sizeof g.dev[1].name, "Den PC");
	snprintf(g.dev[2].id, sizeof g.dev[2].id, "%s", SHOT_OTHER);
	snprintf(g.dev[2].name, sizeof g.dev[2].name, "Pixel 2 3B90");
	snprintf(g.dev[2].via, sizeof g.dev[2].via, "Den PC");
	g.dev[0].paired = g.dev[1].paired = g.dev[2].paired = true;
	g.dev[1].seen = now - 9 * 60;
	/* Den PC away three hours, the Pixel 2 met two days ago, the Brick up
	 * to date: when each was last seen */
	if (!strcmp(kind, "devices-away")) {
		g.dev[0].to_send = 0;
		g.dev[1].seen = now - 3 * 3600 - 300;
		g.dev[2].seen = now - 2 * 86400 - 3600;
	}
	/* Den PC gone a moment ago */
	if (!strcmp(kind, "devices-seen-now")) g.dev[1].seen = now - 20;
	if (!strcmp(kind, "devices-one")) {
		g.dev[1].connected = g.dev[1].known = g.dev[2].connected = g.dev[2].known = true;
		g.dev[1].to_get = 1;
		g.dev[2].to_get = 4;
	}
	g.nnear = 2;
	snprintf(g.near[0].id, sizeof g.near[0].id, "%s", SHOT_BRICK);
	snprintf(g.near[0].name, sizeof g.near[0].name, "%s", shot_peer());
	snprintf(g.near[1].id, sizeof g.near[1].id, "%s", SHOT_OTHER);
	snprintf(g.near[1].name, sizeof g.near[1].name, "Pixel 2 3B90");
	if (!strcmp(kind, "handheld-looking") || !strcmp(kind, "computer-looking")) {
		g.nnear = 0;
	}
	/* What Add a Phone or Computer finds: a computer asking already, by
	 * its name (one with a long name, which slides), and two only heard,
	 * by their address */
	g.nfound = 0;
	if (strcmp(kind, "computer-looking") && strcmp(kind, "computer-wifi-off") && strcmp(kind, "computer-starting")) {
		shot_found(0, SHOT_PC, "Den PC", "192.168.1.23", true);
		shot_found(1, SHOT_NAS, "", "192.168.1.40", false);
		shot_found(2, SHOT_PHONE, "Living Room Media Server and Backups", "192.168.1.61", true);
		g.nfound = 3;
	}
	snprintf(g.hub_id, sizeof g.hub_id, "%s", SHOT_PC);
	g.hub_state = !strcmp(kind, "computer-connected") ? SYNCD_HUB_CONNECTED
	            : !strcmp(kind, "computer-sharing") ? SYNCD_HUB_SHARING : SYNCD_HUB_WAITING;
	memset(&g.pair, 0, sizeof g.pair);
	memset(&g.in, 0, sizeof g.in);
	if (!strncmp(kind, "handheld-", 9) && strcmp(kind, "handheld-looking") && strcmp(kind, "handheld-list")) {
		snprintf(g.pair.id, sizeof g.pair.id, "%s", SHOT_BRICK);
		snprintf(g.pair.name, sizeof g.pair.name, "%s", shot_peer());
		g.pair.state = !strcmp(kind, "handheld-code") ? SYNCD_PAIR_ASKED
		             : !strcmp(kind, "handheld-waiting") ? SYNCD_PAIR_WAITING
		             : !strcmp(kind, "handheld-paired") ? SYNCD_PAIR_DONE : SYNCD_PAIR_REFUSED;
	}
	if (!strcmp(kind, "incoming") || !strcmp(kind, "incoming-waiting")) {
		g.in.on = g.in.seen = true;
		snprintf(g.in.id, sizeof g.in.id, "%s", SHOT_BRICK);
		snprintf(g.in.name, sizeof g.in.name, "%s", shot_peer());
		if (!strcmp(kind, "incoming-waiting")) {
			snprintf(g.pair.id, sizeof g.pair.id, "%s", SHOT_BRICK);
			snprintf(g.pair.name, sizeof g.pair.name, "%s", shot_peer());
			g.pair.state = SYNCD_PAIR_WAITING;
		}
	}
	g.shot_ask[0] = '\0';
	if (!strcmp(kind, "away-asks")) snprintf(g.shot_ask, sizeof g.shot_ask, "Den PC");
	/* The row's words in each state */
	syncstat_init(&g.st, now - 125);
	if (!strcmp(kind, "value-syncing")) {
		syncstat_peer_set(&g.st, SHOT_BRICK, true, now);
		syncstat_remote(&g.st, "zyperos-states", SHOT_BRICK, 6 * 1000000, 10 * 1000000, true, now);
	} else if (!strcmp(kind, "value-cut")) {
		syncstat_peer_set(&g.st, SHOT_BRICK, true, now);
		syncstat_remote(&g.st, "zyperos-states", SHOT_BRICK, 6 * 1000000, 10 * 1000000, true, now);
		syncstat_peer_set(&g.st, SHOT_BRICK, false, now);
	} else if (!strcmp(kind, "value-never")) {
		g.st.last_done = 0;
	} else if (!strcmp(kind, "value-now")) {
		g.st.last_done = now - 10;
	} else if (!strcmp(kind, "value-hours")) {
		g.st.last_done = now - 3 * 3600;
	} else if (!strcmp(kind, "value-days")) {
		g.st.last_done = now - 2 * 86400;
	} else if (!strcmp(kind, "value-up-to-date") || !strcmp(kind, "page-up-to-date")) {
		/* every paired device reached and matched at the last check */
		g.st.up = true;
		g.st.up_at = now - 20;
	} else if (!strcmp(kind, "value-away") || !strcmp(kind, "page-away")) {
		/* Den PC not reached for 3 h, the engine running long */
		snprintf(g.st.away, sizeof g.st.away, "Den PC");
		g.st.away_seen = now - 3 * 3600 - 300;
	}
	/* Sync Now pressed, its job not done yet: its row says so */
	g.now_job = 0;
	if (!strcmp(kind, "page-now")) {
		g.next_job = g.now_job = 1;
		g.done_job = 0;
	}
}
