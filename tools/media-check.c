/* A game's Cover and Video page, the parts a device cannot show you
 * (DESIGN.md 11.34):
 *
 *   make check-media
 *
 *   - where a cover came from (src/artsrc.h): the record's line, read back
 *     as written, a line that is not one refused, and two records the same
 *     picture only when source, kind, region and artist all are;
 *   - Use as Cover and Put Back on a card of small files (src/mediafile.c):
 *     the picture in as the cover, the cover there was to .media/.before,
 *     the records with them, and Put Back swapping both back, twice over;
 *     a game with no cover keeps no Before; a copy that fails changes
 *     nothing;
 *   - an MP4's length from its mvhd, both versions, and none from what is
 *     not one: crafted files (a box of size 0, a 64-bit size past the file
 *     or under its header, a box past its parent or the file, an empty or
 *     short mvhd, 5000 boxes before the moov) all say -1, read in bounds
 *     (the check is built with AddressSanitizer and UBSan where the
 *     compiler has them).
 *
 * And whether there is a network to ask (mf_unreachable): begun offline,
 * or every source asked gave no answer, as on a Pixel 2 with no Wi-Fi
 * adapter whose USB cable's network is up.
 *
 * And the power that goes at each step of a change of covers: the one from
 * before the screenshots is never lost, and never said to be one of them. A
 * change beside another thread's transaction on the library works, and leaves
 * that one open.
 *
 * Links src/mediafile.c (by tools/media-cut.c), src/artsrc.c and src/db.c, and not SDL or the
 * network.
 */
#include "../src/artsrc.h"
#include "../src/db.h"
#include "../src/mediafetch.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static char root[] = "/tmp/zyperos-media-check-XXXXXX";
static int failures;

#define CHECK(c, ...) do { if (!(c)) { printf("  FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); putchar('\n'); failures++; } } while (0)

static void put(const char *path, const char *text)
{
	FILE *f = fopen(path, "wb");

	if (f) { fputs(text, f); fclose(f); }
}

static bool holds(const char *path, const char *text)
{
	char buf[256] = "";
	FILE *f = fopen(path, "rb");
	size_t n;

	if (!f) return false;
	n = fread(buf, 1, sizeof buf - 1, f);
	fclose(f);
	buf[n] = '\0';
	return !strcmp(buf, text);
}

static void records(void)
{
	art_source a = { .src = AS_SS, .kind = AK_BOX, .region = "us", .by = "" }, b, c;
	char line[256];

	printf("where a cover came from, as a line:\n");
	CHECK(artsrc_format(&a, line, sizeof line) && !strcmp(line, "ss|box|us|"), "wrote \"%s\"", line);
	CHECK(artsrc_parse(line, &b) && artsrc_same(&a, &b), "read back as written");
	a = (art_source){ .src = AS_SG, .kind = AK_FAN, .region = "", .by = "Midgarsormr" };
	CHECK(artsrc_format(&a, line, sizeof line) && artsrc_parse(line, &b) && artsrc_same(&a, &b) &&
	      !strcmp(b.by, "Midgarsormr"), "an artist kept: \"%s\"", line);
	a = (art_source){ .src = AS_LR, .kind = AK_BOX, .region = "", .by = "Pipe|Name" };
	CHECK(!artsrc_format(&a, line, sizeof line), "a name with | in it is not written");
	CHECK(!artsrc_parse("xx|box||", &b) && b.src == AS_NONE, "a source it does not know is none");
	CHECK(!artsrc_parse("ss|poster||", &b), "nor a kind");
	CHECK(!artsrc_parse("ss|box", &b), "nor half a line");
	a = (art_source){ .src = AS_SS, .kind = AK_BOX, .region = "us", .size = 9000, .small = 4000 };
	CHECK(artsrc_format(&a, line, sizeof line) && !strcmp(line, "ss|box|us||9000 4000") && artsrc_parse(line, &b) && artsrc_same(&a, &b) &&
	      artsrc_of(&b, 9000) && artsrc_of(&b, 4000) && !artsrc_of(&b, 5000), "and the file it is of, in both its sizes");
	CHECK(artsrc_parse("ss|box|us|", &b) && !artsrc_of(&b, 0), "a line with no size is of no file it knows");
	a = (art_source){ .src = AS_SS, .kind = AK_BOX, .region = "us", .by = "" };
	c = (art_source){ .src = AS_SS, .kind = AK_BOX, .region = "jp", .by = "" };
	CHECK(!artsrc_same(&a, &c), "another region is another picture");
	c = (art_source){ .src = AS_LR, .kind = AK_BOX, .region = "us", .by = "" };
	CHECK(!artsrc_same(&a, &c), "another source too");
	b.src = AS_NONE;
	CHECK(!artsrc_same(&b, &b), "and no record is the same as nothing");
	CHECK(!strcmp(artsrc_name(AS_SS), "ScreenScraper") && !strcmp(artsrc_name(AS_LR), "libretro") &&
	      !strcmp(artsrc_name(AS_SG), "SteamGridDB"), "the sources by their own names");
}

