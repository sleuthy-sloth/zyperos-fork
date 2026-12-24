/* SPDX-License-Identifier: GPL-3.0-only */
/* See artscrape.h for where the rules came from and why they are these. */
#include <ctype.h>
#include <dirent.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#include <sys/stat.h>
#include <time.h>

#include "artscrape.h"
#include "card2io.h"
#include "artshrink.h"
#include "artsrc.h"
#include "mediafetch.h"
#include "config.h"
#include "db.h"
#include "dlcard2.h"
#include "fileio.h"
#include "i18n.h"
#include "library.h"
#include "monoclock.h"
#include "net.h"
#include "pminstall.h"
#include "sgdb.h"
#include "sgdbrun.h"
#include "ss.h"
#include "ssrun.h"

#define BASE "https://thumbnails.libretro.com"

/* libretro's covers' GitHub mirror, one repository a collection, named for
 * it with its spaces as underscores: the raw files, and the API's tree of
 * Named_Boxarts for the index. Asked when libretro's own host refuses: on
 * 2026-11-24 it answered 404 for every file and for every listing, while
 * the mirror had them. A run asks the mirror for a cover libretro refused
 * only until libretro has served one, and once the mirror has served one
 * libretro refused, asks only the mirror for the rest of the run, so a game
 * costs one request as before. */
#define MIRROR_RAW "https://raw.githubusercontent.com/libretro-thumbnails"
#define MIRROR_API "https://api.github.com/repos/libretro-thumbnails"

/* No-Intro's list for a collection, as libretro-database carries it: every dump
 * with its CRC32, under the name libretro files its covers by. Fetched when a
 * run needs it, like the index, rather than shipped. See the checksum pass. */
#define DAT_BASE "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/no-intro"

/* Composed paths and URLs get their own sizes rather than reusing LIB_PATH.
 *
 * A path here is a directory plus ".media" plus a ROM stem plus ".png", and a
 * URL is a host plus two encoded segments where encoding can triple a byte.
 * Sizing each from what actually goes in it is what stops the cross
 * compiler's -Wformat-truncation being a warning anybody has to learn to
 * ignore - and clang says nothing about any of this, so the device build is
 * the only place it shows up. */
#define NAME_MAX_   192
#define ARTPATH_MAX (LIB_PATH + NAME_MAX_ * 2 + 32)
#define ARTURL_MAX  (sizeof MIRROR_RAW + 384 + NAME_MAX_ * 3 + 64)

/* MEASURED, 2026-08-30, not guessed:
 *
 *     Nintendo - Nintendo Entertainment System   4.05 MB   13418 entries
 *     Nintendo - Super Nintendo Entertainment    0.97 MB    3676 entries
 *     Sega - Mega Drive - Genesis                0.62 MB    2355 entries
 *
 * The first version of this file said "a few hundred entries, the largest
 * measured was SNES at about 250KB" and sized the buffer at 512KB. Nothing
 * had been measured; the sentence was written as though it had. NES arrived
 * eight times over that, was truncated to its first eighth, and the match
 * rate fell from the tool's 97% to 72% - which looks exactly like libretro
 * not having the art.
 *
 * Eight megabytes because the largest real index is four and the collection
 * grows. Allocated only while the screen is open. */
#define INDEX_MAX (8 * 1024 * 1024)
#define ENTRIES_MAX 4096

/* The folder in systems.cfg, and what libretro calls the same machine.
 *
 * A table rather than a guess. The names are a catalog's, not a pattern:
 * nothing derives "Sega - Mega Drive - Genesis" from "Genesis". A folder
 * missing from here is REPORTED, not skipped quietly - systems.cfg gains
 * entries over time, and a system silently passed over looks exactly like a
 * system whose art is already complete. */
/* A shelf can map to MORE THAN ONE collection, because libretro files a
 * machine's disc games separately from its cartridges. TurboGrafx-16 is the
 * case that exposed it: the card had 27 games with no art and 23 of them were
 * sitting in "NEC - PC Engine CD - TurboGrafx-CD", 946 entries this scraper
 * had never looked at. Reported as missing art for months; it was a missing
 * lookup. Sega CD is the same shape.
 *
 * The second collection is only fetched if the first left something unmatched,
 * so a cartridge-only shelf costs exactly what it did before. */
static const struct { const char *folder, *remote, *remote2; } MAP[] = {
	{ "NES",              "Nintendo - Nintendo Entertainment System",
	                      "Nintendo - Family Computer Disk System" },
	{ "SNES",             "Nintendo - Super Nintendo Entertainment System", NULL },
	{ "Game Boy",         "Nintendo - Game Boy", NULL },
	{ "Game Boy Color",   "Nintendo - Game Boy Color", NULL },
	{ "Game Boy Advance", "Nintendo - Game Boy Advance", NULL },
	{ "Nintendo DS",      "Nintendo - Nintendo DS", NULL },
	{ "Genesis",          "Sega - Mega Drive - Genesis",
	                      "Sega - Mega-CD - Sega CD" },
	{ "Master System",    "Sega - Master System - Mark III", NULL },
	{ "Game Gear",        "Sega - Game Gear", NULL },
	{ "TurboGrafx-16",    "NEC - PC Engine - TurboGrafx 16",
	                      "NEC - PC Engine CD - TurboGrafx-CD" },
	/* Discs only, so one collection: the PlayStation had no cartridges. */
	{ "PlayStation",      "Sony - PlayStation", NULL },
	/* Two machines, two catalogs. The mono Pocket's art is NOT in the Color
	 * repo - checked, it 404s - which is the whole reason they are separate
	 * shelves rather than one mixed one. */
	{ "Neo Geo Pocket",       "SNK - Neo Geo Pocket", NULL },
	{ "Neo Geo Pocket Color", "SNK - Neo Geo Pocket Color", NULL },
	{ "Dreamcast",            "Sega - Dreamcast", NULL },
	{ "Atari 2600",           "Atari - 2600", NULL },
	{ "Atari 7800",           "Atari - 7800", NULL },
	/* libretro files Game & Watch under the wider name, beside Tiger and
	 * VTech handhelds, and names each one "Monkey (VTech, Time _ Fun)": the
	 * maker in the tag, which the normalization drops, so a ROGUE-named
	 * .mgw matches. */
	{ "Game & Watch",         "Handheld Electronic Game", NULL },
	/* Mapped, and this name match finds next to nothing there: a set is
	 * "ssf2" and its art is filed under "Super Street Fighter II - the new
	 * challengers (...)". tools/scrape-art.py looks each set's title up in
	 * libretro-database's FinalBurn Neo dat first; this port does not, so an
	 * arcade shelf's covers come from the host tool, ScreenScraper, or by
	 * hand, and the misses here are reported like any other. */
	{ "Arcade",               "FBNeo - Arcade Games", NULL },
	/* Neo Geo sets are named as Arcade's are ("mslug"), so the second
	 * collection, FBNeo's, is where this port finds the few it can: libretro's
	 * Neo Geo collection files them under their titles. scrape-art.py looks
	 * the title up first, as it does for Arcade. */
	{ "Neo Geo",              "SNK - Neo Geo", "FBNeo - Arcade Games" },
	{ "Sega CD",              "Sega - Mega-CD - Sega CD", NULL },
	{ "32X",                  "Sega - 32X", NULL },
	{ "Neo Geo CD",           "SNK - Neo Geo CD", NULL },
	/* ROGUE OS's other systems, 2026-11-04, under libretro's names for them.
	 * MAME, NAOMI and Atomiswave are sets named as Arcade's are, so this port
	 * finds few of them, as it finds few arcade sets. */
	{ "Atari 5200",           "Atari - 5200", NULL },
	{ "Vectrex",              "GCE - Vectrex", NULL },
	{ "MSX2",                 "Microsoft - MSX2", NULL },
	{ "Atari Lynx",           "Atari - Lynx", NULL },
	{ "3DO",                  "The 3DO Company - 3DO", NULL },
	{ "Virtual Boy",          "Nintendo - Virtual Boy", NULL },
	{ "Nintendo 64",          "Nintendo - Nintendo 64", NULL },
	{ "WonderSwan",           "Bandai - WonderSwan", NULL },
	{ "WonderSwan Color",     "Bandai - WonderSwan Color", NULL },
	{ "Pokemon Mini",         "Nintendo - Pokemon Mini", NULL },
	{ "MAME",                 "MAME", NULL },
	{ "NAOMI",                "Sega - Naomi", NULL },
	{ "Atomiswave",           "Atomiswave", NULL },
	/* ScummVM's games are folders, named by whoever copied them, where the
	 * collection's names carry the release ("Beneath a Steel Sky (v0.0288
	 * Floppy_DOS)"), so a folder finds its cover only when named that way. */
	{ "ScummVM",              "ScummVM", NULL },
	{ "Saturn",               "Sega - Saturn", NULL },
	/* The four of 2026-11-12, under libretro-thumbnails' names (each one's
	 * repository checked that day). Doom's are titled by the WAD's game
	 * ("Doom II - Hell on Earth"), so a doom2.wad finds its cover only
	 * when named that way. */
	{ "PSP",                  "Sony - PlayStation Portable", NULL },
	{ "ColecoVision",         "Coleco - ColecoVision", NULL },
	{ "Doom",                 "DOOM", NULL },
	{ "TIC-80",               "TIC-80", NULL },
	/* The SG-1000, 2026-11-15, its repository checked that day */
	{ "SG-1000",              "Sega - SG-1000", NULL },
	/* PICO-8 is not here: the thumbnail server has no collection for it
	 * (checked 2026-11-03), so its misses are reported as an unmapped
	 * folder. Covers come from ROGUE's images (tools/from-rogue.sh
	 * --covers), SteamGridDB (tools/scrape-sgdb.py) or by hand. */
};
#define MAP_N ((int)(sizeof MAP / sizeof MAP[0]))

/* The nth collection for a shelf, or NULL when it has no more. */
/* The nth collection for a shelf, or NULL when it has no more. By the
 * folder systems.cfg names: a shelf reading an EmulationStation folder
 * ("nds", src/library.h) is that system still. */
static const char *remote_nth(const char *folder, int n)
{
	char home[LIB_NAME];
	int i;

	lib_folder_home(folder, home, sizeof home);
	for (i = 0; i < MAP_N; i++)
		if (!strcmp(MAP[i].folder, home))
			return n == 0 ? MAP[i].remote : n == 1 ? MAP[i].remote2 : NULL;
	return NULL;
}

const char *art_lr_collection(const char *folder, int n)
{
	return remote_nth(folder, n);
}

static const char *remote_for(const char *folder)
{
	return remote_nth(folder, 0);
}

/* ---- the normalization, which is the whole matching rule ---------------- */

/* A title with every parenthesized tag removed, lowercased, and reduced to
 * single spaces between alphanumerics.
 *
 * Region, language, revision and dump tags are exactly what differs between
 * two catalogs of the same game, and they are never what distinguishes two
 * different games.
 *
 * This mirrors scrape-art.py's norm() EXACTLY, including where that is naive:
 *
 *     re.sub(r"\([^)]*\)", " ", s)
 *     re.sub(r"[^a-z0-9]+", " ", s.lower())
 *     " ".join(s.split())
 *
 * `\([^)]*\)` is not depth-aware and does not require a closing bracket to
 * exist. So "(a (b) c)" loses only "(a (b)" and leaves "c)", and an unclosed
 * "(tag" is left alone entirely and becomes "tag".
 *
 * The first version of this function tracked nesting and dropped everything
 * after an unmatched bracket - better behavior by any reading, and wrong.
 * The two sides have to reduce a title identically or a game that matched on
 * the host stops matching on the device, and the measured 97% is the Python's
 * number. tools/artscrape-check.c caught both on its first run. */
void art_norm(const char *in, char *out, size_t outn)
{
	size_t o = 0;
	bool sp = true;                 /* leading spaces are dropped */

	while (*in && o + 1 < outn) {
		unsigned char c = (unsigned char)*in;

		/* Only a bracket with a closer somewhere after it opens a tag, and
		 * the tag ends at the FIRST closer - not the balanced one. */
		if (c == '(') {
			const char *close = strchr(in, ')');

			if (close) {
				in = close + 1;
				if (!sp) { out[o++] = ' '; sp = true; }
				continue;
			}
		}

		in++;
		if (isalnum(c)) {
			out[o++] = (char)tolower(c);
			sp = false;
		} else if (!sp) {
			out[o++] = ' ';
			sp = true;
		}
	}
	while (o > 0 && out[o - 1] == ' ') o--;    /* and trailing ones */
	out[o] = '\0';
}

/* ---- choosing between candidates that normalize alike ------------------ */

#define TAG_MAX   24
#define TAGS_MAX  12

/* Two catalogs spell the same region differently. No-Intro says USA and
 * Europe; the TOSEC-style names libretro also carries say US and EU. Without
 * this, "Contra (1988-02)(Konami)(US)" shares nothing with "Contra (USA)" and
 * scores the same as the Japanese release. */
static const struct { const char *from, *to; } TAG_ALIAS[] = {
	{ "us",     "usa" },
	{ "eu",     "europe" },
	{ "jp",     "japan" },
	{ "world",  "usa" },        /* a World dump is the one a US card wants */
};

/* GoodTools' region codes, a letter a region and several run together: (U),
 * (J), (E), (UJE). Much of a card named before No-Intro looks like this, and
 * unread, a (U) game scored the US and Japanese covers alike and took
 * whichever came first: Vigilante (U) got Japan's box, 2026-10-05. Read only
 * from a tag of one to three of these letters and nothing else, and only once
 * TAG_ALIAS has passed on it, which already claims "us", "eu" and "jp". */
static const struct { char code; const char *region; } GOODTOOLS[] = {
	{ 'u', "usa" }, { 'j', "japan" }, { 'e', "europe" },
	{ 'w', "usa" },             /* World, as TAG_ALIAS reads it */
	{ 'k', "korea" },
};

static const char *goodtools_region(char code)
{
	size_t k;

	for (k = 0; k < sizeof GOODTOOLS / sizeof GOODTOOLS[0]; k++)
		if (GOODTOOLS[k].code == code) return GOODTOOLS[k].region;
	return NULL;
}

/* Tags likely to mean "not the release you have": prototypes, betas, and the
 * demo discs that share a title with the game. A candidate carrying one of
 * these is only picked when nothing else matched. */
static const char *TAG_BAD[] = {
	"beta", "proto", "prototype", "sample", "demo", "alpha", "hack", "unl",
};

/* Every parenthesized group in `s`, split on commas, lowercased. "Sonic (USA,
 * Europe, Brazil) (En)" gives usa, europe, brazil, en. */
