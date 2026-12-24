/* SPDX-License-Identifier: GPL-3.0-only */
/* See card2_shelf.h. */
#include "card2_shelf.h"

#include "card2.h"
#include "card2lib.h"
#include "confirmq.h"
#include "db.h"
#include "dlq.h"
#include "ds/glyph.h"
#include "ds/pop.h"
#include "esmedia.h"
#include "i18n.h"
#include "macfiles.h"
#include "panel.h"
#include "pathat.h"
#include "place.h"
#include "shelfbuild.h"
#include "storage.h"
#include "taskhold.h"
#include "ui.h"
#include "uisound.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/statvfs.h>
#include <unistd.h>

/* What a listing is for, which says what its end says */
typedef enum {
	J_ASK,      /* a card not seen: the question, with its count */
	J_FIRST,    /* in at the start, a power-off's game waiting for it: that
	             * game's shelf alone, then all of them (J_READY) */
	J_READY,    /* in at the start: "Second card ready: 9 games joined" */
	J_BACK,     /* in again, used before: "Second card back: its games are in" */
	J_QUIET,    /* Use for Games turned on in Storage, which said so */
	J_REREAD,   /* after a Rescan: joined again only if it moved */
	J_VERIFY,   /* behind a kept listing shown at the start: nothing said, joined again only if it moved */
} job_why;

/* The listing's thread: one at a time */
static struct {
	SDL_Thread  *t;
	bool         on;          /* begun and not yet taken */
	SDL_atomic_t done;
	job_why      why;
	char         serial[40];
	char         root[LIB_PATH];
	char         tag[16], file[LIB_PATH];   /* J_FIRST's game */
	card2_listing got;
	bool         recheck;     /* the state moved while it ran */
	bool         lib_changed; /* the shelves changed after this read began (main thread only) */
} g_job;

/* The library's listing: the card whose games are on the shelves, by its
 * serial; "" for none */
static card2_listing g_lib;
static card2_lib g_st;        /* its card's serial, out, the slot empty since the start */
#define g_lib_serial g_st.serial
#define g_out g_st.out
static bool g_seen;           /* a second card's games joined since the start */
static bool g_started, g_reread;
static bool g_rest;           /* g_lib is J_FIRST's one shelf: the others are not read yet */
static bool g_went_back;      /* the start went back into the game a power-off left */
static unsigned g_gen_seen, g_use_seen;
static unsigned g_busy_since;
static bool g_posed_busy;

/* The question, waiting for its pass */
static struct {
	bool due;
	char serial[40];
	card2_listing got;
} g_ask;

static bool mounted(const card2_state *st)
{
	return st->state == CARD2_MOUNTED && st->serial[0];
}

static int job_run(void *unused)
{
	systems_cfg *s = calloc(1, sizeof *s);
	char path[CFG_STR * 2];

	(void)unused;
	snprintf(path, sizeof path, "%s/systems.cfg", P_ROOT);
	if (s && cfg_load_systems(path, s)) {
		if (g_job.why == J_FIRST) {
			int k = 0;

			while (k < s->count && strcmp(s->systems[k].tag, g_job.tag)) k++;
			if (k < s->count) s->systems[0] = s->systems[k];
			s->count = k < s->count;
		}
		/* Each system's folder as the system card's shelf reads it, where
		 * a game the second card has too is looked for */
		shelf_folders_apply(s);
		card2_listing_read(s, P_ROMS, g_job.root, &g_job.got);
		/* A card from EmulationStation's family names its games in its
		 * gamelist.xml: those names into the library under the card's own
		 * folders, before the join titles them, as a start does for the
		 * system card's (lib_check_import) */
		for (int i = 0; i < g_job.got.count; i++) {
			es_import_list got = { 0 };

			es_import(g_job.root, g_job.got.shelves[i].folder, &g_job.got.shelves[i].list, &got, NULL, NULL);
			es_import_free(&got);
		}
	}
	free(s);
#ifdef ZYPEROS_DESK
	/* The walk can hold the first finished read before it is published. */
	static bool gated;
	const char *gate = getenv("ZYPEROS_CARD2_READ_GATE");
	if (!gated && gate && *gate) {
		gated = true;
		fprintf(stderr, "card2: read waiting for the walk\n");
		FILE *f = fopen(gate, "r");
		if (f) {
			(void)fgetc(f);
			fclose(f);
		}
	}
#endif
	SDL_AtomicSet(&g_job.done, 1);
	return 0;
}