static void use_and_put_back(void)
{
	char roms[600], dest[1600], before[1600], from[700], p[1600];
	art_source us = { .src = AS_SS, .kind = AK_BOX, .region = "us", .by = "" }, jp = { .src = AS_LR, .kind = AK_BOX, .region = "", .by = "Game (Japan)" }, got;
	struct stat st;

	printf("Use as Cover and Put Back on a card:\n");
	snprintf(roms, sizeof roms, "%s/Roms", root);
	snprintf(p, sizeof p, "%s/SNES", roms);
	mkdir(roms, 0777);
	mkdir(p, 0777);
	snprintf(from, sizeof from, "%s/offer.img", root);

	/* A game with no cover: the picture comes in, nothing goes to Before */
	put(from, "us-box");
	CHECK(mf_file_use(roms, "SNES", "Game", from, &us, dest, sizeof dest), "the first cover came in");
	CHECK(holds(dest, "us-box"), "as the cover");
	CHECK(mf_before_path(roms, "SNES", "Game", before, sizeof before) && stat(before, &st) != 0,
	      "and nothing is Before, as nothing was there");
	CHECK(artsrc_get("SNES", "Game", &got) && artsrc_same(&got, &us), "recorded as ScreenScraper's");
	CHECK(!artsrc_get_before("SNES", "Game", &got), "and no record of a Before");
	CHECK(!mf_file_put_back(roms, "SNES", "Game"), "Put Back has nothing to put back");

	/* Another: the one there was goes to Before, its record with it */
	put(from, "jp-box");
	CHECK(mf_file_use(roms, "SNES", "Game", from, &jp, dest, sizeof dest), "a second cover came in");
	CHECK(holds(dest, "jp-box") && holds(before, "us-box"), "the first is Before now");
	CHECK(artsrc_get("SNES", "Game", &got) && artsrc_same(&got, &jp), "the shelf's record is the second's");
	CHECK(artsrc_get_before("SNES", "Game", &got) && artsrc_same(&got, &us), "Before's the first's");
	snprintf(p, sizeof p, "%s/SNES/.media/Game.png.pick", roms);
	CHECK(stat(p, &st) != 0, "and the copy it came in as is gone");

	/* Put Back, and back again */
	CHECK(mf_file_put_back(roms, "SNES", "Game"), "Put Back");
	CHECK(holds(dest, "us-box") && holds(before, "jp-box"), "the two changed places");
	CHECK(artsrc_get("SNES", "Game", &got) && artsrc_same(&got, &us) &&
	      artsrc_get_before("SNES", "Game", &got) && artsrc_same(&got, &jp), "and their records");
	CHECK(mf_file_put_back(roms, "SNES", "Game") && holds(dest, "jp-box") && holds(before, "us-box"),
	      "and back again: one level, either way");

	/* A copy that cannot be made changes nothing */
	snprintf(from, sizeof from, "%s/not-there.img", root);
	CHECK(!mf_file_use(roms, "SNES", "Game", from, &us, dest, sizeof dest), "a picture that is not there");
	CHECK(holds(dest, "jp-box") && holds(before, "us-box"), "leaves the cover and Before as they were");
	CHECK(artsrc_get("SNES", "Game", &got) && artsrc_same(&got, &jp), "and the record");

	artsrc_forget("SNES", "Game");
	CHECK(!artsrc_get("SNES", "Game", &got) && !artsrc_get_before("SNES", "Game", &got),
	      "a deleted game's records go");
}

/* A screenshot of the game as its cover (its details, Album): however many are
 * tried, the way back is to the cover from before them */