static int name_tags(const char *s, char out[][TAG_MAX], int max)
{
	int n = 0;

	while (*s && n < max) {
		const char *e;
		size_t len;

		if (*s != '(') { s++; continue; }
		s++;
		e = strchr(s, ')');
		if (!e) break;
		while (s < e && n < max) {
			const char *c = s;
			size_t i, o = 0;

			while (c < e && *c != ',') c++;
			len = (size_t)(c - s);
			for (i = 0; i < len && o + 1 < TAG_MAX; i++) {
				unsigned char ch = (unsigned char)s[i];

				if (isalnum(ch)) out[n][o++] = (char)tolower(ch);
				else if (o && out[n][o - 1] != ' ') out[n][o++] = ' ';
			}
			while (o && out[n][o - 1] == ' ') o--;
			out[n][o] = '\0';
			if (o) {
				size_t k;
				bool aliased = false;

				for (k = 0; k < sizeof TAG_ALIAS / sizeof TAG_ALIAS[0]; k++)
					if (!strcmp(out[n], TAG_ALIAS[k].from)) {
						snprintf(out[n], TAG_MAX, "%s", TAG_ALIAS[k].to);
						aliased = true;
						break;
					}
				/* A GoodTools code becomes one tag a region it names. */
				if (!aliased && o <= 3) {
					char codes[4];

					snprintf(codes, sizeof codes, "%s", out[n]);
					for (k = 0; codes[k] && goodtools_region(codes[k]); k++) { }
					if (!codes[k]) {
						for (k = 0; codes[k] && n < max; k++)
							snprintf(out[n++], TAG_MAX, "%s", goodtools_region(codes[k]));
						s = c < e ? c + 1 : e;
						continue;
					}
				}
				n++;
			}
			s = c < e ? c + 1 : e;
		}
		s = e + 1;
	}
	return n;
}

int art_tag_score(const char *want, const char *cand)
{
	char w[TAGS_MAX][TAG_MAX], c[TAGS_MAX][TAG_MAX];
	int nw = name_tags(want, w, TAGS_MAX);
	int nc = name_tags(cand, c, TAGS_MAX);
	int i, j, score = 0;

	/* REGION HAS TO DOMINATE, and the weights are what make it. This is box
	 * art: what the box looks like is decided by which region pressed it, so
	 * a prototype of the right release still shows the right box while a
	 * different region shows a different one.
	 *
	 * The first version penalized a bad-dump tag by 8, enough to drop
	 * "Blaster Master (USA) (Beta)" below "Blaster Master (Japan) (Virtual
	 * Console)" - a Japanese box for a US card, chosen deliberately. The
	 * check caught it on its first run. A dump tag breaks ties inside a
	 * region now; it never flips one.
	 *
	 *     shared tag   +3     the region matched
	 *     stray tag    -1     it carries something we did not ask for
	 *     missing tag  -2     we asked for something it does not have
	 *     bad dump     -2     beta, proto, sample - on top of the stray
	 */
	for (i = 0; i < nc; i++) {
		bool shared = false;
		size_t k;

		for (j = 0; j < nw; j++)
			if (!strcmp(c[i], w[j])) { shared = true; break; }
		if (shared) { score += 3; continue; }
		score -= 1;

		for (k = 0; k < sizeof TAG_BAD / sizeof TAG_BAD[0]; k++)
			if (!strcmp(c[i], TAG_BAD[k])) { score -= 2; break; }
	}
	/* A tag we wanted and did not get costs more than a stray one, or an
	 * untagged "Contra" would beat "Contra (USA)" for a USA card. */
	for (j = 0; j < nw; j++) {
		bool shared = false;

		for (i = 0; i < nc; i++)
			if (!strcmp(c[i], w[j])) { shared = true; break; }
		if (!shared) score -= 2;
	}
	return score;
}

/* ---- percent-encoding a path segment ----------------------------------- */

/* For a URL, so spaces and the punctuation in "Sega - Mega Drive - Genesis"
 * survive. Unreserved characters pass; everything else is escaped, including
 * '/' - each of these is ONE segment, and a name containing a slash must not
 * become two. */
/* Moved to net.c when a second scraper needed it. Kept under the old name so
 * the call sites below read as they did. */
static void urlenc(const char *in, char *out, size_t outn)
{
	net_urlencode(in, out, outn);
}

static int hexval(int c)
{
	if (c >= '0' && c <= '9') return c - '0';
	if (c >= 'a' && c <= 'f') return c - 'a' + 10;
	if (c >= 'A' && c <= 'F') return c - 'A' + 10;
	return -1;
}

static void urldec(const char *in, char *out, size_t outn)
{
	size_t o = 0;

	while (*in && o + 1 < outn) {
		if (*in == '%' && hexval(in[1]) >= 0 && hexval(in[2]) >= 0) {
			out[o++] = (char)(hexval(in[1]) * 16 + hexval(in[2]));
			in += 3;
		} else {
			out[o++] = *in++;
		}
	}
	out[o] = '\0';
}

/* ---- state -------------------------------------------------------------- */

/* The whole index, held as it arrived.
 *
 * Two parallel arrays of decoded and normalized names used to sit beside this.
 * Once the real index sizes were known they would have been 13418 x 192 bytes
 * each - five megabytes of copies of strings already in the buffer, and an
 * entry cap that was the other half of the truncation bug. match() scans the
 * HTML instead: one pass per ROM, normalizing each candidate as it goes. That
 * is 13418 short normalizations per ROM on the worst system, which is
 * microseconds, and there is nothing left to overflow. */
static char   *g_html;
static int     g_nnames;      /* what the index held; for the message only */

/* The collection's No-Intro list, while its checksum pass runs, and whether
 * that pass has run for the collection in hand. */
static char   *g_dat;
static bool    g_crc_tried;

/* A console of the run: its folder under its card's games root. The system
 * card's consoles, then the second card's (src/dlcard2.h), each with the
 * system card's folder of its system (`key`: its switches) and where a copy
 * of one of its games the system card has too would be (`twin`, "" on the
 * system card) */
#define ART_ROWS (CFG_MAX_SYSTEMS * 2)
typedef struct {
	char folder[LIB_NAME];
	char exts[CFG_STR];
	char root[LIB_PATH];
	char key[CFG_STR];
	char twin[LIB_PATH];
	bool away;               /* on the second card */
} sysrow;
static sysrow  g_sys[ART_ROWS];
static int     g_nsys;
static char    g_romdir[LIB_PATH];
/* The second card asked for the next art_begin (art_card2), and the run's
 * own copy; its part left once `there` said no */
static dl_card2 g_card2_next, g_card2;
static bool    g_c2_gone;

/* Where the step machine is. Split this way because a request must not be
 * waited for: these are called from a screen's frame loop, which is also
 * where the power button is read, so anything that blocks for a timeout is a
 * device that has stopped answering its own power button. */
/* Three passes over a system, each only for what the one before it left, and
 * the order is the point.
 *
 *   P_TRY / P_TRY_WAIT     ask for <rom name>.png directly
 *   P_INDEX / P_INDEX_WAIT fetch the catalog, but only if something missed
 *   P_FUZZY / P_FUZZY_WAIT match the leftovers against it
 *   P_DAT / P_DAT_WAIT     fetch the collection's No-Intro list, if anything
 *                          is still unnamed
 *   P_CRC / P_CRC_WAIT     name those by their checksum, and match that name
 *
 * The checksum pass exists because a file's name can be one the catalog no
 * longer uses. Measured 2026-09-14 on the card: 67 games had no art under the
 * names they carry - every Neo Geo Pocket game among them - and libretro had a
 * cover for all 67 under a newer or fuller one. The CRC in a zip's header,
 * looked up in No-Intro's list, gives the name libretro uses for 29 of them.
 *
 * The index used to come first, always. It is what makes fuzzy matching
 * possible - you cannot normalize against a catalog you have not got - and
 * it is worth 97% against 83% for exact names alone. But 83% of the library
 * needs no catalog at all, and the NES index is four megabytes: adding one
 * game to a shelf downloaded four megabytes to learn a name it could have
 * simply asked for.
 *
 * So the direct request goes first and the catalog is the fallback. A first
 * run over an empty library costs the same as before plus a handful of 404s.
 * Adding a few games - the ordinary case, and the one Over The Hare makes
 * ordinary - usually costs no index at all. */
enum { P_SYSTEM, P_META, P_META_WAIT, P_ART_SYSTEM, P_SS, P_SS_WAIT, P_SS_LR_WAIT, P_TRY, P_TRY_WAIT,
       P_INDEX, P_INDEX_WAIT, P_FUZZY, P_FUZZY_WAIT, P_DAT, P_DAT_WAIT, P_CRC, P_CRC_WAIT, P_SGDB,
       P_SGDB_WAIT, P_DCOUNT, P_DSYSTEM };

/* ---- pass zero: ScreenScraper ------------------------------------------
 *
 * The order was settled, and Replace Box Art has followed it for one game
 * since 2026-09-16: ScreenScraper when the player has an account, libretro
 * when they do not and libretro again whenever they cannot answer.
 * This is that order over a whole shelf.
 *
 * It costs nothing when there is nothing to do, because P_SYSTEM has already
 * counted what is missing and skipped the system if the answer is none. A
 * cover it fetches lands at the same .media path libretro's would, so pass one
 * skips that game without a request - the two sources compose rather than
 * competing.
 *
 * It also brings the year and the synopsis, which libretro has none of. That
 * is the real reason it goes first rather than being a fallback: a cover
 * fetched from libretro is a cover, where one fetched here is a cover and a
 * row in the games table, and asking again later for text that was in hand
 * now would cost a second run over the whole card.
 *
 * WHEN IT STOPS, which is the part that had to be got right before a run over
 * 1,708 games could exist at all:
 *
 *   the day is spent      every reply states the account's own counters, so
 *                         the run reads what is left rather than discovering
 *                         it by being refused. Under SS_DAY_FLOOR it stops and
 *                         libretro finishes the job.
 *   "too many at once"    a 429, which is the server saying not now rather
 *                         than not this game. Waits SS_BUSY_WAIT and asks the
 *                         same game once more; refused twice, it stops.
 *   "not today", "closed" the server's own word that the day is spent (430,
 *                         431) or that it is closed to the account (401,
 *                         423): true of every game after this one, so it
 *                         stops at once (ss_run_refusal).
 *   no answer             twice in a row, as SteamGridDB's pass stops: each
 *                         one is a wait of up to SS_WAIT_S.
 *   anything else         that game is one they do not have. Ordinary, and the
 *                         run carries straight on to the next.
 *
 * The first two are different sentences to the same 429 status, which is why
 * the budget is read rather than inferred: a quota that is spent does not come
 * back in two seconds, and a client that retries it is hammering a server that
 * has already said no.
 *
 * "Not today", "closed" and no answer were "anything else" until 2026-11-13:
 * a run over a shelf the server refused asked every game on it, a refusal a
 * second or two each and a minute with no answer, before libretro was asked
 * about the first one - minutes with no art and a count that did not move
 * (Discord, 1.0.4, a TL-WN725N). */
#define SS_DAY_FLOOR 50    /* stop with this many of the day's requests left */
/* Seconds before a refused game is asked about again. Overridable only so the
 * check can pin the RULE - retry once, then stop - without spending the wait:
 * a suite that sleeps is a suite people stop running. */
#ifndef SS_BUSY_WAIT
#define SS_BUSY_WAIT  2
#endif
static int  g_phase;
static char g_pending[ARTPATH_MAX];       /* the image being fetched */
/* Where it goes: g_pending itself, or on the second card, where curl does
 * not write (it opens by a path and follows a link): the image comes to RAM
 * at g_pending and is copied on beside its place and renamed over it
 * (card2io_place), as a cover the game's Cover and Video page fetches */
static char g_img_dest[ARTPATH_MAX];
#ifndef ART_RAM
#define ART_RAM "/tmp/zyperos-art-cover.png"
#endif

/* ROMs still without art after the direct pass, as indices into g_roms. */
static int  g_retry[ENTRIES_MAX];
static int  g_nretry, g_qi;

/* What one collection could not name, carried to the next one. A game is only
 * counted missing once every collection for its shelf has been tried. */
static int  g_left[ENTRIES_MAX];
static int  g_nleft;
static int  g_rem;              /* which collection, 0 or 1 */

static int  g_si;               /* which system */
static int  g_ri;               /* which ROM inside it */
static bool g_running;

/* THE RUN'S TWO PARTS. Covers for every console first, then details -
 * names, years, synopses - for games that have a cover (P_META, asked of
 * ScreenScraper). The details went first on each console once, and on a
 * card of 8,800 games with covers from elsewhere that was "Fetching 0 /
 * 523" while names went by for minutes (2026-11-13): the covers are
 * what the player asked for. Each console's details are counted before the
 * part begins (P_DCOUNT), so it has a total of its own. */
static bool g_details;
static int  g_dcount[ART_ROWS];          /* each console's details to ask */
static int  g_dlooked0;                  /* dlooked as this console's began */

/* Progress by game (art_progress.looked): which of this console's games have
 * been looked at, how many it wanted, and the count as it began - so a
 * console passed over, or left early, still adds every game it wanted */
static unsigned char g_lk[ENTRIES_MAX];
static int  g_sys_want, g_looked0;

/* libretro's direct try made for a game right after ScreenScraper's miss
 * (P_SS_LR_WAIT), which the direct pass then does not make again */
static unsigned char g_lr_tried[ENTRIES_MAX];

/* A console's run of games ScreenScraper does not know (SS_UNKNOWN) and
 * whether the rest of it is libretro's: SS_SHELF_MISSES in a row and no
 * hit between them, and the console is one its catalog does not name
 * (loose files with their own names, homebrew, hacks). For this console in
 * this part of the run only; the next console asks again. */
#define SS_SHELF_MISSES 10
static int  g_ss_streak;
static bool g_ss_shelf_off;

/* ScreenScraper's recent "we do not know this game" for this console
 * (db_ss_misses_load), left alone for SS_MISS_DAYS: their catalog grows */
#define SS_MISS_DAYS 30
static db_titles g_miss;

static char g_roms[ENTRIES_MAX][NAME_MAX_];
/* The extension each stem came with, dot included, because ScreenScraper is
 * asked by the ROM's FILE name where libretro is asked by its stem. Rebuilding
 * it from the shelf's extension list would be a guess - a folder allows five
 * and a game carries one - and reopening the directory per game to look is a
 * readdir inside a frame. */
static char g_rext[ENTRIES_MAX][12];
static int  g_nroms;

/* The one game a replace is about, or "" for an ordinary run. See art_begin. */
static char g_only[NAME_MAX_];

/* The ScreenScraper pass, for this run only. `stop` is sticky: once the
 * account's day is spent or the server has refused twice, every remaining
 * system goes straight to libretro rather than asking again per shelf. */