static void job_start(job_why why, const card2_state *st)
{
	if (g_job.on) {
		g_job.recheck = true;
		return;
	}
	memset(&g_job.got, 0, sizeof g_job.got);
	g_job.why = why;
	g_job.recheck = false;
	g_job.lib_changed = false;
	snprintf(g_job.serial, sizeof g_job.serial, "%s", st->serial);
	card2_games_root(card2_mount_path(), g_job.root, sizeof g_job.root);
	SDL_AtomicSet(&g_job.done, 0);
	g_job.on = true;
	g_job.t = SDL_CreateThread(job_run, "zyperos-card2", NULL);
	if (!g_job.t) job_run(NULL);
}

/* What stops the listing's use of the card before Eject or Flash Drive
 * takes it (card2_let_go): the thread's end waited for. A listing that ends
 * is a read of a directory or two; what it read is thrown away when the
 * state says the card left. */
static void let_go(void)
{
	if (g_job.t) {
		SDL_WaitThread(g_job.t, NULL);
		g_job.t = NULL;
	}
}

static void say(int mark, const char *text)
{
	ds_pop_say(mark, text, plat_now_ms());
	redraw_now();
}

void card2_unread_text(const card2_listing *l, char *out, size_t n)
{
	char names[3 * (LIB_NAME + 2)] = "";
	int k;

	out[0] = '\0';
	if (!l || l->unread_n <= 0) return;
	for (k = 0; k < l->unread_n && k < 3; k++) {
		char name[LIB_NAME];
		size_t at = strlen(names);

		/* "" is the games root itself, as a person reads it ("roms") */
		if (l->unread[k][0]) snprintf(name, sizeof name, "%s", l->unread[k]);
		else card2_root_shown(l->root, card2_mount_path(), name, sizeof name);
		snprintf(names + at, sizeof names - at, "%s%s", k ? ", " : "", name[0] ? name : "/");
	}
	if (l->unread_n > 3) snprintf(out, n, T(S_CARD2_POP_UNREAD_SOME), l->unread_n, names);
	else snprintf(out, n, TN(S_CARD2_POP_UNREAD, l->unread_n), l->unread_n, names);
}

void card2_facts_text(const char *fact, const card2_listing *l, bool put_in, char *out, size_t n)
{
	char unread[320];
	size_t at;

	card2_unread_text(l, unread, sizeof unread);
	snprintf(out, n, "%s", fact ? fact : "");
	at = strlen(out);
	if (unread[0]) snprintf(out + at, n - at, "%s%s", at ? "\n" : "", unread);
	at = strlen(out);
	if (put_in) snprintf(out + at, n - at, "%s%s", at ? "\n" : "", T(S_CARD2_POP_PUT_IN));
}

/* A pop-up of the card going in or its games joining: its fact, then the
 * folders the card could not read, then, for a card put in while the
 * handheld runs, to put it in with it off next time, each on a line of its
 * own (DESIGN.md "A second card") */
static void say_joined(const char *fact, const card2_listing *l)
{
	char text[768];

	card2_facts_text(fact, l, card2_put_in_take(&g_st), text, sizeof text);
	say(UI_GLYPH_CARD, text);
}

/* The second card's folders known by their systems (lib_folder_home): an
 * EmulationStation folder there ("gba") is its system's, for its covers'
 * collection and its ScreenScraper system, as the system card's are */
static void folders_also(app *a)
{
	lib_folder_also(NULL, NULL);
	for (int i = 0; i < g_lib.count; i++)
		for (int k = 0; k < a->sys.count; k++)
			if (!strcmp(a->sys.systems[k].tag, g_lib.shelves[i].tag))
				lib_folder_also(a->sys.systems[k].home, g_lib.shelves[i].folder);
}