static void own_shots(void)
{
	char roms[600], dest[1600], before[1600], one[700], two[700];
	art_source us = { .src = AS_SS, .kind = AK_BOX, .region = "us", .by = "" }, got;
	struct stat st;

	printf("a screenshot of the game's own as its cover:\n");
	snprintf(roms, sizeof roms, "%s/Roms", root);
	snprintf(one, sizeof one, "%s/one.png", root);
	snprintf(two, sizeof two, "%s/two.png", root);
	put(one, "shot-one");
	put(two, "the-second-shot");
	CHECK(mf_before_path(roms, "SNES", "Own", before, sizeof before), "Before has a path");

	/* Over a cover from a source */
	{
		char from[700];

		snprintf(from, sizeof from, "%s/offer.img", root);
		put(from, "us-box");
		CHECK(mf_file_use(roms, "SNES", "Own", from, &us, dest, sizeof dest), "a cover to start from");
	}
	CHECK(mf_file_own_when(roms, "SNES", "Own") == -1 && !mf_file_own_off(roms, "SNES", "Own"), "which is no screenshot");
	CHECK(mf_file_use_own(roms, "SNES", "Own", one, 1000, dest, sizeof dest), "the first shot is the cover");
	CHECK(holds(dest, "shot-one") && holds(before, "us-box"), "the box is Before");
	CHECK(mf_file_own_when(roms, "SNES", "Own") == 1000, "and it is known as that shot");
	CHECK(mf_file_use_own(roms, "SNES", "Own", two, 2000, dest, sizeof dest), "the second in its place");
	CHECK(holds(dest, "the-second-shot") && holds(before, "us-box"), "Before is the box still, not the first shot");
	CHECK(mf_file_own_when(roms, "SNES", "Own") == 2000, "and it is known as the second");
	CHECK(mf_file_put_back(roms, "SNES", "Own") && holds(dest, "us-box"), "Put Back is the box");
	CHECK(mf_file_own_when(roms, "SNES", "Own") == -1 && artsrc_get("SNES", "Own", &got) && artsrc_same(&got, &us),
	      "ScreenScraper's again, as it was recorded");

	/* art_shrink, later and on its own thread, makes the file another size */
	{
		char small[700];
		struct stat was;

		snprintf(small, sizeof small, "%s/small.png", root);
		CHECK(mf_file_use_own(roms, "SNES", "Own", one, 1000, dest, sizeof dest) && stat(dest, &was) == 0, "a shot over the box");
		put(small, "s1");
		CHECK(mf_file_shrunk(dest, small, &was) && holds(dest, "s1"), "made smaller");
		CHECK(mf_file_own_when(roms, "SNES", "Own") == 1000, "it is that shot still");
		CHECK(mf_file_use_own(roms, "SNES", "Own", two, 2000, dest, sizeof dest) && holds(before, "us-box"), "and the box Before, when another takes its place");
		put(small, "s1");
		CHECK(!mf_file_shrunk(dest, small, &was) && holds(dest, "the-second-shot"), "the first made smaller too late is not put over the second");
		CHECK(stat(dest, &was) == 0 && mf_file_put_back(roms, "SNES", "Own") && !mf_file_shrunk(dest, small, &was) && holds(dest, "us-box"),
		      "nor over the box put back");
	}

	/* A source's cover over a screenshot: the box is Before still */
	{
		char from[700];
		art_source jp = { .src = AS_SS, .kind = AK_BOX, .region = "jp", .by = "" };

		CHECK(mf_file_use_own(roms, "SNES", "Own", one, 1000, dest, sizeof dest), "a shot over the box");
		snprintf(from, sizeof from, "%s/offer2.img", root);
		put(from, "jp-box");
		CHECK(mf_file_use(roms, "SNES", "Own", from, &jp, dest, sizeof dest) && holds(dest, "jp-box") && holds(before, "us-box"),
		      "a source's cover over the shot leaves the first one Before");
		CHECK(artsrc_get("SNES", "Own", &got) && artsrc_same(&got, &jp) && artsrc_get_before("SNES", "Own", &got) &&
		      artsrc_same(&got, &us), "each with its own record");
		CHECK(mf_file_put_back(roms, "SNES", "Own") && holds(dest, "us-box"), "and Put Back is that one");
	}

	/* A picture put there by hand since is no screenshot of the list: kept */
	CHECK(mf_file_use_own(roms, "SNES", "Own", one, 1000, dest, sizeof dest), "a shot again");
	put(dest, "somebody's own picture");
	CHECK(mf_file_own_when(roms, "SNES", "Own") == -1, "another file in its place is not the shot");
	CHECK(mf_file_use_own(roms, "SNES", "Own", two, 2000, dest, sizeof dest) && holds(before, "somebody's own picture"),
	      "and goes to Before when a shot takes its place");
	CHECK(!mf_file_use_own(roms, "SNES", "Own", "/nonexistent/x.png", 1000, dest, sizeof dest) && holds(dest, "the-second-shot"),
	      "a shot that is gone changes nothing");

	/* A game that had none goes back to none */
	CHECK(mf_file_use_own(roms, "SNES", "Bare", one, 1000, dest, sizeof dest), "a game with no cover");
	CHECK(mf_before_path(roms, "SNES", "Bare", before, sizeof before) && stat(before, &st) != 0, "has nothing Before");
	CHECK(mf_file_use_own(roms, "SNES", "Bare", two, 2000, dest, sizeof dest) && stat(before, &st) != 0, "nor after a second");
	CHECK(mf_file_own_off(roms, "SNES", "Bare") && stat(dest, &st) != 0, "and goes back to none");
	CHECK(!artsrc_get("SNES", "Bare", &got) && holds(two, "the-second-shot"), "no record left, the screenshot where it was");
}