static bool   g_ss_stop;
static bool   g_ss_retried;       /* this game already had its one retry */
static int    g_ss_quiet;         /* lookups in a row with no answer */
static time_t g_ss_until;         /* not before this, after a 429 */
/* A reason the run gives, as a string's ID (src/i18n.h), or NO_WHY: the
 * screen says it in the language that is on, and the log in English. */
#define NO_WHY (-1)
static int    g_ss_note = NO_WHY;
/* Use the launcher's scan for metadata-only work. Its full file key includes
 * disc folders and playlist selection; reconstructing that key from an art
 * stem would write a title the library cannot read. */
static game_list g_meta_games;
static int       g_meta_i;
static bool      g_meta_untitled;     /* the game asked about had no title */

/* EmulationStation's cover and video for a game (src/esmedia.h), asked
 * through the launcher (art_es_media): a game with one has a cover, and a
 * video, for every pass here. Unset, none. */
static bool (*g_es_cover)(const char *dir, const char *file, const char *stem);
static bool (*g_es_video)(const char *dir, const char *file, const char *stem);

void art_es_media(bool (*cover)(const char *dir, const char *file, const char *stem),
                  bool (*video)(const char *dir, const char *file, const char *stem))
{
	g_es_cover = cover;
	g_es_video = video;
}

/* A game with no cover of its own and EmulationStation's: not one to fetch
 * for. A replace (g_only) wants its game whatever it has, so a run asks
 * this only outside one. */
static bool es_cover_at(const char *dir, const char *stem, const char *ext);

/* A game whose console wants video snaps and has none for it yet: worth a
 * metadata lookup even when its cover and its title are both there, since
 * that lookup is what brings the snap (ss_run_videos). */
static bool snap_missing(const char *dir, const char *folder, const char *file, const char *stem)
{
	char p[ARTPATH_MAX];
	struct stat st;

	if (!ss_run_video_wanted(folder, file)) return false;
	if (g_es_video && g_es_video(dir, file, stem)) return false;
	if (snprintf(p, sizeof p, "%s/.media/%s.mp4", dir, stem) >= (int)sizeof p) return false;
	return card2io_stat(p, &st) != 0 || st.st_size == 0;
}

/* ---- the last pass: SteamGridDB ------------------------------------------
 *
 * For what every pass before it left on a shelf, when the player has given
 * the device a key (src/sgdb.h): the order tools/scrape-sgdb.py runs in on a
 * computer, after libretro's names, catalog, checksums and loose names, and
 * after ScreenScraper. Last, because a name search across every platform is
 * the least sure of the four, and the 0.85 it is held to is what keeps it
 * from handing a homebrew game a commercial game's cover.
 *
 * A shelf libretro has no collection for at all used to end at "not in the
 * table"; with a key, every game on it missing a cover is asked about here.
 *
 * It stops for the run, like ScreenScraper's pass: a refused key (no later
 * game will do better), "too many" twice, or no answer twice in a row. Every
 * system after that is left as libretro left it, and the run says why. */
#ifndef SGDB_BUSY_WAIT
#define SGDB_BUSY_WAIT 5   /* seconds before a game refused with 429 is asked again */
#endif
static int    g_sg[ENTRIES_MAX];
static int    g_nsg, g_sgi;
static bool   g_sg_stop, g_sg_retried;
static int    g_sg_quiet;          /* no answers in a row */
static time_t g_sg_until;
static int    g_sg_note = NO_WHY;
static int    g_sg_why = NO_WHY;   /* what libretro said about the shelf, said at its end */

static art_progress g_st;

/* ---- the log --------------------------------------------------------------
 *
 * Every request, what came back and how long it took, plus a line per system
 * and one for the run: a scrape that felt slow on a fresh card had nothing in
 * the log but the resizes, so there was nothing to measure it by.
 *
 * The check defines ART_QUIET. It runs whole scrapes against a stub, and the
 * stub's traffic would bury its own report. */
static long g_run_t0, g_sys_t0;
static int  g_sys_found0, g_sys_missing0;
static bool g_sys_on;                  /* a system's work has begun */
static char g_asked[NAME_MAX_];        /* the name the image in flight was asked by */

static void say(const char *fmt, ...)
{
#ifdef ART_QUIET
	(void)fmt;
#else
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
#endif
}

const char *art_answer(void)
{
	static char buf[64];

	if (net_async_http() == 0)
		snprintf(buf, sizeof buf, "no answer (curl %d), %d ms",
		         net_async_exit(), net_async_ms());
	else
		snprintf(buf, sizeof buf, "HTTP %d, %d ms",
		         net_async_http(), net_async_ms());
	return buf;
}

/* ---- reading the library ------------------------------------------------ */

/* Whether a file is a game by the shelf's extension list: the library's own
 * rule (lib_ext_allowed), commas or spaces and any case. This kept a rule of
 * its own once, commas only, so "nes sfc" showed a shelf of games and Box Art
 * found none of them to scrape. */
static bool ext_allowed(const char *name, const char *exts)
{
	const char *dot = strrchr(name, '.');

	return lib_ext_allowed(dot && dot[1] ? dot + 1 : NULL, exts);
}

/* The folders of games each ROM is kept in (src/shelfdir.h, 1.0.5): g_rdir
 * is 0 for the top of its system's folder, else 1 + its folder's place
 * here. Few on any card, so a table rather than a path a game. */
#define RDIRS_MAX 256
static char           g_rdirs[RDIRS_MAX][LIB_PATH];
static int            g_nrdirs;
static unsigned short g_rdir[ENTRIES_MAX];

/* The launch path of ROM `i` in its system's folder: its folder of games,
 * its stem and its extension, the key the shelf and the database know it by */
static void rom_file(int i, char *out, size_t n)
{
	if (g_rdir[i]) snprintf(out, n, "%s/%s%s", g_rdirs[g_rdir[i] - 1], g_roms[i], g_rext[i]);
	else snprintf(out, n, "%s%s", g_roms[i], g_rext[i]);
}

/* The ROM stems of one system's folder, and of the folders of games in it, as
 * the shelf lists them (lib_scan_listing): a game is a file the extension
 * list in systems.cfg takes, so `.media/`, dotfiles and a stray text file
 * are no games, which reported missing art for things that were never going
 * to have any. A disc set is a folder of its own and stays out, as it always
 * did here. On the second card, a game the system card has too (`twin`,
 * its folder there; NULL or "" for none) is that card's copy's, and no game
 * of this folder's (src/dlcard2.h). */
static void read_roms(const char *dir, const char *exts, const char *twin)
{
	char root[ARTPATH_MAX];
	const char *slash = strrchr(dir, '/');
	game_list l = { 0 };

	g_nroms = 0;
	g_nrdirs = 0;
	snprintf(root, sizeof root, "%.*s", slash ? (int)(slash - dir) : 1, slash ? dir : ".");
	if (!lib_scan_listing(root, slash ? slash + 1 : dir, exts, &l)) { lib_free(&l); return; }
	for (int k = 0; k < l.count && g_nroms < ENTRIES_MAX; k++) {
		const game_entry *e = &l.items[k];
		const char *own = e->file + (e->dir ? e->dir + 1 : 0), *dot;
		int d = 0;

		/* A disc set's own folder */
		if (strchr(own, '/')) continue;
		if (dl_card2_has_twin(twin, e->file)) continue;
		/* PortMaster's script on the Ports shelf has its own cover in
		 * every theme (src/pminstall.h, PM_COVER_LIGHT): no game of a
		 * scrape, which would fetch art the shelf never shows */
		if (!strcasecmp(own, PM_SCRIPT)) continue;
		/* A name cut short does not crash, it names a DIFFERENT file - so
		 * truncation is skipped rather than survived */
		dot = strrchr(own, '.');
		if (snprintf(g_roms[g_nroms], NAME_MAX_, "%.*s",
		             dot && dot != own ? (int)(dot - own) : (int)strlen(own), own) >= NAME_MAX_ ||
		    (dot && strlen(dot) >= sizeof g_rext[0]))
			continue;
		snprintf(g_rext[g_nroms], sizeof g_rext[0], "%s", dot && dot != own ? dot : "");
		if (e->dir) {
			for (d = 0; d < g_nrdirs; d++)
				if (!strncmp(g_rdirs[d], e->file, e->dir) && !g_rdirs[d][e->dir]) break;
			if (d == g_nrdirs) {
				if (g_nrdirs == RDIRS_MAX) continue;
				snprintf(g_rdirs[g_nrdirs++], LIB_PATH, "%.*s", (int)e->dir, e->file);
			}
			d++;
		}
		g_rdir[g_nroms] = (unsigned short)d;
		g_nroms++;
	}
	lib_free(&l);
}

/* art_rom_crc for ROM `i`, in the folder of games it is kept in */
static bool art_rom_crc_at(const char *dir, int i, const char *exts, uint32_t *crc)
{
	char stem[LIB_PATH];

	if (!g_rdir[i]) return art_rom_crc(dir, g_roms[i], exts, crc);
	snprintf(stem, sizeof stem, "%s/%s", g_rdirs[g_rdir[i] - 1], g_roms[i]);
	return art_rom_crc(dir, stem, exts, crc);
}

/* ---- the index ---------------------------------------------------------- */

/* Every .png href in one directory listing.
 *
 * A scan for `href="..."` ending in .png rather than an HTML parse, which is
 * what the Python does and is all this needs: the page is a generated file
 * listing, not a document. */
#ifndef INDEX_TMP
#define INDEX_TMP "/tmp/zyperos-artindex"
#endif

/* Where the run's covers and indexes come from (MIRROR_RAW above) */
static bool g_lr_good;     /* libretro's own host served a cover this run */
static bool g_lr_dead;     /* it refused one the mirror then had: mirror only */
static bool g_index_mirror;   /* the index in flight is the mirror's tree */

/* A collection's repository on the mirror: its name, spaces as underscores,
 * encoded for a path */
static void mirror_repo(const char *remote, char *out, size_t n)
{
	char repo[256];
	size_t i;

	snprintf(repo, sizeof repo, "%s", remote);
	for (i = 0; repo[i]; i++)
		if (repo[i] == ' ') repo[i] = '_';
	urlenc(repo, out, n);
}

static bool start_index_at(const char *remote, bool mirror)
{
	char url[ARTURL_MAX], enc[384];

	g_index_mirror = mirror;
	if (mirror) {
		/* One request for the folder's whole listing: the tree of
		 * master:Named_Boxarts, not the repository's, which is three folders
		 * and past what the API sends for the biggest */
		mirror_repo(remote, enc, sizeof enc);
		snprintf(url, sizeof url, MIRROR_API "/%s/git/trees/master:Named_Boxarts", enc);
	} else {
		urlenc(remote, enc, sizeof enc);
		snprintf(url, sizeof url, BASE "/%s/Named_Boxarts/", enc);
	}
	return net_get_async(url, INDEX_TMP, 60);
}

static bool start_index(const char *remote)
{
	return start_index_at(remote, g_lr_dead);
}

/* The mirror's tree (JSON) as libretro's listing has it, in place: an
 * href="name" for each entry's "path", with only '%' and '"' encoded (the
 * matcher decodes), so the rest reads one listing. A link (mode 120000) is
 * left out: its raw file is the name of another cover, whose own entry is
 * there. Each entry's JSON is far longer than its href (a sha and a URL),
 * so the write never passes the read; checked anyway. */
static void tree_to_hrefs(char *buf)
{
	char *r = buf, *w = buf;

	while ((r = strstr(r, "\"path\""))) {
		char name[NAME_MAX_ * 2], *end, *close;
		size_t o = 0, i, need;
		bool link;

		r = strchr(r + 6, '"');
		if (!r) break;
		for (r++; *r && *r != '"'; r++) {
			char c = *r;

			if (c == '\\' && r[1]) {
				r++;
				c = *r == 'n' ? '\n' : *r == 't' ? '\t' : *r;
				/* \uXXXX is a control character or one GitHub would send
				 * as UTF-8 itself: dropped, which makes the name match
				 * nothing rather than something else */
				if (*r == 'u') {
					for (i = 0; i < 4 && r[1]; i++) r++;
					continue;
				}
			}
			if (o + 1 < sizeof name) name[o++] = c;
		}
		name[o] = '\0';
		if (!*r) break;
		end = r + 1;
		close = strchr(end, '}');
		link = false;
		if (close && (r = strstr(end, "\"mode\"")) && r < close && (r = strchr(r + 6, '"')))
			link = !strncmp(r, "\"120000\"", 8);
		r = close ? close : end;
		if (link || o < 5 || strcmp(name + o - 4, ".png")) continue;
		for (i = 0, need = 9; i < o; i++) need += name[i] == '%' || name[i] == '"' ? 3 : 1;
		if (w + need > end) break;
		memcpy(w, "href=\"", 6);
		w += 6;
		for (i = 0; i < o; i++) {
			if (name[i] == '%')      { memcpy(w, "%25", 3); w += 3; }
			else if (name[i] == '"') { memcpy(w, "%22", 3); w += 3; }
			else *w++ = name[i];
		}
		*w++ = '"';
		*w++ = '\n';
	}
	*w = '\0';
}

/* Every .png href in one directory listing.
 *
 * A scan for `href="..."` ending in .png rather than an HTML parse, which is
 * what the Python does and is all this needs: the page is a generated file
 * listing, not a document. */
static bool parse_index(void)
{
	FILE *f = fopen(INDEX_TMP, "rb");
	const char *p;
	size_t n;

	g_nnames = 0;
	if (!f) return false;
	n = fread(g_html, 1, INDEX_MAX - 1, f);
	fclose(f);
	remove(INDEX_TMP);
	g_html[n] = '\0';
	if (g_index_mirror) tree_to_hrefs(g_html);

	/* A full buffer means the index outgrew it and the tail is missing, which
	 * shows up as games libretro "does not have". Refuse, rather than match
	 * against a fraction of the catalog and report the difference as
	 * missing art. */
	if (n >= INDEX_MAX - 1) return false;

	for (p = g_html; (p = strstr(p, "href=\"")); ) {
		const char *q;

		p += 6;
		q = strchr(p, '"');
		if (!q) break;
		if (q - p >= 5 && !strncmp(q - 4, ".png", 4)) g_nnames++;
	}
	return g_nnames > 0;
}

/* Exact filename first, then normalized. In that order because an exact hit is
 * unambiguous and a normalized one can collide - two dumps of the same game
 * normalize alike, and the first is as good an answer as any.
 *
 * One pass over the index per ROM, decoding and normalizing candidates as it
 * goes. `out` takes the winning name exactly as libretro spells it, because
 * that is what the download URL needs. */