/* A card whose games join the library is one ZyperOS uses: Spotlight's and
 * fseventsd's marks at its top (src/macfiles.h), so a Mac it goes into next
 * writes no index or log on it; on my R36S's stock card Spotlight's index
 * went onto clusters its damaged records called free, and the kernel then
 * refused the card. Never on a card whose games are not used: one kept for
 * another system is only read (DESIGN.md 11.77). A Mac's index already on
 * it stays: deleting it on a card whose records are wrong would free
 * clusters a game still holds. */
static void mark_card(void)
{
	int root = at_root(card2_mount_path()), made;

	if (root < 0) return;
	made = macfiles_mark(root);
	close(root);
	if (made > 0) fprintf(stderr, "card2: %d mark(s) against a Mac's index and log made at its top\n", made);
}

/* The key of the card in now, when it is the one whose games the library
 * holds (src/card2lib.h, the listing kept for the next launcher) */
static bool keep_key_now(card2_keep_key *k)
{
	const card2_state *st = card2_now();
	char path[CFG_STR * 2];

	if (!mounted(st) || !g_lib_serial[0] || strcmp(st->serial, g_lib_serial)) return false;
	snprintf(path, sizeof path, "%s/systems.cfg", P_ROOT);
	return card2_keep_key_of(st, path, k);
}

/* What the library holds of the card, kept for the next launcher of the
 * boot; what was kept dropped when there is nothing to keep */
static void keep_lib(void)
{
	card2_keep_key k;

	if (g_lib_serial[0] && !g_out && !g_rest && keep_key_now(&k)) {
		if (!card2_keep_save(card2_keep_path(), &k, &g_lib) && g_lib.unread_n == 0)
			fprintf(stderr, "card2: its listing could not be kept for the next start\n");
	} else {
		card2_keep_drop(card2_keep_path());
	}
}

/* The library's listing replaced by `got` (emptied), and the shelves built
 * again with its games; NULL for none, its games leaving */
static void hold_listing(app *a, card2_listing *got, const char *serial, bool already_kept)
{
	if (g_job.on) g_job.lib_changed = true;
	card2_lib_hold(NULL);
	card2_listing_free(&g_lib);
	g_lib_serial[0] = '\0';
	g_out = false;
	g_rest = false;
	if (got) {
		g_lib = *got;
		memset(got, 0, sizeof *got);
		snprintf(g_lib_serial, sizeof g_lib_serial, "%s", serial);
		card2_lib_hold(&g_lib);
		g_seen = true;
		mark_card();
	}
	if (!already_kept) keep_lib();
	/* after the shelves: a system of the second card's alone has its
	 * shelf from then on */
	shelves_card2_rebuild(a);
	folders_also(a);
}

static void hold(app *a, card2_listing *got, const char *serial)
{
	hold_listing(a, got, serial, false);
}

/* The card's games joined at the start, read or kept: the game a power-off
 * left, or the start's place, and "Second card ready" */
static void ready_joined(app *a, int n)
{
	char line[160];

	/* The game a power-off left, when it was on this card: back into
	 * it now, as the start would have (main.c launches it). Before the
	 * place: the game's shelf is where a resume leaves the home */
	if (playing_restore_joined(a)) {
		a->resume_menu = true;
	} else if (!g_went_back && place_restore_pending(a)) {
		/* The start's place, when its shelf is the second card's own */
		home_reset(&a->home, a->sys_cursor, a->sys.count, plat_now_ms());
		a->tint = a->sys.systems[a->sys_cursor].accent;
	}
	snprintf(line, sizeof line, TN(S_CARD2_POP_READY, n), n);
	say_joined(line, &g_lib);
}

static void job_start(job_why why, const card2_state *st);

/* At the start, the listing a launcher of the same boot kept of this very
 * mount: its games on the shelves at once, and the card read again behind
 * them (J_VERIFY). False when there is none to use. */
static bool ready_kept(app *a, const card2_state *st)
{
	card2_keep_key k;
	card2_listing got;
	char path[CFG_STR * 2];

	snprintf(path, sizeof path, "%s/systems.cfg", P_ROOT);
	if (!card2_keep_key_of(st, path, &k) || !card2_keep_load(card2_keep_path(), &k, &got)) return false;
	fprintf(stderr, "card2: %d games kept from this boot's last start of %s (seq %lu): on the shelves, "
	        "the card read again behind them\n", got.games, st->serial, st->seq);
	hold_listing(a, &got, st->serial, true);
	ready_joined(a, g_lib.games);
	job_start(J_VERIFY, st);
	return true;
}