/* A cover the player put there, which no source can give again */
static void hand_kept(void)
{
	char roms[600], dest[1600], before[1600], from[700];
	art_source us = { .src = AS_SS, .kind = AK_BOX, .region = "us" }, lr = { .src = AS_LR, .kind = AK_BOX, .by = "Game" }, got;
	struct stat st;

	printf("a cover the player put there:\n");
	snprintf(roms, sizeof roms, "%s/Roms", root);
	snprintf(from, sizeof from, "%s/offer.img", root);
	CHECK(mf_media_path(roms, "SNES", "Hand", ".png", dest, sizeof dest) &&
	      mf_before_path(roms, "SNES", "Hand", before, sizeof before), "its paths");
	put(dest, "the player's own");
	put(from, "us-box");
	CHECK(mf_file_use(roms, "SNES", "Hand", from, &us, dest, sizeof dest) && holds(before, "the player's own"), "a source's in its place: it is Before");
	put(from, "lr-cover");
	CHECK(mf_file_use(roms, "SNES", "Hand", from, &lr, dest, sizeof dest) && holds(dest, "lr-cover") && holds(before, "the player's own"),
	      "a second source's: it is Before still");
	CHECK(artsrc_get("SNES", "Hand", &got) && artsrc_same(&got, &lr) && !artsrc_get_before("SNES", "Hand", &got), "the shelf's record the second's, Before with none");
	CHECK(mf_file_put_back(roms, "SNES", "Hand") && holds(dest, "the player's own") && holds(before, "lr-cover"), "Put Back is the player's");
	CHECK(mf_file_use(roms, "SNES", "Hand", from, &us, dest, sizeof dest) && holds(before, "the player's own"), "and from there it is Before again");

	/* Another of the player's own, put over the source's by hand since */
	put(dest, "a newer one of the player's");
	CHECK(mf_file_use(roms, "SNES", "Hand", from, &us, dest, sizeof dest) && holds(before, "a newer one of the player's"),
	      "one put over the source's by hand is not taken for it");
	CHECK(!artsrc_get_before("SNES", "Hand", &got), "nor does the source's record go with it");

	/* A record from before sizes were kept, and a run's */
	artsrc_set("SNES", "Hand", &us);
	CHECK(artsrc_get("SNES", "Hand", &got) && got.size == 0 && mf_file_use(roms, "SNES", "Hand", from, &lr, dest, sizeof dest) &&
	      holds(before, "a newer one of the player's"), "an older record is taken at its word");
	put(dest, "a run's cover");
	mf_file_record("SNES", "Hand", dest, &lr);
	CHECK(stat(dest, &st) == 0 && artsrc_get("SNES", "Hand", &got) && got.size == (long long)st.st_size &&
	      mf_file_use(roms, "SNES", "Hand", from, &us, dest, sizeof dest) && holds(before, "a newer one of the player's"), "a run's is a source's too");
}

/* ---- the power ----------------------------------------------------------- */

extern int media_cut;                 /* tools/media-cut.c */
static const char *g_me;

#define REAL "the real cover, nowhere else"