/* One catalog name weighed against the ROM: true for an exact hit, which ends
 * the search; a normalized one is kept in `out` if it scores best so far. The
 * rule both index forms share - libretro's listing page here, a list of names
 * from the web page in art_match_list - so there is one copy of it. */
static bool consider(const char *base, const char *nb, const char *cand,
                     char *out, size_t outn, bool *have_norm, int *best)
{
	char cnorm[NAME_MAX_];

	if (!strcmp(cand, base)) {                      /* exact: nothing beats it */
		snprintf(out, outn, "%s", cand);
		return true;
	}
	if (nb[0]) {
		art_norm(cand, cnorm, sizeof cnorm);
		if (!strcmp(cnorm, nb)) {
			/* Several entries normalize alike - 1703 of NES's 13418 - and
			 * taking the first meant taking whichever sorted first, which
			 * is a Japanese release as often as not. Score them on how
			 * well their region and language tags overlap the card's. */
			int sc = art_tag_score(base, cand);

			if (!*have_norm || sc > *best) {
				*best = sc;
				snprintf(out, outn, "%s", cand);
				*have_norm = true;
			}
		}
	}
	return false;
}

static bool match_in(const char *html, const char *base, char *out, size_t outn)
{
	char nb[NAME_MAX_], cand[NAME_MAX_];
	const char *p;
	bool have_norm = false;
	int best = 0;

	art_norm(base, nb, sizeof nb);

	for (p = html; p && (p = strstr(p, "href=\"")); ) {
		const char *q;
		size_t len;
		char raw[NAME_MAX_ * 2];

		p += 6;
		q = strchr(p, '"');
		if (!q) break;
		len = (size_t)(q - p);
		if (len < 5 || len >= sizeof raw) continue;
		if (strncmp(q - 4, ".png", 4) != 0) continue;

		snprintf(raw, sizeof raw, "%.*s", (int)(len - 4), p);   /* drop .png */
		urldec(raw, cand, sizeof cand);
		if (consider(base, nb, cand, out, outn, &have_norm, &best)) return true;
	}
	return have_norm;
}

/* ---- the loose pass ------------------------------------------------------
 *
 * The last try, only for a game the exact, normalized and checksum passes all
 * missed, so what they match is unchanged. art_norm stays the Python's rule;
 * this reads past what separates the naming conventions instead:
 *
 *   GoodTools' [...] flags   [!] [c] [a1] [b1] [T+Eng], dropped like (...)
 *   "The"                    first or last: The Legend of Zelda is Legend
 *                            of Zelda, The
 *   "&" and "and"            libretro files & as _, so Sonic & Knuckles and
 *                            Sonic and Knuckles both lose the word
 *   accents                  Pokémon is Pokemon, where art_norm drops the
 *                            letter and splits the word
 *
 * Eric's ask, 2026-10-05. Measured on the GKD Pixel 2's card the same day:
 * see tools/artscrape-check.c. */

/* A Latin letter for an accented one, UTF-8 Latin-1 range (C3 xx), or 0. */
static char unaccent(unsigned char b)
{
	static const char MAP[65] =
		"AAAAAAACEEEEIIII" "DNOOOOOxOUUUUYTs"
		"aaaaaaaceeeeiiii" "dnooooo/ouuuuyty";

	return b >= 0x80 && b <= 0xBF ? MAP[b - 0x80] : 0;
}

void art_norm_loose(const char *in, char *out, size_t outn)
{
	char flat[NAME_MAX_ * 2], words[NAME_MAX_];
	size_t o = 0, w = 0;
	int depth = 0;
	char *tok, *save, *first = NULL, *last = NULL, *v[64];
	int nv = 0, i;

	/* Tags out, both kinds, accents folded, & to a space. And a "The" that
	 * opens a subtitle: No-Intro writes SNK vs. Capcom - The Match of the
	 * Millennium where a card has SNK Vs Capcom - Match of The Millennium
	 * (2026-10-05); "the" first or last is dropped below, once the " - " that
	 * marks a subtitle is gone. */
	for (; *in && o + 1 < sizeof flat; in++) {
		unsigned char c = (unsigned char)*in;

		if (!depth && !strncmp(in, " - ", 3) && !strncasecmp(in + 3, "the ", 4)) {
			flat[o++] = ' ';
			in += 6;                                   /* past " - the" */
			continue;
		}

		if (c == '(' || c == '[') { depth++; continue; }
		if ((c == ')' || c == ']') && depth) { depth--; flat[o++] = ' '; continue; }
		if (depth) continue;
		if (c == 0xC3 && in[1] && unaccent((unsigned char)in[1])) {
			unsigned char u = (unsigned char)unaccent((unsigned char)*++in);

			flat[o++] = isalnum(u) ? (char)tolower(u) : ' ';
			continue;
		}
		flat[o++] = isalnum(c) ? (char)tolower(c) : ' ';
	}
	flat[o] = '\0';

	/* "and" anywhere, "the" first or last. */
	for (tok = strtok_r(flat, " ", &save); tok && nv < 64; tok = strtok_r(NULL, " ", &save))
		if (strcmp(tok, "and")) v[nv++] = tok;
	if (nv > 1 && !strcmp(v[0], "the")) first = v[0];
	if (nv > 1 && !strcmp(v[nv - 1], "the")) last = v[nv - 1];
	for (i = 0; i < nv; i++) {
		size_t len = strlen(v[i]);

		if (v[i] == first || v[i] == last) continue;
		if (w + len + 2 > sizeof words) break;
		if (w) words[w++] = ' ';
		memcpy(words + w, v[i], len);
		w += len;
	}
	words[w] = '\0';
	snprintf(out, outn, "%s", words);
}

/* consider(), loosely: a hit is kept if its tags score best so far. */
static void consider_loose(const char *base, const char *lb, const char *cand,
                           char *out, size_t outn, bool *have, int *best)
{
	char cl[NAME_MAX_];
	int sc;

	art_norm_loose(cand, cl, sizeof cl);
	if (!lb[0] || strcmp(cl, lb)) return;
	sc = art_tag_score(base, cand);
	if (!*have || sc > *best) {
		*best = sc;
		snprintf(out, outn, "%s", cand);
		*have = true;
	}
}

/* The loose pass against libretro's listing page, as match() reads it. */
static bool match_loose_in(const char *html, const char *base, char *out, size_t outn)
{
	char lb[NAME_MAX_], cand[NAME_MAX_];
	const char *p;
	bool have = false;
	int best = 0;

	art_norm_loose(base, lb, sizeof lb);
	for (p = html; p && (p = strstr(p, "href=\"")); ) {
		const char *q;
		size_t len;
		char raw[NAME_MAX_ * 2];

		p += 6;
		q = strchr(p, '"');
		if (!q) break;
		len = (size_t)(q - p);
		if (len < 5 || len >= sizeof raw) continue;
		if (strncmp(q - 4, ".png", 4) != 0) continue;
		snprintf(raw, sizeof raw, "%.*s", (int)(len - 4), p);
		urldec(raw, cand, sizeof cand);
		consider_loose(base, lb, cand, out, outn, &have, &best);
	}
	return have;
}

static bool match(const char *base, char *out, size_t outn)
{
	return match_in(g_html, base, out, outn);
}

static bool match_loose(const char *base, char *out, size_t outn)
{
	return match_loose_in(g_html, base, out, outn);
}

bool art_match_index(const char *html, const char *base, char *out, size_t outn)
{
	return match_in(html, base, out, outn) || match_loose_in(html, base, out, outn);
}

bool art_lr_url(const char *collection, const char *kind, const char *name,
                char *out, size_t n)
{
	char er[384], en[NAME_MAX_ * 3 + 1];
	int len;

	if (!out || !n) return false;
	out[0] = '\0';
	if (!collection || !kind || !name || !name[0] || strlen(name) >= NAME_MAX_) return false;
	urlenc(collection, er, sizeof er);
	urlenc(name, en, sizeof en);
	len = snprintf(out, n, BASE "/%s/%s/%s.png", er, kind, en);
	if (len < 0 || (size_t)len >= n) { out[0] = '\0'; return false; }
	return true;
}

bool art_lr_index_url(const char *collection, char *out, size_t n)
{
	char er[384];
	int len;

	if (!out || !n) return false;
	out[0] = '\0';
	if (!collection) return false;
	urlenc(collection, er, sizeof er);
	len = snprintf(out, n, BASE "/%s/Named_Boxarts/", er);
	if (len < 0 || (size_t)len >= n) { out[0] = '\0'; return false; }
	return true;
}

bool art_match_loose(const char *base, const char *names, char *out, size_t outn)
{
	char lb[NAME_MAX_], cand[NAME_MAX_];
	const char *p, *eol;
	bool have = false;
	int best = 0;

	art_norm_loose(base, lb, sizeof lb);
	for (p = names; *p; p = *eol ? eol + 1 : eol) {
		size_t len;

		eol = strchr(p, '\n');
		if (!eol) eol = p + strlen(p);
		len = (size_t)(eol - p);
		if (len && p[len - 1] == '\r') len--;
		if (!len || len >= sizeof cand) continue;
		memcpy(cand, p, len);
		cand[len] = '\0';
		consider_loose(base, lb, cand, out, outn, &have, &best);
	}
	return have;
}

/* ---- the subtitle rule ---------------------------------------------------
 *
 * The very last try, after the loose pass: a card title with no subtitle
 * matching a catalog title that adds one. libretro files the Neo Geo Pocket's
 * games under No-Intro's full names - Baseball Stars - Pocket Sports Series
 * (Japan, Europe) (En,Ja) - where a card carries Baseball Stars (World), and
 * three of the GKD Pixel 2 card's seven were found no other way (Eric's ask,
 * 2026-10-05).
 *
 * Only when every catalog title it fits is the SAME game, its title and
 * subtitle alike, differing only in tags: Mega Man fits Mega Man - Dr. Wily's
 * Revenge and Mega Man - Xtreme, two games, and matches neither. A wrong cover
 * is worse than none. What it cannot rule out is a catalog that has only a
 * different game under the same main title, which is why it is last. */

/* A title without its tags, and whether it has a subtitle there: a " - "
 * before the first "(" or "[". */
static size_t title_len(const char *s)
{
	const char *tag = strpbrk(s, "([");

	return tag ? (size_t)(tag - s) : strlen(s);
}

static const char *subtitle_at(const char *s)
{
	const char *sub = strstr(s, " - ");

	return sub && (size_t)(sub - s) < title_len(s) ? sub : NULL;
}

bool art_match_subtitle(const char *base, const char *names, char *out, size_t outn)
{
	char lb[NAME_MAX_], cand[NAME_MAX_], part[NAME_MAX_], cl[NAME_MAX_];
	char game[NAME_MAX_] = "";
	const char *p, *eol, *sub;
	bool have = false;
	int best = 0;

	if (subtitle_at(base)) return false;
	art_norm_loose(base, lb, sizeof lb);
	if (!lb[0]) return false;
	for (p = names; *p; p = *eol ? eol + 1 : eol) {
		size_t len;
		int sc;

		eol = strchr(p, '\n');
		if (!eol) eol = p + strlen(p);
		len = (size_t)(eol - p);
		if (len && p[len - 1] == '\r') len--;
		if (!len || len >= sizeof cand) continue;
		memcpy(cand, p, len);
		cand[len] = '\0';
		if (!(sub = subtitle_at(cand))) continue;

		snprintf(part, sizeof part, "%.*s", (int)(sub - cand), cand);
		art_norm_loose(part, cl, sizeof cl);
		if (strcmp(cl, lb)) continue;
		/* The whole title, subtitle and all, untagged: which game it is. */
		snprintf(part, sizeof part, "%.*s", (int)title_len(cand), cand);
		art_norm_loose(part, cl, sizeof cl);
		if (!game[0]) snprintf(game, sizeof game, "%s", cl);
		else if (strcmp(game, cl)) return false;          /* two games: neither */
		sc = art_tag_score(base, cand);
		if (!have || sc > best) {
			best = sc;
			snprintf(out, outn, "%s", cand);
			have = true;
		}
	}
	return have;
}

bool art_match_list(const char *base, const char *names, char *out, size_t outn)
{
	char nb[NAME_MAX_], cand[NAME_MAX_];
	const char *p, *eol;
	bool have_norm = false;
	int best = 0;

	art_norm(base, nb, sizeof nb);
	for (p = names; *p; p = *eol ? eol + 1 : eol) {
		size_t len;

		eol = strchr(p, '\n');
		if (!eol) eol = p + strlen(p);
		len = (size_t)(eol - p);
		if (len && p[len - 1] == '\r') len--;
		if (!len || len >= sizeof cand) continue;
		memcpy(cand, p, len);
		cand[len] = '\0';
		if (consider(base, nb, cand, out, outn, &have_norm, &best)) return true;
	}
	return have_norm;
}

const char *art_collection(const char *folder, int n)
{
	return remote_nth(folder, n);
}

/* Whether there is a cover at `path`: a file that starts as a PNG or a JPEG
 * does. Not merely one that is there - libretro's GitHub mirror stores a
 * duplicate cover as a symbolic link, and its raw files answer with the link's
 * text, the name of the file it points at. Four of those landed as "covers"
 * on 2026-10-05 and, counted as present, were never fetched again. */
bool art_is_cover(const char *path)
{
	unsigned char head[4];
	/* on the second card never through a link or a FIFO (src/card2io.h) */
	FILE *f = card2io_fopen(path, "rb");
	size_t n;

	if (!f) return false;
	n = fread(head, 1, sizeof head, f);
	fclose(f);
	if (n < 4) return false;
	return (head[0] == 0x89 && head[1] == 'P' && head[2] == 'N' && head[3] == 'G') ||
	       (head[0] == 0xFF && head[1] == 0xD8);
}

static bool es_cover_at(const char *dir, const char *stem, const char *ext)
{
	char file[NAME_MAX_ + 16];

	if (!g_es_cover) return false;
	snprintf(file, sizeof file, "%s%s", stem, ext ? ext : "");
	return g_es_cover(dir, file, stem);
}

static void count_one(const char *stem, void *ctx)
{
	(void)stem;
	(*(int *)ctx)++;
}

int art_count_missing(const systems_cfg *sys, const char *roms_dir)
{
	int i, n = 0;

	for (i = 0; sys && i < sys->count; i++) {
		char dir[ARTPATH_MAX];

		/* Favorites has no folder of its own: see art_begin */
		if (!sys->systems[i].folder[0]) continue;
		if (snprintf(dir, sizeof dir, "%s/%s", roms_dir ? roms_dir : "",
		             sys->systems[i].folder) >= (int)sizeof dir) continue;
		art_missing(dir, sys->systems[i].exts, count_one, &n);
	}
	return n;
}