static void state_moved(app *a);
static void pictures_again(app *a);

/* A listing done: joined, asked about, or thrown away when the card it read
 * is no longer the one in */
static void job_take(app *a)
{
	const card2_state *st = card2_now();
	bool recheck = g_job.recheck;
	card2_shelf *first;
	int n;

	if (!g_job.on || !SDL_AtomicGet(&g_job.done)) return;
	if (g_job.t) SDL_WaitThread(g_job.t, NULL);
	g_job.t = NULL;
	g_job.on = false;
	fprintf(stderr, "card2: %d games read in %u ms (%d on the system card too) from %s\n",
	        g_job.got.games, g_job.got.ms, g_job.got.both, g_job.root);
	if (!mounted(st) || strcmp(st->serial, g_job.serial)) {
		fprintf(stderr, "card2: the card left while it was read: its games are not joined\n");
		card2_listing_free(&g_job.got);
		state_moved(a);
		return;
	}
	/* The read and the shelf edit have separate owners. A read begun before
	 * Delete Game, Rename or unhide may contain the old files, even when its
	 * digest differs from the shelf's. Only a read begun after the edit can
	 * replace the shelf, including when the card is back or being rescanned. */
	if (g_job.why != J_ASK && card2_use(db_dev(), st->serial) != CARD2_USE_ON) {
		card2_listing_free(&g_job.got);
		return;
	}
	if (g_job.lib_changed) {
		fprintf(stderr, "card2: the shelf changed during the read: reading again\n");
		card2_listing_free(&g_job.got);
		job_start(g_job.why, st);
		g_job.recheck = recheck;
		return;
	}
	n = g_job.got.games;
	switch (g_job.why) {
	case J_ASK:
		card2_listing_free(&g_ask.got);
		g_ask.got = g_job.got;
		memset(&g_job.got, 0, sizeof g_job.got);
		snprintf(g_ask.serial, sizeof g_ask.serial, "%s", g_job.serial);
		g_ask.due = true;
		break;
	case J_REREAD:
	case J_BACK:
		/* The same card back, or read again: its games as they were, only
		 * no longer grey, unless they moved while it was out */
		if (g_lib_serial[0] && !strcmp(g_lib_serial, g_job.serial) &&
		    card2_listing_digest(&g_lib) == card2_listing_digest(&g_job.got)) {
			card2_listing_free(&g_job.got);
			g_out = false;
			keep_lib();
			pictures_again(a);
		} else {
			hold(a, &g_job.got, g_job.serial);
		}
		if (g_job.why == J_BACK) say_joined(T(S_CARD2_POP_BACK), &g_lib);
		break;
	case J_FIRST:
		/* The game a power-off left, when it was on this card: back into
		 * it before the rest of the card is read, which the pass after
		 * the game does. Not among them, or the player moved: the rest
		 * now, whose join says what became of the record */
		first = card2_listing_find(&g_job.got, g_job.tag);
		if (!first || lib_find_entry(&first->list, NULL, 0, g_job.file) < 0) {
			card2_listing_free(&g_job.got);
			job_start(J_READY, st);
			g_job.recheck = recheck;
			return;
		}
		/* One shelf of the card: not a listing to keep for the next start */
		hold_listing(a, &g_job.got, g_job.serial, true);
		g_rest = true;
		g_went_back = a->resume_menu = playing_restore_joined(a);
		break;
	case J_READY:
		hold(a, &g_job.got, g_job.serial);
		ready_joined(a, n);
		break;
	case J_QUIET:
		hold(a, &g_job.got, g_job.serial);
		break;
	case J_VERIFY:
		/* The kept listing, read again: nothing seen when it is the card
		 * as it is; its games as they are now when they moved meanwhile */
		if (g_lib_serial[0] && !strcmp(g_lib_serial, g_job.serial) && !g_out &&
		    card2_listing_digest(&g_lib) == card2_listing_digest(&g_job.got)) {
			card2_listing_free(&g_job.got);
		} else {
			fprintf(stderr, "card2: the kept listing differs from the card: its games as read now\n");
			hold(a, &g_job.got, g_job.serial);
		}
		break;
	}
	{
		static const char *const WHY[] = { "the question asked", "the shelf of the game left", "ready", "back",
		                                   "joined", "read again", "the kept listing checked" };

		fprintf(stderr, "card2: %s, %d games on the shelves\n", WHY[g_job.why], g_lib.games);
	}
	if (recheck) state_moved(a);
}