/* One change of the game Cut's cover, by a program that the power takes */
static int change(const char *what, int at)
{
	char roms[600], from[700], dest[1600];
	struct stat was;

	snprintf(roms, sizeof roms, "%s/Roms", root);
	snprintf(from, sizeof from, "%s/%s", root, !strcmp(what, "one") ? "one.png" : !strcmp(what, "two") ? "two.png" : "less.png");
	if (!mf_media_path(roms, "SNES", "Cut", ".png", dest, sizeof dest)) return 1;
	media_cut = at;
	if (!strcmp(what, "back")) return !mf_file_put_back(roms, "SNES", "Cut");
	if (!strcmp(what, "less")) return stat(dest, &was) != 0 || !mf_file_shrunk(dest, from, &was);
	if (!strcmp(what, "ss") || !strcmp(what, "lr")) {
		const art_source as = { .src = !strcmp(what, "ss") ? AS_SS : AS_LR, .kind = AK_BOX };

		snprintf(from, sizeof from, "%s/%s", root, !strcmp(what, "ss") ? "one.png" : "two.png");
		return !mf_file_use(roms, "SNES", "Cut", from, &as, dest, sizeof dest);
	}
	return !mf_file_use_own(roms, "SNES", "Cut", from, !strcmp(what, "one") ? 1000 : 2000, dest, sizeof dest);
}

/* What was done before, what the power goes in, and what after: the real cover
 * is there each time, no screenshot, and Put Back's in the end */
static void power(const char *before_it, const char *what, const char *next, bool again)
{
	char roms[600], dest[1600], before[1600], p[1600], cmd[1500];
	int st, at = 0;
	art_source as;

	snprintf(roms, sizeof roms, "%s/Roms", root);
	mf_media_path(roms, "SNES", "Cut", ".png", dest, sizeof dest);
	mf_before_path(roms, "SNES", "Cut", before, sizeof before);
	do {
		at++;
		unlink(before);
		mf_media_path(roms, "SNES", "Cut", ".png.swap", p, sizeof p);
		unlink(p);
		artsrc_forget("SNES", "Cut");
		put(dest, REAL);
		snprintf(p, sizeof p, "%s/one.png", root); put(p, "the first shot");
		snprintf(p, sizeof p, "%s/two.png", root); put(p, "the second one, larger");
		snprintf(p, sizeof p, "%s/less.png", root); put(p, "less");
		if (*before_it && change(before_it, 0)) { CHECK(false, "%s before it", before_it); return; }
		snprintf(cmd, sizeof cmd, "'%s' --cut %d %s '%s'", g_me, at, what, root);
		st = system(cmd);
		st = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
		CHECK(st == 9 || st == 0, "%s, %d: %d", what, at, st);
		CHECK(holds(dest, REAL) || holds(before, REAL), "%s after %s, the power gone at %d: the real cover is there", what, before_it, at);
		if (holds(dest, REAL)) {
			CHECK(mf_file_own_when(roms, "SNES", "Cut") == -1, "%s, %d: and is no screenshot", what, at);
			mf_file_settle(roms, "SNES", "Cut");
			CHECK(!artsrc_get("SNES", "Cut", &as), "%s, %d: nor said to be", what, at);
		}
		/* Straight on, by another cover, or by Put Back first */
		if (again && holds(before, REAL)) CHECK(change("back", 0) == 0 && holds(dest, REAL), "%s, %d: Put Back is the real one", what, at);
		if (again && st == 9 && stat(before, &(struct stat){ 0 }) == 0) change("back", 0);
		change(next, 0);
		CHECK(holds(before, REAL), "%s after %s, %d%s: the next one leaves it Before", what, before_it, at, again ? ", put back and forth" : "");
		CHECK(change("back", 0) == 0 && holds(dest, REAL), "%s after %s, %d: and Put Back gives it", what, before_it, at);
	} while (st == 9);
	CHECK(at > 1, "%s: the power went in it", what);
}

static void power_cuts(void)
{
	printf("the power gone at each step:\n");
	for (int again = 0; again < 2; again++) {
		power("", "one", "two", again);
		power("one", "two", "two", again);
		power("one", "less", "two", again);
		power("one", "back", "two", again);
		/* The same with two sources, and from one to the other */
		power("", "ss", "lr", again);
		power("ss", "lr", "ss", again);
		power("ss", "less", "lr", again);
		power("ss", "back", "lr", again);
		power("one", "ss", "lr", again);
		power("ss", "one", "lr", again);
	}
}

/* A new game Cut: the real cover on its shelf and nothing else */
static void fresh(char *roms, char *dest, char *before)
{
	char p[1600];

	snprintf(roms, 600, "%s/Roms", root);
	mf_media_path(roms, "SNES", "Cut", ".png", dest, 1600);
	mf_before_path(roms, "SNES", "Cut", before, 1600);
	unlink(before);
	artsrc_forget("SNES", "Cut");
	put(dest, REAL);
	snprintf(p, sizeof p, "%s/one.png", root); put(p, "the first shot");
	snprintf(p, sizeof p, "%s/two.png", root); put(p, "the second one, larger");
}