static int cmp_name(const void *a, const void *b)
{
	return strcmp(*(char *const *)a, *(char *const *)b);
}

/* The covers a .media folder holds, by stem and sorted, from one listing of
 * it. NULL with *n 0 for a folder with none. */
static char **cover_stems(const char *dir, int *n)
{
	char media[ARTPATH_MAX], **v = NULL;
	struct dirent *e;
	int cap = 0;
	DIR *d;

	*n = 0;
	if (snprintf(media, sizeof media, "%s/.media", dir) >= (int)sizeof media ||
	    !(d = card2io_opendir(media))) return NULL;
	while ((e = readdir(d))) {
		size_t len = strlen(e->d_name);
		char *stem;

		if (e->d_name[0] == '.' || len < 5 || strcmp(e->d_name + len - 4, ".png")) continue;
		if (*n == cap) {
			char **w = realloc(v, (size_t)(cap = cap ? cap * 2 : 256) * sizeof *v);

			if (!w) break;
			v = w;
		}
		if (!(stem = strndup(e->d_name, len - 4))) break;
		v[(*n)++] = stem;
	}
	closedir(d);
	if (*n) qsort(v, (size_t)*n, sizeof *v, cmp_name);
	return v;
}

/* Which games have no cover, by name: one listing of the folder and one of
 * its .media, where each game's cover used to be opened for its first four
 * bytes. On my card (8,800 games, 2026-11-06) that froze MENU > Scraper
 * for seconds as it opened, each open a read from the card. A file that is
 * there but is not a picture (art_is_cover's case) counts as a cover here;
 * the run itself still asks art_is_cover, game by game, and fetches over it. */
int art_missing(const char *dir, const char *exts,
                void (*fn)(const char *stem, void *ctx), void *ctx)
{
	return art_missing_apart(dir, exts, NULL, fn, ctx);
}

int art_missing_apart(const char *dir, const char *exts, const char *twin,
                      void (*fn)(const char *stem, void *ctx), void *ctx)
{
	int i, n = 0, nhave;
	char **have;

	read_roms(dir, exts, twin);
	have = cover_stems(dir, &nhave);
	for (i = 0; i < g_nroms; i++) {
		const char *stem = g_roms[i];

		if (nhave && bsearch(&stem, have, (size_t)nhave, sizeof *have, cmp_name)) continue;
		if (es_cover_at(dir, g_roms[i], g_rext[i])) continue;
		if (fn) fn(g_roms[i], ctx);
		n++;
	}
	for (i = 0; i < nhave; i++) free(have[i]);
	free(have);
	return n;
}

/* ---- the checksum ------------------------------------------------------- */

#ifndef DAT_TMP
#define DAT_TMP "/tmp/zyperos-artdat"
#endif

/* Eight megabytes, like the index: the largest list, NES, was 3.2MB on
 * 2026-09-14, and a list cut short would name nothing past the cut. */
#define DAT_MAX (8 * 1024 * 1024)

static bool start_dat(const char *remote)
{
	char url[ARTURL_MAX], enc[384];

	urlenc(remote, enc, sizeof enc);
	snprintf(url, sizeof url, DAT_BASE "/%s.dat", enc);
	return net_get_async(url, DAT_TMP, 60);
}

/* Into g_dat, or g_dat stays NULL. A disc collection has no No-Intro list and
 * 404s, and that is the ordinary case, not a failure. */
static void load_dat(void)
{
	size_t n;

	free(g_dat);
	g_dat = file_read(DAT_TMP, DAT_MAX, &n);
	remove(DAT_TMP);
}