/* The state cardslot wrote, as it moved (card2_decide) */
static void state_moved(app *a)
{
	const card2_state *st = card2_now();

	for (;;) {
		card2_do d = card2_decide(&g_st, st, mounted(st) ? card2_use(db_dev(), st->serial) : CARD2_USE_UNASKED);

		if (!mounted(st) && g_ask.due) {
			/* the question waited for a card that is gone */
			g_ask.due = false;
			card2_listing_free(&g_ask.got);
		}
		if (mounted(st) && g_job.on && d != CARD2_DO_GREY) {
			g_job.recheck = true;
			return;
		}
		switch (d) {
		case CARD2_DO_REPAIR:
			g_out = true;
			fprintf(stderr, "card2: the card's repair begun: its %d games grey\n", g_lib.games);
			pictures_again(a);
			return;
		case CARD2_DO_MENDED:
			/* its folders that could not be read may be read now */
			job_start(J_REREAD, st);
			return;
		case CARD2_DO_GREY:
			g_out = true;
			fprintf(stderr, "card2: the card is out (state %d): its %d games grey\n", (int)st->state,
			        g_lib.games);
			pictures_again(a);
			say(UI_GLYPH_CARD_OUT, T(S_CARD2_POP_OUT));
			return;
		case CARD2_DO_DROP:
			fprintf(stderr, "card2: another card (%s): the last one's games leave\n", st->serial);
			hold(a, NULL, NULL);
			continue;
		case CARD2_DO_ASK:
			/* asked once: not again while its question waits for its pass */
			if (!(g_ask.due && !strcmp(g_ask.serial, st->serial))) job_start(J_ASK, st);
			return;
		case CARD2_DO_READY:
			if (ready_kept(a, st)) return;
			job_start(playing_waits(g_job.tag, sizeof g_job.tag, g_job.file, sizeof g_job.file)
			          ? J_FIRST : J_READY, st);
			return;
		case CARD2_DO_BACK:  job_start(J_BACK, st); return;
		case CARD2_DO_JOIN:  job_start(J_QUIET, st); return;
		case CARD2_DO_NOTHING:
			if (mounted(st) && !g_lib_serial[0] && card2_use(db_dev(), st->serial) == CARD2_USE_OFF) {
				fprintf(stderr, "card2: %s in, its games not used (Storage's Use for Games)\n", st->serial);
				/* nothing else is said of it: the one line, when it went
				 * in while the handheld ran */
				if (g_st.put_in) say_joined(NULL, NULL);
			}
			return;
		}
	}
}

/* Storage turned the card's Use for Games on or off: it said so itself */
static void use_moved(app *a)
{
	const card2_state *st = card2_now();

	switch (card2_decide_use(&g_st, st, mounted(st) ? card2_use(db_dev(), st->serial) : CARD2_USE_UNASKED)) {
	case CARD2_DO_JOIN:
		job_start(J_QUIET, st);
		break;
	case CARD2_DO_DROP:
		fprintf(stderr, "card2: Use for Games off: its %d games leave\n", g_lib.games);
		hold(a, NULL, NULL);
		break;
	default:
		break;
	}
}

/* The card's size as Storage heads its page: "256 GB" for a card of a
 * size sold, else to a tenth */
static void size_text(unsigned long long bytes, char *out, size_t n)
{
	unsigned long long sold = st_nominal(bytes);
	char num[32];

	if (sold != bytes || bytes % 1000000000ull == 0) {
		snprintf(num, sizeof num, "%llu", sold / 1000000000ull);
	} else {
		unsigned long long tenths = bytes / 100000000ull + (bytes % 100000000ull >= 50000000ull);

		snprintf(num, sizeof num, "%llu%s%llu", tenths / 10, T(S_MENU_DECIMAL_POINT), tenths % 10);
	}
	snprintf(out, n, T(S_SYSMENU_SIZE_GB), num);
}