/* The card may have a change's records and not its files, moved after them:
 * Put Back's, with the screenshot still on the shelf */
static void records_first(void)
{
	char roms[600], dest[1600], before[1600];
	art_source now, was;

	fresh(roms, dest, before);
	CHECK(change("one", 0) == 0 && holds(before, REAL), "a screenshot in its place");
	artsrc_get("SNES", "Cut", &now);
	artsrc_get_before("SNES", "Cut", &was);
	artsrc_records("SNES", "Cut", &was, &now);
	CHECK(change("two", 0) == 0 && holds(before, REAL), "Put Back's records with no file moved: the real cover stays Before");
	CHECK(change("back", 0) == 0 && holds(dest, REAL), "and Put Back gives it");
}

/* Another thread's transaction on the library, as a gamelist's import has */
static void beside_another(void)
{
	char roms[600], dest[1600], before[1600], v[8];
	art_source as;

	printf("while another has a transaction:\n");
	fresh(roms, dest, before);
	CHECK(db_begin(db_lib()), "a transaction open");
	db_set_str(db_lib(), "media-check", "1");
	CHECK(change("one", 0) == 0 && holds(dest, "the first shot") && holds(before, REAL), "a pick works");
	db_set_str(db_lib(), "media-check", "2");
	CHECK(db_commit(db_lib()), "and the other's is still its own to end");
	CHECK(db_get_str(db_lib(), "media-check", v, sizeof v, "") && !strcmp(v, "2"), "with all it wrote");
	CHECK(artsrc_get("SNES", "Cut", &as) && as.src == AS_OWN, "and the pick's record");
	CHECK(db_begin(db_lib()), "one more open");
	CHECK(change("back", 0) == 0 && holds(dest, REAL), "Put Back works");
	CHECK(db_commit(db_lib()), "and it ends too");
}

static void be32(unsigned char *p, uint32_t v)
{
	p[0] = (unsigned char)(v >> 24); p[1] = (unsigned char)(v >> 16);
	p[2] = (unsigned char)(v >> 8);  p[3] = (unsigned char)v;
}

/* ftyp, then free, then moov holding a trak stand-in before its mvhd */
static void write_mp4(const char *path, int version, uint32_t scale, uint64_t dur)
{
	unsigned char b[256];
	int n = 0, moov, mvhd_len = version ? 8 + 4 + 16 + 4 + 8 : 8 + 4 + 8 + 4 + 4;
	FILE *f = fopen(path, "wb");

	memset(b, 0, sizeof b);
	be32(b + n, 16); memcpy(b + n + 4, "ftypisom", 8); n += 16;
	be32(b + n, 12); memcpy(b + n + 4, "free", 4); n += 12;
	moov = n;
	memcpy(b + n + 4, "moov", 4); n += 8;
	be32(b + n, 16); memcpy(b + n + 4, "trak", 4); n += 16;
	be32(b + n, (uint32_t)mvhd_len); memcpy(b + n + 4, "mvhd", 4);
	b[n + 8] = (unsigned char)version;
	if (version) {
		be32(b + n + 8 + 4 + 16, scale);
		be32(b + n + 8 + 4 + 16 + 4, (uint32_t)(dur >> 32));
		be32(b + n + 8 + 4 + 16 + 8, (uint32_t)dur);
	} else {
		be32(b + n + 8 + 4 + 8, scale);
		be32(b + n + 8 + 4 + 8 + 4, (uint32_t)dur);
	}
	n += mvhd_len;
	be32(b + moov, (uint32_t)(n - moov));
	if (f) { fwrite(b, 1, (size_t)n, f); fclose(f); }
}

static void lengths(void)
{
	char p[700];

	printf("an MP4's length:\n");
	snprintf(p, sizeof p, "%s/v0.mp4", root);
	write_mp4(p, 0, 600, 7300);
	CHECK(mf_mp4_seconds(p) == 12, "version 0: %d s, not 12", mf_mp4_seconds(p));
	snprintf(p, sizeof p, "%s/v1.mp4", root);
	write_mp4(p, 1, 1000, 30500);
	CHECK(mf_mp4_seconds(p) == 31, "version 1: %d s, not 31 (rounded)", mf_mp4_seconds(p));
	snprintf(p, sizeof p, "%s/not.mp4", root);
	put(p, "<html>a refusal's page</html>");
	CHECK(mf_mp4_seconds(p) == -1, "a page is no video");
	CHECK(mf_mp4_seconds("/nonexistent/x.mp4") == -1, "nor nothing");
}