static uint32_t le16(const unsigned char *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static uint32_t le32(const unsigned char *p) { return le16(p) | le16(p + 2) << 16; }

/* The CRC32 of the ROM inside <dir>/<stem>.zip, as the zip records it.
 *
 * From the central directory, so nothing is decompressed and nothing hashed:
 * a few kilobytes read, which is why this can run inside a frame. The entry
 * taken is the first one the shelf's extensions allow - a zip that carries a
 * readme beside the ROM must be named by the ROM - or the only file, when the
 * list allows none of them. Zips only: 1,680 of the card's ROMs are zips, and
 * a loose file would have to be read whole. */
bool art_rom_crc(const char *dir, const char *stem, const char *exts,
                 uint32_t *crc)
{
	static unsigned char tail[65536 + 22];
	char path[ARTPATH_MAX], name[NAME_MAX_ * 2];
	unsigned char *cd = NULL;
	FILE *f;
	long size, want, i;
	uint32_t entries, cdsize, cdoff, off, only = 0;
	int files = 0;
	bool found = false;

	if (snprintf(path, sizeof path, "%s/%s.zip", dir, stem) >= (int)sizeof path)
		return false;
	/* on the second card never a link or a FIFO (src/card2io.h) */
	if (!(f = card2io_fopen(path, "rb"))) return false;
	if (fseek(f, 0, SEEK_END) != 0 || (size = ftell(f)) < 22) goto out;

	/* The end-of-central-directory record: the last thing in the file, save
	 * for a comment of up to 65535 bytes after it. */
	want = size < (long)sizeof tail ? size : (long)sizeof tail;
	if (fseek(f, size - want, SEEK_SET) != 0 ||
	    fread(tail, 1, (size_t)want, f) != (size_t)want) goto out;
	for (i = want - 22; i >= 0; i--)
		if (le32(tail + i) == 0x06054b50) break;
	if (i < 0) goto out;
	entries = le16(tail + i + 10);
	cdsize  = le32(tail + i + 12);
	cdoff   = le32(tail + i + 16);
	if (cdsize == 0 || cdsize > 1024 * 1024 || (long)cdoff + (long)cdsize > size)
		goto out;

	if (!(cd = malloc(cdsize)) || fseek(f, (long)cdoff, SEEK_SET) != 0 ||
	    fread(cd, 1, cdsize, f) != cdsize) goto out;

	for (off = 0; entries-- > 0 && off + 46 <= cdsize; ) {
		uint32_t nl, xl, cl;

		if (le32(cd + off) != 0x02014b50) break;
		nl = le16(cd + off + 28);
		xl = le16(cd + off + 30);
		cl = le16(cd + off + 32);
		if (off + 46 + nl > cdsize || nl >= sizeof name) break;
		memcpy(name, cd + off + 46, nl);
		name[nl] = '\0';
		if (nl && name[nl - 1] != '/') {
			if (files++ == 0) only = le32(cd + off + 16);
			if (ext_allowed(name, exts)) {
				*crc = le32(cd + off + 16);
				found = true;
				break;
			}
		}
		off += 46 + nl + xl + cl;
	}
	if (!found && files == 1) {
		*crc = only;
		found = true;
	}
out:
	free(cd);
	fclose(f);
	return found;
}

/* The name No-Intro gives the dump with this CRC, from g_dat.
 *
 * The list is clrmamepro text: a `game (` block holding its `name "..."` and
 * one `rom ( ... crc XXXXXXXX ... )` line per file. So the CRC is found as
 * text and the name is the block's own, the nearest `game (` above it. */
static bool dat_name(uint32_t crc, char *out, size_t outn)
{
	return art_dat_name(g_dat, crc, out, outn);
}

bool art_dat_name(const char *dat, uint32_t crc, char *out, size_t outn)
{
	char needle[20];
	const char *hit, *game, *p, *q;

	if (!dat) return false;
	snprintf(needle, sizeof needle, " crc %08X ", (unsigned)crc);
	if (!(hit = strstr(dat, needle))) {
		snprintf(needle, sizeof needle, " crc %08x ", (unsigned)crc);
		if (!(hit = strstr(dat, needle))) return false;
	}
	for (game = hit; game > dat; game--)
		if (game[-1] == '\n' && !strncmp(game, "game (", 6)) break;
	if (strncmp(game, "game (", 6) != 0) return false;
	if (!(p = strstr(game, "name \"")) || p > hit) return false;
	p += 6;
	if (!(q = strchr(p, '"')) || q > hit || (size_t)(q - p) >= outn) return false;
	memcpy(out, p, (size_t)(q - p));
	out[q - p] = '\0';
	return true;
}

/* ---- driving ------------------------------------------------------------ */

static void tidy_media(void);

bool art_running(void)
{
	return g_running;
}

void art_cancel(void)
{
	/* Whatever was in flight is not wanted, and leaving it in flight holds
	 * the one async slot the launcher has. */
	net_async_abort();
	/* An image on its way to RAM for the second card: never put there now */
	if (g_pending[0] && strcmp(g_pending, g_img_dest)) {
		char side[ARTPATH_MAX + 8];

		unlink(g_pending);
		snprintf(side, sizeof side, "%s.mirror", g_pending);
		unlink(side);
	}
	g_pending[0] = g_img_dest[0] = '\0';
	/* The ScreenScraper pass holds the same one async slot through its own
	 * driver, so abandoning the run has to tell that half too. */
	ss_run_cancel();
	sgdb_run_cancel();
	if (g_running) tidy_media();
	g_running = false;
	lib_free(&g_meta_games);
	db_titles_free(&g_miss);
	free(g_html);  g_html = NULL;
	free(g_dat);   g_dat = NULL;
	g_nnames = 0;
}

void art_card2(const dl_card2 *c)
{
	if (c) g_card2_next = *c;
	else memset(&g_card2_next, 0, sizeof g_card2_next);
}

void art_begin(const systems_cfg *sys, const char *roms_dir, const char *only)
{
	int i;

	art_cancel();
	memset(&g_st, 0, sizeof g_st);
	g_lr_good = g_lr_dead = false;
	g_si = g_ri = 0;
	g_nretry = g_qi = 0;
	g_nleft = g_rem = 0;
	g_ss_stop = g_ss_retried = false;
	g_ss_quiet = 0;
	g_ss_until = 0;
	g_ss_note = NO_WHY;
	g_details = false;
	memset(g_dcount, 0, sizeof g_dcount);
	g_dlooked0 = g_sys_want = g_looked0 = 0;
	g_ss_streak = 0;
	g_ss_shelf_off = false;
	g_nsg = g_sgi = g_sg_quiet = 0;
	g_sg_stop = g_sg_retried = false;
	g_sg_until = 0;
	g_sg_note = g_sg_why = NO_WHY;
	g_run_t0 = now_ms();
	g_sys_on = false;
	g_phase = P_SYSTEM;
	g_nsys = 0;
	snprintf(g_romdir, sizeof g_romdir, "%s", roms_dir ? roms_dir : "");
	/* The second card, if this run was given one: for this run alone */
	g_card2 = g_card2_next;
	memset(&g_card2_next, 0, sizeof g_card2_next);
	g_c2_gone = false;
	if (!sys) return;

	/* A name cut short names a different game, so it is refused rather than
	 * run - and refused as a run with nothing in it, which finishes on the
	 * first step, not by leaving g_only empty, which would quietly become a
	 * whole-system scrape. */
	g_only[0] = '\0';
	if (only && *only &&
	    snprintf(g_only, sizeof g_only, "%s", only) >= (int)sizeof g_only) {
		g_only[0] = '\0';
		sys = NULL;
	}

	for (i = 0; sys && i < sys->count && g_nsys < CFG_MAX_SYSTEMS; i++) {
		char dir[ARTPATH_MAX];
		struct stat st;

		/* Only shelves with a ROM folder on the card. The launcher appends a
		 * Favorites shelf to this list - games drawn from every system, with
		 * no folder of its own - and counting it made the screen say "10 of
		 * 10" for a nine-system library, with one of the ten always skipped.
		 * A shelf that is not a folder has no art to fetch.
		 *
		 * The empty name is tested FIRST, and on its own. Asking whether the
		 * folder exists looks like it covers this and does not: Favorites has
		 * folder "", so the path built below is the ROM root with a trailing
		 * slash, which exists and is a directory - so the check passed it
		 * through and the count went back to ten the moment anyone favorited
		 * a game. A shelf with no folder is not a shelf with a folder that
		 * happens to be missing. */
		if (!sys->systems[i].folder[0]) continue;
		if (snprintf(dir, sizeof dir, "%s/%s", g_romdir,
		             sys->systems[i].folder) >= (int)sizeof dir) continue;
		if (stat(dir, &st) != 0 || !S_ISDIR(st.st_mode)) continue;

		memset(&g_sys[g_nsys], 0, sizeof g_sys[g_nsys]);
		snprintf(g_sys[g_nsys].folder, sizeof g_sys[g_nsys].folder, "%s", sys->systems[i].folder);
		snprintf(g_sys[g_nsys].exts,   CFG_STR, "%s", sys->systems[i].exts);
		snprintf(g_sys[g_nsys].root, sizeof g_sys[g_nsys].root, "%s", g_romdir);
		snprintf(g_sys[g_nsys].key, CFG_STR, "%s", sys->systems[i].folder);
		g_nsys++;
	}
	/* The same consoles' games on the second card, after them: a console
	 * there whose games the system card has none of too */
	for (i = 0; sys && !g_only[0] && dl_card2_there(&g_card2) && i < sys->count && g_nsys < ART_ROWS; i++) {
		const system_cfg *sc = &sys->systems[i];
		const char *f2 = sc->folder[0] ? dl_card2_folder(&g_card2, sc->tag) : NULL;
		char dir[ARTPATH_MAX];
		struct stat st;
		sysrow *r = &g_sys[g_nsys];

		if (!f2 || snprintf(dir, sizeof dir, "%s/%s", g_card2.root, f2) >= (int)sizeof dir ||
		    card2io_stat(dir, &st) != 0 || !S_ISDIR(st.st_mode))
			continue;
		memset(r, 0, sizeof *r);
		snprintf(r->folder, sizeof r->folder, "%s", f2);
		snprintf(r->exts, sizeof r->exts, "%s", sc->exts);
		snprintf(r->root, sizeof r->root, "%s", g_card2.root);
		snprintf(r->key, sizeof r->key, "%s", sc->folder);
		dl_card2_twin_dir(&g_card2, sc->folder, r->twin, sizeof r->twin);
		r->away = true;
		g_nsys++;
	}
	g_st.systems = g_nsys;

	g_html = malloc(INDEX_MAX);
	if (!g_html) { art_cancel(); return; }
	g_running = true;
}

/* <dir>/.media and <dir>/.media/<stem>.png, or false if either would be cut
 * short - a truncated path names a different file, which is worse than
 * failing. */
static bool art_paths(const char *dir, const char *stem,
                      char *media, size_t mn, char *dest, size_t dn)
{
	if (snprintf(media, mn, "%s/.media", dir) >= (int)mn) return false;
	if (snprintf(dest, dn, "%s/%s.png", media, stem) >= (int)dn) return false;
	return true;
}

/* Ask for one image by the name libretro would file it under. Used by both
 * passes: pass one guesses the card's own name, pass two passes the name the
 * catalog gave. */
/* Which host the image in flight was asked of: libretro's, the mirror's,
 * or the mirror's again for the file a link of its names */
enum { IMG_LR, IMG_MIRROR, IMG_LINK };
static int  g_img_via;
static char g_img_remote[256];
static char g_side[ARTPATH_MAX + 8];   /* a mirror file lands here, then over g_pending */

static bool fetch_image(int via, const char *name)
{
	char url[ARTURL_MAX], er[384], en[NAME_MAX_ * 3 + 1];

	g_img_via = via;
	urlenc(name, en, sizeof en);
	if (via == IMG_LR) {
		urlenc(g_img_remote, er, sizeof er);
		snprintf(url, sizeof url, BASE "/%s/Named_Boxarts/%s.png", er, en);
		return net_get_async(url, g_pending, 60);
	}
	/* Beside the cover, not over it: the mirror answers a link with its
	 * text, which must never replace a cover that is there */
	mirror_repo(g_img_remote, er, sizeof er);
	snprintf(url, sizeof url, MIRROR_RAW "/%s/master/Named_Boxarts/%s.png", er, en);
	snprintf(g_side, sizeof g_side, "%s.mirror", g_pending);
	return net_get_async(url, g_side, 60);
}

static bool start_image(const char *remote, const char *name, const char *dest)
{
	snprintf(g_img_dest, sizeof g_img_dest, "%s", dest);
	snprintf(g_pending, sizeof g_pending, "%s", card2io_landing(dest, ART_RAM));
	snprintf(g_asked, sizeof g_asked, "%s", name);
	snprintf(g_img_remote, sizeof g_img_remote, "%s", remote);
	return fetch_image(g_lr_dead ? IMG_MIRROR : IMG_LR, name);
}

/* A mirror link's text, the name of the cover it points at, less ".png";
 * false for anything else */
static bool link_target(const char *path, char *out, size_t n)
{
	char buf[NAME_MAX_ + 8];
	FILE *f = fopen(path, "rb");
	size_t got;

	if (!f) return false;
	got = fread(buf, 1, sizeof buf - 1, f);
	fclose(f);
	buf[got] = '\0';
	buf[strcspn(buf, "\r\n")] = '\0';
	got = strlen(buf);
	if (got < 5 || got - 4 >= n || strcmp(buf + got - 4, ".png") || strchr(buf, '/')) return false;
	snprintf(out, n, "%.*s", (int)(got - 4), buf);
	return true;
}

/* An image that came to RAM for the second card, put in its place there;
 * g_pending is then that place. -1, with nothing left in RAM, when it
 * cannot be (a link at its place, the card gone) */
static int image_placed(int r)
{
	char part[ARTPATH_MAX + 8];

	if (r <= 0 || !strcmp(g_pending, g_img_dest)) return r;
	snprintf(part, sizeof part, "%s.part", g_img_dest);
	if (!card2io_place(g_pending, part, g_img_dest)) {
		say("art: %s could not be put on the second card\n", g_img_dest);
		unlink(g_pending);
		return -1;
	}
	snprintf(g_pending, sizeof g_pending, "%s", g_img_dest);
	return 1;
}

static int image_poll_raw(void);

/* The image in flight's answer, as net_async_poll's: 1 there (at g_pending,
 * its place), 0 still going, -1 not */
static int image_poll(void)
{
	return image_placed(image_poll_raw());
}

/* The same, before an image for the second card is put in its place. A
 * refusal from libretro's own host (an HTTP error, not the network) before
 * it has served a cover this run is asked of the mirror once; a link from
 * the mirror is followed once. */
static int image_poll_raw(void)
{
	char target[NAME_MAX_];
	int r = net_async_poll();

	if (r == 0) return 0;
	if (g_img_via == IMG_LR) {
		if (r > 0) g_lr_good = true;
		else if (!g_lr_good && net_async_http() >= 400 && fetch_image(IMG_MIRROR, g_asked)) return 0;
		return r;
	}
	if (r < 0) return -1;
	if (art_is_cover(g_side)) {
		if (!g_lr_dead && !g_lr_good) {
			g_lr_dead = true;
			say("art: libretro's own host refused a cover its GitHub mirror has: the mirror for the rest of the run\n");
		}
		return rename(g_side, g_pending) == 0 ? 1 : (remove(g_side), -1);
	}
	if (g_img_via == IMG_MIRROR && link_target(g_side, target, sizeof target)) {
		remove(g_side);
		if (fetch_image(IMG_LINK, target)) return 0;
		return -1;
	}
	remove(g_side);
	return -1;
}

/* Finish with this system and move to the next, saying why.
 *
 * Every one of these paths used to be silent, and a run where all of them
 * fired looked identical to a run with nothing to do: ten systems, zero
 * found, zero missing, zero already. That is not a state a person can debug
 * from, and it is the state the first device run produced. */
/* The console's .media, made before each try, taken back when nothing came:
 * rmdir takes only an empty folder. A Box Art run left one in every console
 * it looked at (2026-11-06, ".media folders basically everywhere"). */
static void tidy_media(void)
{
	char p[ARTPATH_MAX];

	if (g_si < 0 || g_si >= g_nsys || (g_sys[g_si].away && g_c2_gone)) return;
	if (snprintf(p, sizeof p, "%s/%s/.media", g_sys[g_si].root, g_sys[g_si].folder) < (int)sizeof p)
		card2io_rmdir(p);
}

static int next_system(int why)
{
	if (why != NO_WHY) {
		const char *folder = g_si < g_nsys ? g_sys[g_si].folder : "?";

		snprintf(g_st.now, sizeof g_st.now, T(S_ART_PROBLEM), folder, T(why));
		/* Each console passed over is counted: the last one's reason alone
		 * read as though only that console had failed */
		if (++g_st.passed == 1)
			snprintf(g_st.problem, sizeof g_st.problem, "%s", g_st.now);
		else
			snprintf(g_st.problem, sizeof g_st.problem, T(S_ART_PROBLEMS), g_st.passed, g_st.now);
		fprintf(stderr, "art: %s: %s\n", folder, T_en((str_id)why));
	}
	if (g_sys_on)
		say("art: %s: %d found, %d missing, in %ld s\n", g_sys[g_si].folder,
		    g_st.found - g_sys_found0, g_st.missing - g_sys_missing0,
		    (now_ms() - g_sys_t0 + 500) / 1000);
	g_sys_on = false;
	/* Every game it wanted counts as looked at, the ones a reason passed
	 * over too, so the count ends at its total */
	if (g_st.looked < g_looked0 + g_sys_want) g_st.looked = g_looked0 + g_sys_want;
	g_sys_want = 0;
	tidy_media();
	g_si++;
	g_st.systems_done++;
	g_phase = P_SYSTEM;
	return 1;
}

/* Both ScreenScraper passes share the same account limits. A metadata-only
 * retry must keep the same game and must not become a cover replacement. */
static bool ss_budget_available(void)
{
	if (g_ss_stop) return false;
	if (ss_run_left() >= 0 && ss_run_left() < SS_DAY_FLOOR) {
		g_ss_stop = true;
		g_ss_note = S_ART_SS_QUOTA;
		say("art: %s\n", T_en(S_ART_SS_QUOTA));
		return false;
	}
	return true;
}

/* The pass is over for this run, and why: every system after this one goes
 * straight to libretro */
static void ss_stop(str_id why)
{
	g_ss_stop = true;
	g_ss_note = why;
	say("art: %s\n", T_en(why));
}

/* True when this game should be advanced; false while its one retry waits. */
static bool ss_finished(int result)
{
	ss_refusal no = result < 0 ? ss_run_refusal() : SS_GO_ON;

	if (result < 0 && ss_run_too_many() && !g_ss_retried) {
		g_ss_retried = true;
		g_ss_until = time(NULL) + SS_BUSY_WAIT;
		return false;
	}
	if (result < 0 && ss_run_too_many()) ss_stop(S_ART_SS_TOO_MANY);
	else if (no == SS_SPENT)            ss_stop(S_ART_SS_QUOTA);
	else if (no == SS_CLOSED)           ss_stop(S_ART_SS_BUSY);
	else if (no == SS_NO_ANSWER && ++g_ss_quiet >= 2) ss_stop(S_ART_SS_NO_ANSWER);
	if (no != SS_NO_ANSWER) g_ss_quiet = 0;
	g_ss_retried = false;
	return true;
}

/* Which systems get covers (art_covers_rule); a replace always does */
static bool (*g_covers_on)(const char *folder);

void art_covers_rule(bool (*on)(const char *folder)) { g_covers_on = on; }

/* Names in the details part (art_names): on until the page says */
static bool g_names_on = true;

void art_names(bool on) { g_names_on = on; }

static bool covers_on(const char *folder)
{
	return g_only[0] || !g_covers_on || g_covers_on(folder);
}

/* Which systems get names (art_names_rule): NULL, the default, is the covers
 * rule's, as it always was */
static bool (*g_names_for)(const char *folder);

void art_names_rule(bool (*on)(const char *folder)) { g_names_for = on; }

static bool names_on(const char *folder)
{
	return g_names_for ? g_names_for(folder) : covers_on(folder);
}

/* Something arrived: a cover, or a video with the cover it goes with */
static void arrived(const char *path, const char *game, int src, bool video)
{
	g_st.found_names = false;
	snprintf(g_st.found_path, sizeof g_st.found_path, "%s", path ? path : "");
	snprintf(g_st.found_game, sizeof g_st.found_game, "%s", game ? game : "");
	/* the console it is of, by the system card's folder for it: a page
	 * finds its icon and its name card by it (found_path is the file) */
	snprintf(g_st.found_folder, sizeof g_st.found_folder, "%s", g_si < g_nsys ? g_sys[g_si].key : "");
	g_st.found_src = src;
	g_st.found_video = video;
	g_st.found_seq++;
}

/* Game `i` of this console looked at, once */
static void look(int i)
{
	if (i >= 0 && i < g_nroms && !g_lk[i]) {
		g_lk[i] = 1;
		g_st.looked++;
	}
}

/* This console's recent misses, for missed() */
static void misses_load(const char *folder)
{
	long long now = (long long)time(NULL);

	db_titles_free(&g_miss);
	/* A day ahead too: a clock that was set back is not a reason to ask
	 * about every game again, nor one far ahead a reason never to */
	if (db_lib()) db_ss_misses_load(db_lib(), folder, now - SS_MISS_DAYS * 86400LL,
	                                now + 86400, &g_miss);
}

static bool missed(const char *file)
{
	return db_titles_find(&g_miss, file) != NULL;
}

/* What ScreenScraper said about `file`, once the game is done with: kept,
 * so a later run leaves a game it does not know alone (db_ss_miss_set) and
 * asks again about one it found, and counted toward this console's run of
 * misses. An answer that knew the game, cover or not, ends the run. */
static void ss_answer(const char *file, int r)
{
	ss_refusal no = r < 0 ? ss_run_refusal() : SS_GO_ON;
	const char *folder = g_sys[g_si].folder;

	if (r == 0) {
		if (db_lib()) db_ss_miss_clear(db_lib(), folder, file);
		g_ss_streak = 0;
	} else if (no == SS_UNKNOWN) {
		if (db_lib()) db_ss_miss_set(db_lib(), folder, file, (long long)time(NULL));
		if (++g_ss_streak >= SS_SHELF_MISSES && !g_ss_shelf_off) {
			g_ss_shelf_off = true;
			say("art: %s: ScreenScraper knew none of %d in a row; libretro for the rest of it\n",
			    folder, g_ss_streak);
		}
	} else if (no == SS_GO_ON) {
		g_ss_streak = 0;
	}
}

/* libretro's direct try for game g_ri, right after ScreenScraper's miss or
 * with its miss remembered: the request the direct pass would make for it
 * after the whole console, made while the game is on the screen. Same
 * request, same answer, and ScreenScraper still asked first - only sooner,
 * so a console it does not know shows libretro's covers from its first
 * game rather than after two seconds a game (2026-11-13). */
static int lr_now(const char *dest)
{
	const char *remote = remote_nth(g_sys[g_si].folder, 0);

	if (remote && start_image(remote, g_roms[g_ri], dest)) {
		g_lr_tried[g_ri] = 1;
		g_st.src = ART_SRC_LR;
		g_phase = P_SS_LR_WAIT;
		return 1;
	}
	g_ri++;              /* not tried: the direct pass asks it */
	g_phase = P_SS;
	return 1;
}

/* The details part's work on a console, counted before it begins: P_META's
 * choice - a cover, and no title or no snap it wants, and no recent miss -
 * from one listing of the folder and one of its .media and one query each
 * for titles and misses, where P_META opens a cover and asks for a title a
 * game. */
static int details_count(const sysrow *r, const char *dir)
{
	game_list l = { 0 };
	db_titles titles, miss;
	char **have;
	int nhave = 0, i, n = 0;
	long long now = (long long)time(NULL);
	const char *folder = r->folder;
	bool cov = covers_on(r->key);

	if (!ss_system_id(folder) || !lib_scan(r->root, folder, r->exts, &l)) {
		lib_free(&l);
		return 0;
	}
	dl_card2_drop_twins(&l, r->twin);
	have = cover_stems(dir, &nhave);
	db_titles_load(db_lib(), folder, &titles);
	db_ss_misses_load(db_lib(), folder, now - SS_MISS_DAYS * 86400LL, now + 86400, &miss);
	for (i = 0; i < l.count; i++) {
		const game_entry *g = &l.items[i];
		const char *stem = g->name, *t;
		bool cover = (nhave && bsearch(&stem, have, (size_t)nhave, sizeof *have, cmp_name)) ||
		             (g_es_cover && g_es_cover(dir, g->file, g->name));

		if ((cov && !cover) || db_titles_find(&miss, g->file)) continue;
		t = db_titles_find(&titles, g->file);
		if ((names_on(r->key) && g_names_on && (!t || !*t)) || snap_missing(dir, folder, g->file, g->name)) n++;
	}
	for (i = 0; i < nhave; i++) free(have[i]);
	free(have);
	db_titles_free(&titles);
	db_titles_free(&miss);
	lib_free(&l);
	return n;
}

/* This console's details done, or left: on to the next */
static int d_next(void)
{
	lib_free(&g_meta_games);
	db_titles_free(&g_miss);
	if (g_si < g_nsys && g_st.dlooked < g_dlooked0 + g_dcount[g_si])
		g_st.dlooked = g_dlooked0 + g_dcount[g_si];
	g_si++;
	g_phase = P_DSYSTEM;
	return 1;
}

static bool details_wanted(void)
{
	return !g_only[0] && !g_ss_stop && ss_signed_in() && db_lib();
}

static bool sg_on(void)
{
	return !g_sg_stop && sgdb_have_key();
}

/* A shelf's covers source as a run starts (artscrape.h): its own rule in
 * P_ART_SYSTEM, `!remote && !sg_on()`, before a run has stopped SteamGridDB */
bool art_covers_source(const char *folder)
{
	return remote_for(folder) != NULL || sgdb_have_key();
}

/* `why` is the run's closing heading (art_head): about 25 characters fit
 * there at the Pixel 2's 640 wide, so each is short. */
static void sg_stop(str_id why)
{
	g_sg_stop = true;
	g_sg_note = why;
	say("art: %s\n", T_en(why));
}

/* What libretro could not name on this shelf: SteamGridDB's to try when there
 * is a key, and otherwise missing, as it always was. `why` is a problem with
 * the shelf as a whole, said once its games are done. */
static int leftover(const int *list, int n, int why)
{
	if (n > 0 && sg_on()) {
		memmove(g_sg, list, (size_t)n * sizeof list[0]);
		g_nsg = n;
		g_sgi = 0;
		g_sg_retried = false;
		g_sg_why = why;
		g_phase = P_SGDB;
		g_st.src = ART_SRC_SG;
		return 1;
	}
	g_st.missing += n;
	return next_system(why);
}

/* A libretro cover arrived for `stem`: where it came from, by the name it
 * was asked for, for the game's Cover and Video page (src/artsrc.h) */
static void lr_record(const char *stem)
{
	art_source as = { .src = AS_LR, .kind = AK_BOX };

	snprintf(as.by, sizeof as.by, "%s", g_asked);
	if (g_si < g_nsys) mf_file_record(g_sys[g_si].folder, stem, g_pending, &as);
}

/* The second card gone mid-run: its request in flight dropped, an image
 * on its way to RAM for it deleted, nothing more written on it */
static void c2_leave(void)
{
	g_c2_gone = true;
	say("art: the second card is not there now: the run's part on it ends at %s\n", g_sys[g_si].folder);
	ss_run_cancel();
	sgdb_run_cancel();
	net_async_abort();
	if (g_pending[0] && strcmp(g_pending, g_img_dest)) {
		char side[ARTPATH_MAX + 8];

		unlink(g_pending);
		snprintf(side, sizeof side, "%s.mirror", g_pending);
		unlink(side);
	}
	g_pending[0] = g_img_dest[0] = '\0';
}

/* One of the gone card's consoles left as it is, in either part */
static int c2_skip(void)
{
	switch (g_phase) {
	case P_DCOUNT:
		g_dcount[g_si++] = 0;
		return 1;
	case P_DSYSTEM:
		g_dlooked0 = g_st.dlooked;
		return d_next();
	case P_META:
	case P_META_WAIT:
		return d_next();
	default:
		g_nsg = g_sgi = 0;
		g_nretry = g_nleft = 0;
		return next_system(NO_WHY);
	}
}

int art_step(void)
{
	char dir[ARTPATH_MAX], media[ARTPATH_MAX], dest[ARTPATH_MAX];
	const char *remote;
	char        hitbuf[NAME_MAX_];
	struct stat st;

	if (!g_running) return -1;
	/* Every console's details counted: the part itself, from the first */
	if (g_si >= g_nsys && g_phase == P_DCOUNT) {
		g_si = 0;
		g_phase = P_DSYSTEM;
	}
	/* Covers done for every console: the details, if there is an account
	 * to ask, counted first so the part has its own total */
	if (g_si >= g_nsys && !g_details && details_wanted()) {
		say("art: covers done in %ld s: %d found, %d missing; now details\n",
		    (now_ms() - g_run_t0 + 500) / 1000, g_st.found, g_st.missing);
		g_details = true;
		g_st.details = true;
		g_st.src = ART_SRC_SS;
		g_st.now[0] = '\0';
		g_si = 0;
		g_phase = P_DCOUNT;
		return 1;
	}
	if (g_si >= g_nsys) {
		say("art: finished in %ld s: %d found, %d missing, %d had one, %d names saved\n",
		    (now_ms() - g_run_t0 + 500) / 1000, g_st.found, g_st.missing,
		    g_st.skipped, g_st.named);
		g_st.src = ART_SRC_NONE;
		art_cancel();
		return 0;
	}

	/* The second card's part, once its card is not there (src/dlcard2.h):
	 * what was on its way for it dropped, and each of its consoles left */
	if (g_sys[g_si].away && !g_c2_gone && !dl_card2_there(&g_card2)) c2_leave();
	if (g_sys[g_si].away && g_c2_gone) return c2_skip();

	snprintf(dir, sizeof dir, "%s/%s", g_sys[g_si].root, g_sys[g_si].folder);

	switch (g_phase) {
	case P_SYSTEM:
		g_looked0 = g_st.looked;
		g_sys_want = 0;
		if (card2io_stat(dir, &st) != 0 || !S_ISDIR(st.st_mode))
			return next_system(S_ART_WHY_NO_FOLDER);
		g_phase = P_ART_SYSTEM;
		return 1;

	/* ---- the second part: details, for games with a cover ------------- */
	case P_DCOUNT:
		snprintf(g_st.now, sizeof g_st.now, "%s", g_sys[g_si].folder);
		g_dcount[g_si] = details_count(&g_sys[g_si], dir);
		g_st.dtotal += g_dcount[g_si];
		g_si++;
		return 1;

	case P_DSYSTEM:
		if (g_si < g_nsys)
			snprintf(g_st.folder_now, sizeof g_st.folder_now, "%s", g_sys[g_si].key);
		g_dlooked0 = g_st.dlooked;
		g_meta_i = 0;
		g_ss_retried = false;
		g_ss_streak = 0;
		g_ss_shelf_off = false;
		/* Stopped for the run: the details are over too */
		if (g_ss_stop) { g_si = g_nsys; return 1; }
		if (g_dcount[g_si] > 0 &&
		    lib_scan(g_sys[g_si].root, g_sys[g_si].folder, g_sys[g_si].exts, &g_meta_games)) {
			dl_card2_drop_twins(&g_meta_games, g_sys[g_si].twin);
			misses_load(g_sys[g_si].folder);
			g_phase = P_META;
			return 1;
		}
		lib_free(&g_meta_games);
		g_si++;
		return 1;

	case P_META: {
		game_entry *game = NULL;
		char title[GAME_TITLE_MAX];

		/* Skip local-only entries in this step, as the existing cover scan
		 * does. A complete library must not cost one idle frame per title or
		 * report a spent quota when there is no request to make. */
		bool cov = covers_on(g_sys[g_si].key);

		while (g_meta_i < g_meta_games.count) {
			game = &g_meta_games.items[g_meta_i];
			/* A system with covers off: its videos only, cover or not */
			if (art_paths(dir, game->name, media, sizeof media, dest, sizeof dest) &&
			    (!cov || art_is_cover(dest) || (g_es_cover && g_es_cover(dir, game->file, game->name)))) {
				g_meta_untitled = names_on(g_sys[g_si].key) && g_names_on &&
				                  !db_game_title(db_lib(), g_sys[g_si].folder, game->file,
				                                 title, sizeof title);
				/* ScreenScraper said lately it does not know it */
				if ((g_meta_untitled ||
				     snap_missing(dir, g_sys[g_si].folder, game->file, game->name)) &&
				    !missed(game->file)) break;
			}
			g_meta_i++;
		}
		if (g_meta_i >= g_meta_games.count || g_ss_shelf_off || !ss_budget_available())
			return d_next();
		if (g_ss_until && time(NULL) < g_ss_until) return 1;
		g_ss_until = 0;
		snprintf(g_st.now, sizeof g_st.now, "%s", game->name);
		g_st.src = ART_SRC_SS;
		if (!ss_run_begin_metadata(g_sys[g_si].folder, game->file, game->name,
		                           dir, g_sys[g_si].exts)) {
			g_meta_i++;
			g_st.dlooked++;
			return 1;
		}
		g_phase = P_META_WAIT;
		return 1;
	}

	case P_META_WAIT: {
		int r = ss_run_step();

		if (r == 1) return 1;
		if (ss_run_got_video()) {
			game_entry *gm = &g_meta_games.items[g_meta_i];

			g_st.snaps++;
			if (art_paths(dir, gm->name, media, sizeof media, dest, sizeof dest))
				arrived(art_is_cover(dest) ? dest : "", gm->name, ART_SRC_SS, true);
		}
		if (r == 0 && g_meta_untitled) {
			game_entry *gm = &g_meta_games.items[g_meta_i];

			g_st.named++;
			/* Names landed: the game's cover comes in with the names' mark
			 * (the Downloads run's stream), after its video if one came */
			if (!ss_run_got_video() && art_paths(dir, gm->name, media, sizeof media, dest, sizeof dest))
				arrived(art_is_cover(dest) ? dest : "", gm->name, ART_SRC_SS, false);
			g_st.found_names = true;
		}
		if (ss_finished(r)) {
			ss_answer(g_meta_games.items[g_meta_i].file, r);
			g_meta_i++;
			g_st.dlooked++;
		}
		ss_run_cancel();
		g_phase = P_META;
		return 1;
	}

	case P_ART_SYSTEM:
		/* Covers off for it (art_covers_rule): its videos come in the
		 * details part */
		if (!covers_on(g_sys[g_si].key)) return next_system(NO_WHY);
		snprintf(g_st.folder_now, sizeof g_st.folder_now, "%s", g_sys[g_si].key);
		remote = remote_for(g_sys[g_si].folder);
		g_rem = 0;
		g_nleft = 0;
		g_crc_tried = false;
		memset(g_lk, 0, sizeof g_lk);
		memset(g_lr_tried, 0, sizeof g_lr_tried);
		g_ss_streak = 0;
		g_ss_shelf_off = false;
		/* A replace is the one game, taken as named rather than found in the
		 * folder: a disc game is a folder of its own, which read_roms does not
		 * list, and its cover lives at the same .media path all the same. */
		if (g_only[0]) {
			snprintf(g_roms[0], NAME_MAX_, "%s", g_only);
			g_rext[0][0] = '\0';
			g_rdir[0] = 0;
			g_nroms = 1;
		} else {
			read_roms(dir, g_sys[g_si].exts, g_sys[g_si].twin);
		}
		if (g_nroms == 0) return next_system(NO_WHY);

		/* Count what is missing BEFORE any request, and skip the system when
		 * nothing is. The skip-if-present test used to live per-ROM, after
		 * the index had already downloaded, so a second run over a complete
		 * library still pulled every index to learn it had nothing to do.
		 * A replace wants its game whether or not it has a cover. */
		{
			int i, want = 0;

			for (i = 0; i < g_nroms && g_only[0]; i++) want++;
			for (i = 0; i < g_nroms && !g_only[0]; i++) {
				char have[ARTPATH_MAX];

				if (snprintf(have, sizeof have, "%s/.media/%s.png",
				             dir, g_roms[i]) >= (int)sizeof have) continue;
				if (art_is_cover(have) || es_cover_at(dir, g_roms[i], g_rext[i])) g_st.skipped++;
				else want++;
			}
			g_sys_want = want;
			if (want == 0) return next_system(NO_WHY);
		}
		if (!remote && !sg_on()) {
			/* With no source at all its covers were never in a count of
			 * the ones to look for (art_covers_source), so none of them is
			 * looked at either; one SteamGridDB stopped serving during the
			 * run still was, and counts as passed over */
			if (!art_covers_source(g_sys[g_si].folder)) g_sys_want = 0;
			return next_system(S_ART_WHY_NOT_IN_TABLE);
		}

		snprintf(g_st.now, sizeof g_st.now, "%s", g_sys[g_si].folder);
		g_sys_t0 = now_ms();
		g_sys_found0 = g_st.found;
		g_sys_missing0 = g_st.missing;
		g_sys_on = true;
		g_ri = 0;
		g_nretry = 0;
		/* No libretro collection for this shelf: SteamGridDB is asked about
		 * every game on it with no cover, which is what a key is for. */
		if (!remote) {
			int i;

			for (i = 0; i < g_nroms; i++) {
				char have[ARTPATH_MAX];

				if (!g_only[0] &&
				    (snprintf(have, sizeof have, "%s/.media/%s.png", dir,
				              g_roms[i]) >= (int)sizeof have ||
				     art_is_cover(have) || es_cover_at(dir, g_roms[i], g_rext[i])))
					continue;
				g_retry[g_nretry++] = i;
			}
			return leftover(g_retry, g_nretry, NO_WHY);
		}
		/* A replace keeps its own driver in the screen for now, which asks
		 * ScreenScraper before it ever gets here. */
		g_phase = (!g_only[0] && !g_ss_stop && ss_signed_in()) ? P_SS : P_TRY;
		g_st.src = g_phase == P_SS ? ART_SRC_SS : ART_SRC_LR;
		if (g_phase == P_SS) misses_load(g_sys[g_si].folder);
		return 1;

	/* ---- pass zero: ScreenScraper, for an account that has one --------- */
	case P_SS:
		if (g_ss_stop || g_ss_shelf_off || g_ri >= g_nroms) {
			g_ri = 0;
			g_phase = P_TRY;
			g_st.src = ART_SRC_LR;
			return 1;
		}
		if (!ss_budget_available()) return 1;
		if (g_ss_until && time(NULL) < g_ss_until) return 1;
		g_ss_until = 0;
		if (!art_paths(dir, g_roms[g_ri], media, sizeof media,
		               dest, sizeof dest)) { g_ri++; return 1; }
		if (art_is_cover(dest) || (!g_only[0] && es_cover_at(dir, g_roms[g_ri], g_rext[g_ri]))) {
			g_ri++;
			return 1;
		}
		snprintf(g_st.now, sizeof g_st.now, "%s", g_roms[g_ri]);
		card2io_mkdir(media, 0777);
		{
			char file[LIB_PATH];

			rom_file(g_ri, file, sizeof file);
			/* ScreenScraper said lately it does not know it: libretro's
			 * turn at once */
			if (missed(file)) return lr_now(dest);
			g_st.src = ART_SRC_SS;
			if (!ss_run_begin(g_sys[g_si].folder, file, g_roms[g_ri], dir,
			                  g_sys[g_si].exts)) {
				/* No account, or a system they have no id for. Either way
				 * this shelf is libretro's, and asking per game would be
				 * 337 identical refusals. */
				g_phase = P_TRY;
				g_ri = 0;
				return 1;
			}
		}
		g_phase = P_SS_WAIT;
		return 1;

	case P_SS_WAIT: {
		int r = ss_run_step();
		char file[LIB_PATH];
		bool next;

		if (r == 1) return 1;
		if (r == 0) {
			g_st.found++;
			g_st.ss_found++;
			if (art_paths(dir, g_roms[g_ri], media, sizeof media, dest, sizeof dest))
				arrived(dest, g_roms[g_ri], ART_SRC_SS, ss_run_got_video());
		}
		if (ss_run_got_video()) g_st.snaps++;
		next = ss_finished(r);
		ss_run_cancel();
		g_phase = P_SS;
		if (!next) return 1;          /* its one retry, after the wait */
		rom_file(g_ri, file, sizeof file);
		ss_answer(file, r);
		/* A miss is libretro's at once, while the game is on the screen */
		if (r != 0 && art_paths(dir, g_roms[g_ri], media, sizeof media, dest, sizeof dest) &&
		    !art_is_cover(dest))
			return lr_now(dest);
		look(g_ri);
		g_ri++;
		return 1;
	}

	/* libretro's direct try for the game ScreenScraper just missed */
	case P_SS_LR_WAIT: {
		int r = image_poll();

		if (r == 0) return 1;
		say("art: %s from libretro by its own name: %s, %s\n", g_roms[g_ri],
		    r > 0 ? "found" : "not there", art_answer());
		if (r > 0) {
			art_shrink(g_pending);
			lr_record(g_roms[g_ri]);
			g_st.found++;
			g_st.lr_found++;
			arrived(g_pending, g_roms[g_ri], ART_SRC_LR, false);
		}
		look(g_ri);
		g_ri++;
		g_phase = P_SS;
		return 1;
	}

	/* ---- pass one: ask for the name the card already has ---------------- */
	case P_TRY:
		if (g_ri >= g_nroms) {
			/* Nothing missed, so the catalog is never fetched. */
			if (g_nretry == 0) return next_system(NO_WHY);
			g_phase = P_INDEX;
			return 1;
		}
		if (!art_paths(dir, g_roms[g_ri], media, sizeof media,
		               dest, sizeof dest)) {
			g_st.missing++;
			look(g_ri);
			g_ri++;
			return 1;
		}
		if (!g_only[0] && (art_is_cover(dest) || es_cover_at(dir, g_roms[g_ri], g_rext[g_ri]))) {
			g_ri++;
			return 1;
		}
		/* Asked already, right after ScreenScraper's miss: on to the catalog */
		if (g_lr_tried[g_ri]) {
			g_retry[g_nretry++] = g_ri;
			g_ri++;
			return 1;
		}

		snprintf(g_st.now, sizeof g_st.now, "%s", g_roms[g_ri]);
		g_st.src = ART_SRC_LR;
		card2io_mkdir(media, 0777);
		if (!start_image(remote_nth(g_sys[g_si].folder, 0), g_roms[g_ri], dest)) {
			g_retry[g_nretry++] = g_ri;
			look(g_ri);
			g_ri++;
			return 1;
		}
		g_phase = P_TRY_WAIT;
		return 1;

	case P_TRY_WAIT: {
		int r = image_poll();

		if (r == 0) return 1;
		say("art: %s from libretro by its own name: %s, %s\n", g_roms[g_ri],
		    r > 0 ? "found" : "not there", art_answer());
		/* A miss here is ordinary - it means libretro spells this game
		 * differently, which is exactly what the catalog is for. It is not
		 * counted as missing until the fuzzy pass has also failed. */
		if (r > 0) {
			art_shrink(g_pending);
			lr_record(g_roms[g_ri]);
			g_st.found++;
			g_st.lr_found++;
			arrived(g_pending, g_roms[g_ri], ART_SRC_LR, false);
		} else {
			g_retry[g_nretry++] = g_ri;
		}
		look(g_ri);
		g_ri++;
		g_phase = P_TRY;
		return 1;
	}

	/* ---- pass two: the catalog, for what pass one could not name ------ */
	case P_INDEX:
		snprintf(g_st.now, sizeof g_st.now, T(S_ART_NOW_CATALOG),
		         g_sys[g_si].folder);
		g_st.src = ART_SRC_LR;
		if (!start_index(remote_nth(g_sys[g_si].folder, g_rem)))
			return next_system(S_ART_WHY_NO_CURL);
		g_phase = P_INDEX_WAIT;
		return 1;

	case P_INDEX_WAIT: {
		int r = net_async_poll();

		if (r == 0) return 1;
		say("art: %s catalog %s: %s\n", g_sys[g_si].folder,
		    remote_nth(g_sys[g_si].folder, g_rem), art_answer());
		/* Distinguished on purpose: a network or TLS failure is not "these
		 * games have no art", and reporting it as one is how a certificate
		 * change gets mistaken for a library full of missing games. */
		/* libretro's listing refused or not there: the mirror's, once. A
		 * refusal (an HTTP error) says its covers are refused too, so the
		 * rest of the run asks the mirror. */
		if (r < 0 && !g_index_mirror) {
			if (net_async_http() >= 400) g_lr_dead = !g_lr_good;
			if (start_index_at(remote_nth(g_sys[g_si].folder, g_rem), true)) return 1;
		}
		if (r < 0)
			return leftover(g_retry, g_nretry,
			                net_async_http() > 0 ? S_ART_WHY_INDEX_REFUSED : S_ART_WHY_INDEX_FAILED);
		if (!parse_index()) return leftover(g_retry, g_nretry, S_ART_WHY_INDEX_BAD);
		g_qi = 0;
		g_phase = P_FUZZY;
		return 1;
	}

	case P_FUZZY:
		if (g_qi >= g_nretry) {
			/* Names have run out for this collection; its checksums are next,
			 * for whatever is still unnamed. Once per collection: the checksum
			 * pass ends by coming back here with g_crc_tried set. */
			if (g_nleft > 0 && !g_crc_tried) {
				g_crc_tried = true;
				memcpy(g_retry, g_left, (size_t)g_nleft * sizeof g_left[0]);
				g_nretry = g_nleft;
				g_nleft = 0;
				g_qi = 0;
				g_phase = P_DAT;
				return 1;
			}
			/* Another collection for this shelf, and something still unnamed?
			 * Try it before calling anything missing. A game is only missing
			 * once every catalog its machine has has been asked. */
			if (g_nleft > 0 && remote_nth(g_sys[g_si].folder, g_rem + 1)) {
				memcpy(g_retry, g_left, (size_t)g_nleft * sizeof g_left[0]);
				g_nretry = g_nleft;
				g_nleft = 0;
				g_qi = 0;
				g_rem++;
				g_crc_tried = false;
				g_phase = P_INDEX;
				return 1;
			}
			{
				int n = g_nleft;

				g_nleft = 0;
				return leftover(g_left, n, NO_WHY);
			}
		}
		if (!art_paths(dir, g_roms[g_retry[g_qi]], media, sizeof media,
		               dest, sizeof dest)) {
			g_st.missing++;
			g_qi++;
			return 1;
		}
		if (!match(g_roms[g_retry[g_qi]], hitbuf, sizeof hitbuf)) {
			g_left[g_nleft++] = g_retry[g_qi];
			snprintf(g_st.now, sizeof g_st.now, T(S_ART_NOW_NO_ART),
			         g_roms[g_retry[g_qi]]);
			g_qi++;
			return 1;
		}
		snprintf(g_st.now, sizeof g_st.now, "%s", g_roms[g_retry[g_qi]]);
		card2io_mkdir(media, 0777);
		if (!start_image(remote_nth(g_sys[g_si].folder, g_rem), hitbuf, dest)) {
			g_left[g_nleft++] = g_retry[g_qi];
			g_qi++;
			return 1;
		}
		g_phase = P_FUZZY_WAIT;
		return 1;

	case P_FUZZY_WAIT: {
		int r = image_poll();

		if (r == 0) return 1;
		say("art: %s from libretro as \"%s\": %s, %s\n", g_roms[g_retry[g_qi]],
		    g_asked, r > 0 ? "found" : "not there", art_answer());
		if (r > 0) {
			art_shrink(g_pending);
			lr_record(g_roms[g_retry[g_qi]]);
			g_st.found++;
			g_st.lr_found++;
			arrived(g_pending, g_roms[g_retry[g_qi]], ART_SRC_LR, false);
		} else {
			g_left[g_nleft++] = g_retry[g_qi];
		}
		g_qi++;
		g_phase = P_FUZZY;
		return 1;
	}

	/* ---- pass three: the checksum, for what no name reached ----------- */
	case P_DAT:
		snprintf(g_st.now, sizeof g_st.now, T(S_ART_NOW_CHECKSUMS),
		         g_sys[g_si].folder);
		free(g_dat);
		g_dat = NULL;
		/* Without the list every game below simply stays unnamed, which is
		 * where it was before this pass existed. */
		g_phase = start_dat(remote_nth(g_sys[g_si].folder, g_rem))
		          ? P_DAT_WAIT : P_CRC;
		return 1;

	case P_DAT_WAIT: {
		int r = net_async_poll();

		if (r == 0) return 1;
		say("art: %s checksum list: %s\n", g_sys[g_si].folder, art_answer());
		if (r > 0) load_dat();
		g_phase = P_CRC;
		return 1;
	}

	case P_CRC: {
		char     dname[NAME_MAX_];
		uint32_t crc;
		int      ri;

		/* Done: back to the end of the fuzzy pass, which now knows the
		 * checksums have had their turn. */
		if (g_qi >= g_nretry) { g_phase = P_FUZZY; return 1; }
		ri = g_retry[g_qi];
		if (!art_paths(dir, g_roms[ri], media, sizeof media, dest, sizeof dest)) {
			g_left[g_nleft++] = ri;
			g_qi++;
			return 1;
		}
		/* Logged, because a checksum that names a game is a claim worth
		 * being able to check: it says which file became which cover. And
		 * where the checksum names nothing, the loose pass, last of all. */
		if (g_dat && art_rom_crc_at(dir, ri, g_sys[g_si].exts, &crc) &&
		    dat_name(crc, dname, sizeof dname) && match(dname, hitbuf, sizeof hitbuf)) {
			fprintf(stderr, "art: %s is %s by checksum, cover %s\n",
			        g_roms[ri], dname, hitbuf);
		} else if (match_loose(g_roms[ri], hitbuf, sizeof hitbuf)) {
			fprintf(stderr, "art: %s loosely, cover %s\n", g_roms[ri], hitbuf);
		} else {
			g_left[g_nleft++] = ri;
			g_qi++;
			return 1;
		}
		snprintf(g_st.now, sizeof g_st.now, "%s", g_roms[ri]);
		card2io_mkdir(media, 0777);
		if (!start_image(remote_nth(g_sys[g_si].folder, g_rem), hitbuf, dest)) {
			g_left[g_nleft++] = ri;
			g_qi++;
			return 1;
		}
		g_phase = P_CRC_WAIT;
		return 1;
	}

	case P_CRC_WAIT: {
		int r = image_poll();

		if (r == 0) return 1;
		say("art: %s from libretro as \"%s\": %s, %s\n", g_roms[g_retry[g_qi]],
		    g_asked, r > 0 ? "found" : "not there", art_answer());
		if (r > 0) {
			art_shrink(g_pending);
			lr_record(g_roms[g_retry[g_qi]]);
			g_st.found++;
			g_st.lr_found++;
			arrived(g_pending, g_roms[g_retry[g_qi]], ART_SRC_LR, false);
		} else {
			g_left[g_nleft++] = g_retry[g_qi];
		}
		g_qi++;
		g_phase = P_CRC;
		return 1;
	}

	/* ---- pass four: SteamGridDB, for what libretro could not name ----- */
	case P_SGDB: {
		int ri;

		if (g_sgi >= g_nsg || !sg_on()) {
			g_st.missing += g_nsg - g_sgi;
			g_nsg = g_sgi = 0;
			return next_system(g_sg_why);
		}
		if (g_sg_until && time(NULL) < g_sg_until) return 1;
		g_sg_until = 0;
		ri = g_sg[g_sgi];
		if (!art_paths(dir, g_roms[ri], media, sizeof media, dest, sizeof dest)) {
			g_st.missing++;
			look(ri);
			g_sgi++;
			return 1;
		}
		snprintf(g_st.now, sizeof g_st.now, "%s", g_roms[ri]);
		card2io_mkdir(media, 0777);
		/* No title to search by: a stem that is all tags */
		if (!sgdb_run_begin(g_roms[ri], dest)) {
			g_st.missing++;
			look(ri);
			g_sgi++;
			return 1;
		}
		g_phase = P_SGDB_WAIT;
		return 1;
	}

	case P_SGDB_WAIT: {
		int r = sgdb_run_step();

		if (r == 1) return 1;
		if (r == 0) {
			art_source as = { .src = AS_SG, .kind = AK_FAN };

			g_st.found++;
			g_st.sg_found++;
			if (art_paths(dir, g_roms[g_sg[g_sgi]], media, sizeof media, dest, sizeof dest)) {
				mf_file_record(g_sys[g_si].folder, g_roms[g_sg[g_sgi]], dest, &as);
				arrived(dest, g_roms[g_sg[g_sgi]], ART_SRC_SG, false);
			}
			g_sg_quiet = 0;
			g_sg_retried = false;
			look(g_sg[g_sgi]);
			g_sgi++;
		} else if (sgdb_run_too_many() && !g_sg_retried) {
			/* Not now: the same game once more, after a wait */
			g_sg_retried = true;
			g_sg_until = time(NULL) + SGDB_BUSY_WAIT;
		} else {
			if (sgdb_run_refused())
				sg_stop(S_ART_SG_REFUSED);
			else if (sgdb_run_too_many())
				sg_stop(S_ART_SG_BUSY);
			else if (sgdb_run_no_answer() && ++g_sg_quiet >= 2)
				sg_stop(S_ART_SG_NO_ANSWER);
			if (!sgdb_run_no_answer()) g_sg_quiet = 0;
			g_sg_retried = false;
			g_st.missing++;
			look(g_sg[g_sgi]);
			g_sgi++;
		}
		sgdb_run_cancel();
		g_phase = P_SGDB;
		return 1;
	}
	}
	return 1;
}

void art_status(art_progress *out)
{
	if (!out) return;
	*out = g_st;
	out->ss_stopped = g_ss_stop;
	out->sg_stopped = g_sg_stop;
	/* Why the second source stopped, when nothing worse has been said. It is
	 * a run-level fact rather than a system-level one - the pass stops for
	 * the whole run - so it cannot be written when it happens: the next
	 * system's own report would overwrite it a moment later. */
	if (g_ss_note != NO_WHY && !out->problem[0])
		snprintf(out->problem, sizeof out->problem, "%s", T(g_ss_note));
	if (g_sg_note != NO_WHY && !out->problem[0])
		snprintf(out->problem, sizeof out->problem, "%s", T(g_sg_note));
}