void card2_ask_text(unsigned long long bytes, const char *kind, int count, const char *shown,
                    char *out, size_t n)
{
	char size[48], games[160];

	size_text(bytes, size, sizeof size);
	if (shown && shown[0]) snprintf(games, sizeof games, TN(S_CARD2_ASK_GAMES, count), count, shown);
	else snprintf(games, sizeof games, TN(S_CARD2_ASK_GAMES_TOP, count), count);
	/* Its words in the question's, which the panel wraps where it may:
	 * said whole to the host's check, as each of the question's two
	 * sentences is (confirm_show) */
	ui_fit_drawn(games);
	cq_text(CQ_CARD2_ASK, out, n, size, kind, games);
}

/* "256 GB · exFAT · 1019 games in roms/." and the question after it */
static void ask_text(const card2_state *st, const card2_listing *l, char *out, size_t n)
{
	char shown[LIB_PATH];

	card2_root_shown(l->root, card2_mount_path(), shown, sizeof shown);
	card2_ask_text(st->size, st->kind[0] ? st->kind : st->fs, l->games + l->both, shown, out, n);
}

static void ask(app *a)
{
	const card2_state *st = card2_now();
	char text[640], line[160];
	int answer;

	g_ask.due = false;
	if (!mounted(st) || strcmp(st->serial, g_ask.serial)) {
		card2_listing_free(&g_ask.got);
		return;
	}
	ask_text(st, &g_ask.got, text, sizeof text);
	answer = confirm_ask_ex(a, CQ_CARD2_ASK, text, NULL, NULL, NULL);
	if (answer == CQ_RIGHT) {
		int n = g_ask.got.games;

		card2_use_set(db_dev(), g_ask.serial, true);
		g_use_seen = card2_use_changes();
		fprintf(stderr, "card2: %s: Add Its Games\n", g_ask.serial);
		card2_follow();
		st = card2_now();
		if (mounted(st) && !strcmp(st->serial, g_ask.serial)) {
			hold(a, &g_ask.got, g_ask.serial);
			snprintf(line, sizeof line, TN(S_CARD2_POP_JOINED, n), n);
			say_joined(line, &g_lib);
		}
	} else if (answer == CQ_LEFT) {
		card2_use_set(db_dev(), g_ask.serial, false);
		g_use_seen = card2_use_changes();
		fprintf(stderr, "card2: %s: Not Now\n", g_ask.serial);
		say_joined(T(S_CARD2_POP_NOT_NOW), NULL);
	}
	card2_listing_free(&g_ask.got);
}

/* card2_offered, asked once: the system's file does not change while the
 * launcher runs, and the step asks every frame */
static bool offered(void)
{
	static int known = -1;

	if (known < 0) known = card2_offered();
	return known == 1;
}

void card2_shelf_step(app *a)
{
	if (!offered() || !a->running) return;
	if (!g_started) {
		g_started = true;
		card2_on_let_go(let_go);
		card2_watch();
		g_use_seen = card2_use_changes();
		card2_follow();
		g_gen_seen = card2_gen();
		state_moved(a);
	}
	card2_follow();
	job_take(a);
	if (card2_gen() != g_gen_seen) {
		g_gen_seen = card2_gen();
		state_moved(a);
	}
	if (card2_use_changes() != g_use_seen) {
		g_use_seen = card2_use_changes();
		use_moved(a);
	}
	if (g_reread && !g_job.on) {
		const card2_state *st = card2_now();

		g_reread = false;
		if (g_lib_serial[0] && !g_out && mounted(st) && !strcmp(st->serial, g_lib_serial))
			job_start(J_REREAD, st);
	}
	/* The game a power-off left is over, or was not gone back into: the rest
	 * of its card's games. Not beside the game's own start, which reads the
	 * same card */
	if (g_rest && !g_job.on && !a->resume_menu) {
		const card2_state *st = card2_now();

		if (!g_out && mounted(st) && !strcmp(st->serial, g_lib_serial)) job_start(J_READY, st);
	}
	if (g_ask.due && !g_job.on && a->running) ask(a);
	/* The card read, checked or repaired by cardslot while cardslot is
	 * there to finish it (card2_working), or its games listed on our own
	 * thread: Auto Off waits (src/taskhold.h). Said from here, the loop
	 * that follows the card's state, and not asked from every screen: the
	 * state is followed only here and on Storage, so asked over a menu it
	 * can be one read before the menu opened, and would hold that menu on
	 * for ever */
	if (g_job.on || card2_working(card2_now())) task_note(TASK_CARD2, plat_now_ms());
}