/* ---- crafted files: a snap is whatever a server sent ----------------------- */

static unsigned char buf[64 * 1024];
static size_t blen;

static void b_box(uint32_t size, const char *type)
{
	be32(buf + blen, size);
	memcpy(buf + blen + 4, type, 4);
	blen += 8;
}

static void b_bytes(const void *p, size_t n)
{
	memcpy(buf + blen, p, n);
	blen += n;
}

static void b_zero(size_t n)
{
	memset(buf + blen, 0, n);
	blen += n;
}

static int crafted(const char *name)
{
	char p[700];
	FILE *f;

	snprintf(p, sizeof p, "%s/%s.mp4", root, name);
	if ((f = fopen(p, "wb"))) { fwrite(buf, 1, blen, f); fclose(f); }
	return mf_mp4_seconds(p);
}

static void crafted_files(void)
{
	static const unsigned char huge[8] = { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xf0 };
	static const unsigned char tiny[8] = { 0, 0, 0, 0, 0, 0, 0, 15 };
	int i, s;

	printf("crafted files, each no length and nothing read past the file:\n");

	/* A first box of size 0 runs to the file's end: no moov after it */
	blen = 0;
	b_box(0, "ftyp");
	b_zero(16);
	CHECK((s = crafted("size0")) == -1, "a box of size 0 at the top: %d", s);

	/* Size 1 and a 64-bit size far past the file */
	blen = 0;
	b_box(1, "moov");
	b_bytes(huge, 8);
	b_zero(32);
	CHECK((s = crafted("huge")) == -1, "a 64-bit size past LONG_MAX: %d", s);

	/* Size 1 and a 64-bit size shorter than its own header */
	blen = 0;
	b_box(1, "moov");
	b_bytes(tiny, 8);
	b_zero(32);
	CHECK((s = crafted("under")) == -1, "a 64-bit size under its header: %d", s);

	/* An mvhd whose 64-bit size is negative as a long: its length must not
	 * become a read of the whole address space */
	{
		static const unsigned char neg[8] = { 0x80, 0, 0, 0, 0, 0, 0, 0x30 };

		blen = 0;
		b_box(72, "moov");
		b_box(1, "mvhd");
		b_bytes(neg, 8);
		b_zero(48);
		CHECK((s = crafted("mvhd-negative")) == -1, "an mvhd of a negative size: %d", s);
	}

	/* A box that says it is longer than the file */
	blen = 0;
	b_box(16, "ftyp");
	b_zero(8);
	b_box(1000, "moov");
	b_box(28, "mvhd");
	b_zero(20);
	CHECK((s = crafted("past")) == -1, "a moov past the file's end: %d", s);

	/* An mvhd past its moov */
	blen = 0;
	b_box(16, "moov");
	b_box(28, "mvhd");
	b_zero(20);
	CHECK((s = crafted("past-parent")) == -1, "an mvhd past its moov: %d", s);

	/* An mvhd with no body, a few bytes of one, and version 1 cut short */
	blen = 0;
	b_box(16, "moov");
	b_box(8, "mvhd");
	CHECK((s = crafted("mvhd-empty")) == -1, "an empty mvhd: %d", s);
	blen = 0;
	b_box(20, "moov");
	b_box(12, "mvhd");
	b_zero(4);
	CHECK((s = crafted("mvhd-tiny")) == -1, "an mvhd of 4 bytes: %d", s);
	blen = 0;
	b_box(36, "moov");
	b_box(28, "mvhd");
	b_zero(20);
	buf[16] = 1;                       /* version 1 wants 32 */
	CHECK((s = crafted("mvhd-v1-short")) == -1, "version 1 in 20 bytes: %d", s);

	/* A box shorter than a header */
	blen = 0;
	b_box(4, "free");
	b_zero(4);
	b_box(36, "moov");
	CHECK((s = crafted("short-box")) == -1, "a box of 4 bytes: %d", s);

	/* More boxes than any file has, before the moov: the walk stops */
	blen = 0;
	for (i = 0; i < 5000; i++) b_box(8, "free");
	b_box(36, "moov");
	b_box(28, "mvhd");
	b_zero(20);
	be32(buf + blen - 8, 600);
	be32(buf + blen - 4, 6000);
	CHECK((s = crafted("many")) == -1, "5000 boxes before the moov: %d", s);

	/* A scale of 0, and a 64-bit duration that is no int of seconds */
	blen = 0;
	b_box(36, "moov");
	b_box(28, "mvhd");
	b_zero(20);
	CHECK((s = crafted("scale0")) == -1, "a timescale of 0: %d", s);
	blen = 0;
	b_box(48, "moov");
	b_box(40, "mvhd");
	b_zero(32);
	buf[16] = 1;
	be32(buf + 16 + 20, 1);
	be32(buf + 16 + 24, 0xffffffffu);
	be32(buf + 16 + 28, 0xffffffffu);
	CHECK((s = crafted("forever")) == -1, "a duration past an int: %d", s);
}

/* No network, whatever an interface says: the page's offline state */
static void unreachable(void)
{
	mf_state st;
	int i;

	printf("no network to ask:\n");
	memset(&st, 0, sizeof st);
	st.offline = true;
	CHECK(mf_unreachable(&st), "begun offline");

	memset(&st, 0, sizeof st);
	for (i = 0; i < AS_SOURCES; i++) st.q[i] = MFQ_WAIT;
	CHECK(!mf_unreachable(&st), "not while the sources wait to be asked");

	/* A Pixel 2 with no adapter: the cable's network is up, and every
	 * request ends with curl unable to resolve the host */
	st.q[AS_LR] = MFQ_NO_ANSWER;
	st.q[AS_SS] = MFQ_ASKING;
	st.q[AS_SG] = MFQ_WAIT;
	CHECK(!mf_unreachable(&st), "not while one is still asked");
	st.q[AS_SS] = MFQ_NO_ANSWER;
	st.q[AS_SG] = MFQ_OFF;
	CHECK(mf_unreachable(&st), "every source asked gave no answer, the one with no key not asked");
	st.q[AS_SG] = MFQ_NO_ANSWER;
	CHECK(mf_unreachable(&st), "all three gave no answer");

	/* A port, which libretro and ScreenScraper have nothing for whatever
	 * the network: SteamGridDB alone was asked, and with no key nobody was */
	st.q[AS_LR] = st.q[AS_SS] = MFQ_NOT_HERE;
	CHECK(mf_unreachable(&st), "a port: the one source that has its system gave no answer");
	st.q[AS_SG] = MFQ_OFF;
	CHECK(!mf_unreachable(&st), "a port with no SteamGridDB key: nobody was asked, so not offline");
	st.q[AS_LR] = st.q[AS_SG] = MFQ_NO_ANSWER;

	/* An answer of any kind is a network */
	st.q[AS_SS] = MFQ_UNKNOWN;
	CHECK(!mf_unreachable(&st), "ScreenScraper answered: a network, and nothing found");
	st.q[AS_SS] = MFQ_NONE;
	CHECK(!mf_unreachable(&st), "an answer with no match is a network");
	st.q[AS_SS] = MFQ_NO_ANSWER;
	st.n = 1;
	CHECK(!mf_unreachable(&st), "a picture came: a network");
	st.n = 0;
	st.video_offer = true;
	CHECK(!mf_unreachable(&st), "a video on offer: a network");
	st.video_offer = false;
	for (i = 0; i < AS_SOURCES; i++) st.q[i] = MFQ_OFF;
	CHECK(!mf_unreachable(&st), "nothing asked at all (no collection, account or key) is not offline");
}

int main(int argc, char **argv)
{
	char dev[700], lib[700];

	g_me = argv[0];
	if (argc == 5 && !strcmp(argv[1], "--cut")) snprintf(root, sizeof root, "%s", argv[4]);
	else if (!mkdtemp(root)) { perror("mkdtemp"); return 1; }
	snprintf(dev, sizeof dev, "%s/device.db", root);
	snprintf(lib, sizeof lib, "%s/library.db", root);
	if (!db_init(dev, lib, NULL)) { printf("FAIL: no database\n"); return 1; }
	if (argc == 5) return change(argv[3], atoi(argv[2]));
	records();
	use_and_put_back();
	own_shots();
	hand_kept();
	power_cuts();
	records_first();
	beside_another();
	lengths();
	crafted_files();
	unreachable();
	db_shutdown();
	{
		char cmd[800];

		snprintf(cmd, sizeof cmd, "rm -rf '%s'", root);
		if (system(cmd) != 0) printf("  (could not remove %s)\n", root);
	}
	if (failures) { printf("media: %d FAILED\n", failures); return 1; }
	printf("ok: cover records, Use as Cover and Put Back, and a video's length\n");
	return 0;
}