void card2_shelf_reread(void)
{
	g_reread = true;
}

bool card2_shelf_grey(const game_entry *g)
{
	return card2_grey(&g_st, g);
}

bool card2_shelf_deny(const game_entry *g)
{
	char line[160];

	if (!card2_shelf_grey(g)) return false;
	uisound_play(DS_SOUND_DENY);
	/* In its slot for the asked repair: nothing to put back */
	if (g_st.repairing) return true;
	snprintf(line, sizeof line, T(S_CARD2_POP_PUT_BACK), plat_slot2_name());
	say(UI_GLYPH_CARD_OUT, line);
	return true;
}

void card2_grey_surface(SDL_Surface *s)
{
	if (!s || SDL_LockSurface(s) != 0) return;
	for (int y = 0; y < s->h; y++) {
		Uint8 *row = (Uint8 *)s->pixels + (size_t)y * s->pitch;

		for (int x = 0; x < s->w; x++) {
			Uint32 *px = (Uint32 *)(row + (size_t)x * s->format->BytesPerPixel), c;
			Uint8 r, g, b, al, l;

			if (s->format->BytesPerPixel != 4) break;
			c = *px;
			SDL_GetRGBA(c, s->format, &r, &g, &b, &al);
			/* Rec. 601's weights, then at CARD2_GREY_LIGHT of its light */
			l = (Uint8)((r * 77u + g * 150u + b * 29u) / 256u * CARD2_GREY_LIGHT / 100u);
			*px = SDL_MapRGBA(s->format, l, l, l, al);
		}
	}
	SDL_UnlockSurface(s);
}

/* The shelves' pictures made again, grey or not, as the card left or came
 * back: each is made grey as it becomes a texture (card2_grey_surface) */
static void pictures_again(app *a)
{
	free_all_textures(a);
	redraw_now();
}

bool card2_shelf_busy(void)
{
	const card2_state *st = card2_now();
	bool busy;

	if (!offered()) return false;
	busy = g_posed_busy || g_job.on || st->state == CARD2_READING || st->state == CARD2_CHECKING ||
	       st->state == CARD2_REPAIRING;
	if (!busy) g_busy_since = 0;
	else if (!g_busy_since) g_busy_since = plat_now_ms() | 1;
	return busy;
}

int card2_shelf_pulse(unsigned now, unsigned *next)
{
	unsigned t = g_busy_since ? now - g_busy_since : 0;

	*next = 0;
	/* As the calculating dots: a step every STATUS_CARD2_STEP_MS for the
	 * first minute, then standing at full, so a long check does not keep
	 * the screen awake */
	if (!g_busy_since || t >= 60000u) return 0;
	*next = now + STATUS_CARD2_STEP_MS - t % STATUS_CARD2_STEP_MS;
	return (int)(t / STATUS_CARD2_STEP_MS % STATUS_CARD2_STEPS);
}

bool card2_shelf_seen(void)
{
	return offered() && g_seen;
}

int card2_shelf_join(const system_cfg *sc, game_list *l)
{
	return g_lib_serial[0] ? card2_join(card2_listing_find(&g_lib, sc->tag), l) : 0;
}

void card2_shelf_forget(const char *tag, const char *file)
{
	card2_shelf *sh = card2_listing_find(&g_lib, tag);
	int k;

	if (!sh || (k = lib_find_entry(&sh->list, NULL, 0, file)) < 0) return;
	memmove(&sh->list.items[k], &sh->list.items[k + 1],
	        (size_t)(sh->list.count - k - 1) * sizeof *sh->list.items);
	sh->list.count--;
	g_lib.games--;
	if (g_job.on) g_job.lib_changed = true;
	keep_lib();
}

bool card2_shelf_unhide(const char *tag, const char *file)
{
	bool back = g_lib_serial[0] && card2_unhide(&g_lib, tag, file);

	if (back) {
		if (g_job.on) g_job.lib_changed = true;
		keep_lib();
	}
	return back;
}

void card2_shelf_renamed(const char *tag, const char *file, const char *new_file,
                         const char *new_name)
{
	card2_shelf *sh = card2_listing_find(&g_lib, tag);
	int k;

	if (!sh || (k = lib_find_entry(&sh->list, NULL, 0, file)) < 0) return;
	snprintf(sh->list.items[k].file, sizeof sh->list.items[k].file, "%s", new_file);
	snprintf(sh->list.items[k].name, sizeof sh->list.items[k].name, "%s", new_name);
	if (g_job.on) g_job.lib_changed = true;
	keep_lib();
}

/* MENU > Downloads' part on the second card (src/dlcard2.h): the card
 * whose games are on the shelves, followed as the run goes */
static char g_dl_serial[sizeof g_lib_serial];
static unsigned g_dl_room_at;
static bool g_dl_room;

/* Still that card, in its slot, mounted, with room above the downloads'
 * floor (DLQ_FLOOR, looked at every DLQ_ROOM_MS as the queue looks at the
 * system card's) */
static bool dl_there(void)
{
	const card2_state *st;
	unsigned now = plat_now_ms();

	card2_follow();
	st = card2_now();
	if (!mounted(st) || strcmp(st->serial, g_dl_serial)) return false;
	if (!g_dl_room_at || now - g_dl_room_at >= DLQ_ROOM_MS) {
		struct statvfs v;
		bool room;

		g_dl_room_at = now | 1;
		room = statvfs(st->mount[0] ? st->mount : card2_mount_path(), &v) != 0 ||
		       (unsigned long long)v.f_bavail * v.f_frsize >= DLQ_FLOOR;
		if (!room && g_dl_room) fprintf(stderr, "card2: below the downloads' floor: their part on it ends\n");
		g_dl_room = room;
	}
	return g_dl_room;
}

bool card2_shelf_dl_in(void)
{
	const card2_state *st;

	if (!offered() || !g_lib_serial[0] || g_rest) return false;
	card2_follow();
	st = card2_now();
	if (!mounted(st) || strcmp(st->serial, g_lib_serial)) return false;
	for (int i = 0; i < g_lib.count; i++)
		if (g_lib.shelves[i].list.count > 0) return true;
	return false;
}

bool card2_shelf_dl(dl_card2 *out)
{
	memset(out, 0, sizeof *out);
	if (!card2_shelf_dl_in()) return false;
	for (int i = 0; i < g_lib.count && out->n < CFG_MAX_SYSTEMS; i++) {
		if (g_lib.shelves[i].list.count <= 0) continue;
		snprintf(out->s[out->n].tag, sizeof out->s[out->n].tag, "%s", g_lib.shelves[i].tag);
		snprintf(out->s[out->n].folder, sizeof out->s[out->n].folder, "%s", g_lib.shelves[i].folder);
		out->n++;
	}
	if (!out->n) return false;
	snprintf(out->root, sizeof out->root, "%s", g_lib.root);
	snprintf(out->sys_roms, sizeof out->sys_roms, "%s", P_ROMS);
	snprintf(g_dl_serial, sizeof g_dl_serial, "%s", g_lib_serial);
	g_dl_room_at = 0;
	g_dl_room = true;
	out->there = dl_there;
	return true;
}

const char *game_roms_root(const system_cfg *s, const game_entry *g)
{
	(void)s;
	return card2_game_root(P_ROMS, g && g->card);
}

const char *game_folder(const system_cfg *s, const game_entry *g)
{
	return card2_game_folder(s->tag, s->folder, g && g->card);
}

void card2_shelf_pose(bool seen, bool out, bool busy)
{
	g_seen = seen;
	g_out = out;
	g_posed_busy = busy;
	/* a card stood for, whose games are on the shelves */
	snprintf(g_lib_serial, sizeof g_lib_serial, "%s", seen ? "shot" : "");
}
