/* What the Install PortMaster page says in each state (src/pminstall.c), and
 * the Ports shelf's PortMaster entry (pm_listing_add). No SDL, no device:
 * the page is a function of the installer's status file and what the device
 * knows, and the entry of a listing. And Reinstall PortMaster's page, what
 * PortMaster's log says when it closed with an error (pm_failure, on real
 * logs in tools/fixtures/portmaster-logs), and which of its config/ files
 * are cut off (pm_json_whole, pm_json_balanced).
 *
 *     make check-pminstall */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/i18n.h"
#include "../src/pminstall.h"

static int fails;

#define NEED_WIFI "Connect to Wi-Fi to download it, or add it to the card with ZyperOS Installer."

#define CHECK(cond, what) do { if (!(cond)) { printf("  FAIL %s\n", what); fails++; } } while (0)

static const su_key *btn(const su_page *p, const char *b)
{
	int i;
	for (i = 0; i < p->nkeys; i++)
		if (!strcmp(p->keys[i].button, b)) return &p->keys[i];
	return NULL;
}

static bool is(const su_page *p, const char *b, const char *label, su_action act)
{
	const su_key *k = btn(p, b);
	return k && !strcmp(k->label, label) && k->act == act;
}

static pm_view view(const char *status, bool running)
{
	pm_view v;
	memset(&v, 0, sizeof v);
	pm_status_parse(status, &v.st);
	v.running = running;
	v.network = true;
	v.python = true;
	return v;
}

static su_page page(const pm_view *v, int *nnotes, char notes[PM_NOTES][120])
{
	su_page p;
	pm_page_build(v, &p, notes, nnotes);
	return p;
}

/* Reinstall PortMaster's page over the PortMaster on the card */
static pm_view repair(const char *status, bool running, bool asked)
{
	pm_view v = view(status, running);
	v.installed = true;
	v.repair = true;
	v.asked = asked;
	snprintf(v.have, sizeof v.have, "2026.11.12-1059");
	return v;
}

/* No character of it cut in two */
static bool utf8_whole(const char *s)
{
	const unsigned char *p = (const unsigned char *)s;

	while (*p) {
		int n = *p < 0x80 ? 0 : *p >= 0xF0 ? 3 : *p >= 0xE0 ? 2 : *p >= 0xC0 ? 1 : -1;

		if (n < 0) return false;
		for (p++; n > 0; n--, p++)
			if ((*p & 0xC0) != 0x80) return false;
	}
	return true;
}

static char *slurp(const char *name)
{
	char path[256];
	FILE *f;
	long n;
	char *b;

	snprintf(path, sizeof path, "tools/fixtures/portmaster-logs/%s", name);
	if (!(f = fopen(path, "rb"))) { printf("  FAIL no %s\n", path); fails++; return NULL; }
	fseek(f, 0, SEEK_END);
	n = ftell(f);
	rewind(f);
	b = calloc(1, (size_t)n + 1);
	if (b && fread(b, 1, (size_t)n, f) != (size_t)n) b[0] = 0;
	fclose(f);
	return b;
}

/* pm_failure on a fixture: whether it fails, and the line it says */
static void log_case(const char *name, bool want, const char *why_want)
{
	char why[PM_WHY];
	char *b = slurp(name);
	bool got;

	if (!b) return;
	got = pm_failure(b, why, sizeof why);
	if (got != want || (why_want && strcmp(why, why_want))) {
		printf("  FAIL log %s: %s \"%s\"\n", name, got ? "failed" : "fine", why);
		fails++;
	}
	free(b);
}

static bool whole(const char *s)
{
	size_t n = strlen(s);
	return pm_json_whole(s, n < 64 ? n : 64, n < 64 ? s : s + n - 64, n < 64 ? n : 64);
}

int main(void)
{
	char notes[PM_NOTES][120];
	int nn;
	su_page p;
	pm_view v;
	game_list l;

	printf("check-pminstall:\n");
	i18n_set(LANG_EN);

	/* The status file as res/portmaster/pm-install.py writes it */
	v = view("state downloading\nversion 2026.06.23-0015\ntotal 24121702\ndone 6100000\ntime 1794100000\n", true);
	CHECK(v.st.state == PM_DOWNLOADING && !strcmp(v.st.version, "2026.06.23-0015") &&
	      v.st.total == 24121702 && v.st.done == 6100000 && v.st.time == 1794100000,
	      "the status file reads back");
	pm_status_parse("", &v.st);
	CHECK(v.st.state == PM_IDLE && v.st.error == PM_ERR_NONE, "no status file is the offer");
	pm_status_parse("state error\nerror space\nneed 108000000\n", &v.st);
	CHECK(v.st.state == PM_ERROR && v.st.error == PM_ERR_SPACE && v.st.need == 108000000,
	      "an error and the room it needed");
	pm_status_parse("state error\nerror frobnicated\n", &v.st);
	CHECK(v.st.error == PM_ERR_INTERNAL, "an error with no words is said as one");
	pm_status_parse("state error\n", &v.st);
	CHECK(v.st.error == PM_ERR_INTERNAL, "an error with no code is still one");

	/* The offer: what PortMaster is, Install, Back */
	v = view("", false);
	p = page(&v, &nn, notes);
	CHECK(!strcmp(p.from, "PortMaster") && !p.to[0], "the big words are PortMaster");
	CHECK(!strcmp(p.sub, "By the PortMaster team"), "the offer says who makes it");
	CHECK(p.notes && nn == 2 && !strcmp(notes[0], "PC games ported to handhelds, ready to download.") &&
	      !strcmp(notes[1], "Some ports need the files of a game you own."), "the offer's two points");
	CHECK(is(&p, "A", "Install", SUA_DOWNLOAD) && is(&p, "B", "Back", SUA_BACK), "Install and Back");
	CHECK(!p.bar && !strcmp(p.line, "It downloads from GitHub over Wi-Fi."), "where it comes from");
	CHECK(!p.warn[0], "no problem at the offer");

	/* No network: no Install, and why where the bar goes */
	v.network = false;
	p = page(&v, &nn, notes);
	CHECK(!btn(&p, "A") && is(&p, "B", "Back", SUA_BACK), "no Install without a network");
	CHECK(!strcmp(p.line, NEED_WIFI),
	      "says the two ways to get it");

	/* Opened by A on a port that runs on PortMaster: which one, in full,
	 * where the points go; Install as ever, and none without a network */
	v = view("", false);
	v.needs = "Star Farm";
	p = page(&v, &nn, notes);
	CHECK(!strcmp(p.warn, "Star Farm needs PortMaster to run.") && !p.notes && nn == 0, "the port that needs it");
	CHECK(is(&p, "A", "Install", SUA_DOWNLOAD) && !strcmp(p.line, "It downloads from GitHub over Wi-Fi."),
	      "and Install");
	v.network = false;
	p = page(&v, &nn, notes);
	CHECK(!strcmp(p.warn, "Star Farm needs PortMaster to run.") && !btn(&p, "A") && p.line[0],
	      "and the ways to get it without a network");
	v = view("state downloading\ntotal 24121702\ndone 6100000\n", true);
	v.needs = "Star Farm";
	p = page(&v, &nn, notes);
	CHECK(p.bar && !p.warn[0] && p.notes && nn == 2 && !strcmp(notes[0], "Star Farm needs PortMaster to run."),
	      "while it installs, the port that waits for it is the first point");
	v = view("state error\nerror network\n", false);
	v.needs = "Star Farm";
	p = page(&v, &nn, notes);
	CHECK(!strncmp(p.warn, "Could not reach GitHub", 22), "a problem is said over it");
	/* The longest name a shelf holds, cut between its characters */
	{
		char name[256];
		int k;

		for (k = 0; k + 3 < (int)sizeof name; k += 3) memcpy(name + k, "\xE3\x82\xB9", 3);
		name[k] = 0;
		for (int l = 0; l < LANG_COUNT; l++) {
			i18n_set((lang)l);
			v = view("state checking\n", true);
			v.needs = name;
			p = page(&v, &nn, notes);
			CHECK(strlen(notes[0]) < 120 && strstr(notes[0], "PortMaster") && utf8_whole(notes[0]),
			      "a long name cut whole, the sentence kept (a point)");
			v = view("", false);
			v.needs = name;
			p = page(&v, &nn, notes);
			CHECK(strstr(p.warn, "PortMaster") && utf8_whole(p.warn), "and in the reason");
		}
		i18n_set(LANG_EN);
	}

	/* A system with no Python: the system needs updating first */
	v = view("", false);
	v.python = false;
	p = page(&v, &nn, notes);
	CHECK(!btn(&p, "A") && strstr(p.warn, "MENU > System Update"), "an old system says to update it");
	CHECK(!strcmp(p.sub, "Not installed"), "and that it is not installed");

	/* Looking */
	v = view("state checking\n", true);
	p = page(&v, &nn, notes);
	CHECK(!strcmp(p.sub, "Looking for the newest release…") && !p.bar, "looking");
	CHECK(p.notes && nn == 2, "what PortMaster is, while it looks");
	CHECK(is(&p, "B", "Continue in background", SUA_BACK) && p.nkeys == 1, "B leaves it working");
	v = view("", true);
	p = page(&v, &nn, notes);
	CHECK(!strcmp(p.sub, "Looking for the newest release…"), "running with no word yet is looking");

	/* Downloading, checking, unpacking: one bar */
	v = view("state downloading\nversion 2026.06.23-0015\ntotal 24121702\ndone 6100000\n", true);
	p = page(&v, &nn, notes);
	CHECK(p.bar && p.frac > 0.25f && p.frac < 0.26f, "the bar is a quarter in");
	CHECK(!strcmp(p.bar_left, "Downloading") && !strcmp(p.bar_right, "6.1 of 24 MB"), "6.1 of 24 MB");
	CHECK(!strcmp(p.sub, "Version 2026.06.23-0015"), "the version while it downloads");
	CHECK(p.notes && nn == 2 && !p.warn[0], "and what PortMaster is, above the bar");
	CHECK(is(&p, "B", "Continue in background", SUA_BACK) && !btn(&p, "A"), "only Back while it works");
	v = view("state verifying\nversion 2026.06.23-0015\n", true);
	p = page(&v, &nn, notes);
	CHECK(p.bar && p.frac == 1.0f && !strcmp(p.bar_left, "Checking the download") && !p.bar_right[0],
	      "checking the download");
	v = view("state unpacking\nversion 2026.06.23-0015\ntotal 41198857\ndone 41198857\n", true);
	p = page(&v, &nn, notes);
	CHECK(!strcmp(p.bar_left, "Unpacking") && !strcmp(p.bar_right, "41 of 41 MB") && p.frac == 1.0f,
	      "unpacking, by bytes");
	v = view("state downloading\nversion 2026.06.23-0015\ntotal 0\ndone 300000\n", true);
	p = page(&v, &nn, notes);
	CHECK(p.bar && p.frac == 0.0f && !p.bar_right[0], "a download of no known size: no count");

	/* Cut off mid-way: it stopped, Try Again */
	v = view("state downloading\nversion 2026.06.23-0015\ntotal 24121702\ndone 6100000\n", false);
	p = page(&v, &nn, notes);
	CHECK(!p.bar && !strcmp(p.warn, "The install stopped before it finished. Try again."), "a stop said");
	CHECK(!p.notes && nn == 0, "and said where the points were");
	CHECK(is(&p, "A", "Try Again", SUA_DOWNLOAD) && is(&p, "B", "Back", SUA_BACK), "Try Again after a stop");

	/* Done: Open PortMaster */
	v = view("state done\nversion 2026.06.23-0015\n", false);
	v.installed = true;
	p = page(&v, &nn, notes);
	CHECK(!strcmp(p.sub, "Version 2026.06.23-0015 · installed"), "done says the version");
	CHECK(nn == 2 && !strcmp(notes[0], "It is on the Ports shelf now."), "done's points");
	CHECK(is(&p, "A", "Open PortMaster", SUA_OPEN) && is(&p, "B", "Back", SUA_BACK), "Open PortMaster");
	/* On the card whatever the file says (a run before this start) */
	v = view("", false);
	v.installed = true;
	p = page(&v, &nn, notes);
	CHECK(is(&p, "A", "Open PortMaster", SUA_OPEN), "PortMaster on the card is done");
	/* Done in the file, gone from the card (deleted by hand): the offer */
	v = view("state done\nversion 2026.06.23-0015\n", false);
	p = page(&v, &nn, notes);
	CHECK(is(&p, "A", "Install", SUA_DOWNLOAD), "done but not on the card is the offer again");

	/* Every problem, in full, with Try Again */
	{
		static const struct { const char *code, *words; } E[] = {
			{ "network", "Could not reach GitHub. Check the Wi-Fi and try again." },
			{ "download", "The download did not finish. Check the Wi-Fi and try again." },
			{ "checksum", "The download did not match what PortMaster published, so nothing was installed. Try again." },
			{ "unpack", "PortMaster could not be written to the card. Check the card, then try again." },
			{ "release", "PortMaster's list of releases did not make sense. Try again later." },
			{ "internal", "The install stopped with an error. Try again." },
		};
		char st[96];
		size_t i;

		for (i = 0; i < sizeof E / sizeof *E; i++) {
			snprintf(st, sizeof st, "state error\nerror %s\n", E[i].code);
			v = view(st, false);
			p = page(&v, &nn, notes);
			if (strcmp(p.warn, E[i].words) || !is(&p, "A", "Try Again", SUA_DOWNLOAD) ||
			    strcmp(p.sub, "Not installed")) {
				printf("  FAIL error %s: \"%s\"\n", E[i].code, p.warn);
				fails++;
			}
		}
		v = view("state error\nerror space\nneed 108000000\n", false);
		p = page(&v, &nn, notes);
		CHECK(!strcmp(p.warn, "The card needs 108 MB free for PortMaster. Make room on it, then try again."),
		      "the room it needs, in MB");
		v.network = false;
		p = page(&v, &nn, notes);
		CHECK(!btn(&p, "A") && p.warn[0] && !strcmp(p.line, NEED_WIFI),
		      "no Try Again without a network, and why");
	}

	/* PortMaster's own file on the card (Roms/Ports/PortMaster-offline):
	 * Install with no network, from it, said where the bar goes */
	v = view("", false);
	v.network = false;
	v.offline = true;
	p = page(&v, &nn, notes);
	CHECK(is(&p, "A", "Install", SUA_DOWNLOAD) && is(&p, "B", "Back", SUA_BACK),
	      "Install with no network when the file is on the card");
	CHECK(!strcmp(p.line, "It installs from the PortMaster file on the card.") && !p.warn[0],
	      "and where it installs from");
	v.network = true;
	p = page(&v, &nn, notes);
	CHECK(!strcmp(p.line, "It installs from the PortMaster file on the card."),
	      "the file on the card goes first, network or not");
	v = view("state checking\nsource card\n", true);
	p = page(&v, &nn, notes);
	CHECK(!strcmp(p.sub, "By the PortMaster team") &&
	      !strcmp(p.line, "It installs from the PortMaster file on the card."),
	      "from the card nothing is looked for on GitHub");
	v = view("state reading\nsource card\ntotal 663950225\ndone 120000000\n", true);
	CHECK(v.st.state == PM_READING && v.st.card, "reading, from the card, reads back");
	p = page(&v, &nn, notes);
	CHECK(p.bar && !strcmp(p.bar_left, "Reading the file") && !strcmp(p.bar_right, "120 of 664 MB") &&
	      is(&p, "B", "Continue in background", SUA_BACK), "the file read, by bytes");
	v = view("state verifying\nsource card\nversion 2026.06.23-0015\n", true);
	p = page(&v, &nn, notes);
	CHECK(!strcmp(p.bar_left, "Checking the file") && !strcmp(p.sub, "Version 2026.06.23-0015"),
	      "checking the file, not a download");
	v = view("state reading\nsource card\ntotal 663950225\ndone 120000000\n", false);
	v.network = false;
	v.offline = true;
	p = page(&v, &nn, notes);
	CHECK(!strcmp(p.warn, "The install stopped before it finished. Try again.") &&
	      is(&p, "A", "Try Again", SUA_DOWNLOAD), "a read cut off: Try Again, with no network");
	v = view("state error\nsource card\nerror archive\n", false);
	v.network = false;
	v.offline = true;
	p = page(&v, &nn, notes);
	CHECK(v.st.error == PM_ERR_ARCHIVE &&
	      !strcmp(p.warn, "The PortMaster file on the card is incomplete or damaged, so nothing was installed. "
	                      "Copy it again.") && is(&p, "A", "Try Again", SUA_DOWNLOAD),
	      "a file cut short or damaged, said in full, Try Again");
	v.offline = false;
	p = page(&v, &nn, notes);
	CHECK(!btn(&p, "A") && !strcmp(p.line, NEED_WIFI),
	      "the file gone and no network: no Try Again, and why");
	v = repair("", false, false);
	v.network = false;
	v.offline = true;
	p = page(&v, &nn, notes);
	CHECK(is(&p, "A", "Reinstall", SUA_DOWNLOAD) && !strcmp(p.line, "It installs from the PortMaster file on the card."),
	      "Reinstall from the file on the card, with no network");
	v.crashed = true;
	snprintf(v.failed, sizeof v.failed, "ModuleNotFoundError: No module named 'sdl2'");
	p = page(&v, &nn, notes);
	CHECK(is(&p, "A", "Reinstall", SUA_DOWNLOAD) && !strcmp(p.line, "ModuleNotFoundError: No module named 'sdl2'"),
	      "closed with an error, no network, the file there: Reinstall, the log's line kept");

	/* Every language has words for every state (a missing string is "") */
	{
		int lg;
		for (lg = 0; lg < LANG_COUNT; lg++) {
			i18n_set((lang)lg);
			v = view("state error\nerror space\nneed 108000000\n", false);
			p = page(&v, &nn, notes);
			if (!p.warn[0] || !p.sub[0] || !p.keys[0].label[0]) {
				printf("  FAIL %s: the error page has an empty part\n", lang_code((lang)lg));
				fails++;
			}
			v = view("", false);
			p = page(&v, &nn, notes);
			if (nn != 2 || !notes[1][0] || !p.line[0]) {
				printf("  FAIL %s: the offer has an empty part\n", lang_code((lang)lg));
				fails++;
			}
			v = view("state error\nsource card\nerror archive\n", false);
			v.offline = true;
			p = page(&v, &nn, notes);
			if (!p.warn[0]) {
				printf("  FAIL %s: the file on the card's error has no words\n", lang_code((lang)lg));
				fails++;
			}
			v = view("state reading\nsource card\ntotal 10\ndone 5\n", true);
			p = page(&v, &nn, notes);
			if (!p.bar_left[0]) {
				printf("  FAIL %s: reading the file has no words\n", lang_code((lang)lg));
				fails++;
			}
		}
		i18n_set(LANG_EN);
	}

	/* Reinstall PortMaster: the offer, over the PortMaster on the card */
	v = repair("state done\nversion 2026.06.23-0015\n", false, false);
	p = page(&v, &nn, notes);
	CHECK(!strcmp(p.sub, "Version 2026.11.12-1059 · installed"), "a reinstall names what is on the card");
	CHECK(p.notes && nn == 2 && !strcmp(notes[0], "Your ports, their saves and the runtimes stay.") &&
	      !strcmp(notes[1], "PortMaster's own settings start over."),
	      "its two points, the first install's done status not its word");
	CHECK(is(&p, "A", "Reinstall", SUA_DOWNLOAD) && is(&p, "B", "Back", SUA_BACK) && !p.warn[0],
	      "Reinstall and Back");
	CHECK(!strcmp(p.line, "It downloads from GitHub over Wi-Fi."), "where the reinstall comes from");
	v.network = false;
	p = page(&v, &nn, notes);
	CHECK(!btn(&p, "A") && !strcmp(p.line, NEED_WIFI), "no Reinstall without a network");
	v = repair("", false, false);
	v.python = false;
	p = page(&v, &nn, notes);
	CHECK(!btn(&p, "A") && strstr(p.warn, "MENU > System Update") &&
	      !strcmp(p.sub, "Version 2026.11.12-1059 · installed"), "no Reinstall on a system with no Python");

	/* It closed with an error: said, with the line of its log, and Reinstall */
	v = repair("", false, false);
	v.crashed = true;
	snprintf(v.failed, sizeof v.failed, "AttributeError: 'NoneType' object has no attribute 'items'");
	p = page(&v, &nn, notes);
	CHECK(!strcmp(p.warn, "PortMaster closed with an error. Reinstall it to fix it: your ports and their saves stay."),
	      "the error said in full");
	CHECK(!strcmp(p.line, "AttributeError: 'NoneType' object has no attribute 'items'") &&
	      !strcmp(p.sub, "Version 2026.11.12-1059 · installed"),
	      "and the line of its log that says how, under the version that failed");
	CHECK(!p.notes && nn == 0 && is(&p, "A", "Reinstall", SUA_DOWNLOAD), "Reinstall offered there");
	v.network = false;
	p = page(&v, &nn, notes);
	CHECK(!btn(&p, "A") && !strcmp(p.line, NEED_WIFI) && p.warn[0],
	      "with no network, that it needs one in the log line's place");
	v.network = true;
	v.failed[0] = 0;
	p = page(&v, &nn, notes);
	CHECK(!strcmp(p.line, "It downloads from GitHub over Wi-Fi.") && p.warn[0],
	      "an error with no line in its log says where the reinstall comes from");

	/* A reinstall at work, then done, failed, cut off */
	v = repair("state checking\nkind reinstall\n", true, true);
	p = page(&v, &nn, notes);
	CHECK(!strcmp(p.sub, "Looking for the newest release…") && nn == 2, "a reinstall looking");
	v = repair("state downloading\nkind reinstall\nversion 2026.06.23-0015\ntotal 24121702\ndone 6100000\n",
	           true, false);
	p = page(&v, &nn, notes);
	CHECK(v.st.reinstall && p.bar && !strcmp(p.sub, "Version 2026.06.23-0015") &&
	      is(&p, "B", "Continue in background", SUA_BACK) && !btn(&p, "A"),
	      "a reinstall running is followed, opened again or not");
	v = repair("state done\nkind reinstall\nversion 2026.06.23-0015\n", false, true);
	p = page(&v, &nn, notes);
	CHECK(!strcmp(p.sub, "Version 2026.06.23-0015 · installed") && nn == 2 &&
	      !strcmp(notes[0], "A fresh PortMaster is on the card.") &&
	      is(&p, "A", "Open PortMaster", SUA_OPEN), "a reinstall done: the fresh version, Open PortMaster");
	v = repair("state error\nkind reinstall\nerror checksum\n", false, true);
	p = page(&v, &nn, notes);
	CHECK(!strcmp(p.sub, "Version 2026.11.12-1059 · installed") && strstr(p.warn, "did not match") &&
	      is(&p, "A", "Try Again", SUA_DOWNLOAD), "a reinstall that failed: the old one stays, Try Again");
	v = repair("state unpacking\nkind reinstall\nversion 2026.06.23-0015\n", false, true);
	p = page(&v, &nn, notes);
	CHECK(!strcmp(p.sub, "Version 2026.11.12-1059 · installed") && strstr(p.warn, "stopped") &&
	      is(&p, "A", "Try Again", SUA_DOWNLOAD), "a reinstall cut off: the old one stays");

	/* Every language has words for the reinstall's pages */
	{
		int lg;
		for (lg = 0; lg < LANG_COUNT; lg++) {
			i18n_set((lang)lg);
			v = repair("", false, false);
			p = page(&v, &nn, notes);
			if (nn != 2 || !notes[1][0] || !p.keys[0].label[0]) {
				printf("  FAIL %s: the reinstall offer has an empty part\n", lang_code((lang)lg));
				fails++;
			}
			v.crashed = true;
			p = page(&v, &nn, notes);
			if (!p.warn[0]) {
				printf("  FAIL %s: the error page has no words\n", lang_code((lang)lg));
				fails++;
			}
		}
		i18n_set(LANG_EN);
	}

	/* PortMaster's log: what it closed with, on logs from a VM running the
	 * Pixel 2's Python 3.14 (2026-11-12) */
	log_case("runtimes-cut.txt", true, "AttributeError: 'NoneType' object has no attribute 'items'");
	log_case("no-module.txt", true, "ModuleNotFoundError: No module named 'pugwash.theme'");
	log_case("segfault.txt", true, "Segmentation fault");
	log_case("quit.txt", false, NULL);
	log_case("caught.txt", false, NULL);
	{
		char why[PM_WHY];
		char long_line[400];

		CHECK(pm_failure("Fatal Python error: Segmentation fault\n\nCurrent thread 0x0000:\n", why, sizeof why) &&
		      !strcmp(why, "Fatal Python error: Segmentation fault"), "a fatal Python error");
		CHECK(pm_failure("ERROR: No available video device\n", why, sizeof why) &&
		      !strcmp(why, "No available video device"), "no display");
		CHECK(!pm_failure("", why, sizeof why) && !why[0], "an empty log is no error");
		CHECK(pm_failure("line 9: 77 Killed  ./pugwash\n", why, sizeof why) && !strcmp(why, "Killed"),
		      "the program killed (out of memory)");
		CHECK(!pm_failure("line 9: 77 Terminated  ./pugwash\n", why, sizeof why),
		      "the program ended by Quit (TERM) is no error");
		snprintf(long_line, sizeof long_line, "Traceback (most recent call last):\nValueError: %0300d\n", 7);
		CHECK(pm_failure(long_line, why, sizeof why) && strlen(why) < PM_WHY &&
		      !strncmp(why, "ValueError: 000", 15) && strstr(why, "…"), "a long line cut, with an ellipsis");
	}

	/* PortMaster's config/ files: whole, or cut off */
	CHECK(whole("{\"a\": 1}\n") && whole("[1, 2]") && whole("\xEF\xBB\xBF {\"a\": [1]}  \r\n"),
	      "whole JSON is whole");
	CHECK(!whole("") && !whole("   \n") && !whole("{\"a\": [1, 2") && !whole("<html>") &&
	      !pm_json_whole("\0\0\0\0", 4, "\0\0\0\0", 4) &&
	      !pm_json_whole("{\"a\": 1}\0\0", 10, "{\"a\": 1}\0\0", 10),
	      "empty, cut short and zeros are not");
	CHECK(pm_json_balanced("{\"a\": \"}{][\\\"\", \"b\": [{}]}\n", 26) &&
	      !pm_json_balanced("{\"a\": {\"b\": 1}", 15) &&
	      !pm_json_balanced("{\"a\": 1}\0", 9) && !pm_json_balanced("{} {}", 5) &&
	      !pm_json_balanced("", 0) && !pm_json_balanced("{\"a\": \"}", 8),
	      "the whole of a small one: closed outside its strings, nothing after");
	CHECK(pm_json_resets_settings("config.json") && pm_json_resets_settings("020_portmaster.source.json") &&
	      !pm_json_resets_settings("runtimes.json") && !pm_json_resets_settings("ports_info.json"),
	      "a cut-off source list takes the settings with it, a cut-off cache does not");

	/* PortMaster's entry on the Ports shelf: added when the folder lacks it,
	 * as a scan would list it, and never twice */
	memset(&l, 0, sizeof l);
	CHECK(pm_listing_add(&l) && l.count == 1 && !strcmp(l.items[0].file, "PortMaster.sh") &&
	      !strcmp(l.items[0].name, "PortMaster") && !l.items[0].title[0] &&
	      l.items[0].added == LIB_ADDED_UNKNOWN, "an empty Ports folder gets PortMaster's entry");
	CHECK(pm_listing_add(&l) && l.count == 1, "and only once");
	free(l.items);
	memset(&l, 0, sizeof l);
	l.items = calloc(2, sizeof *l.items);
	l.count = 2;
	snprintf(l.items[0].file, sizeof l.items[0].file, "Celeste.sh");
	snprintf(l.items[1].file, sizeof l.items[1].file, "portmaster.sh");
	CHECK(pm_listing_has(&l) && pm_listing_add(&l) && l.count == 2,
	      "a PortMaster.sh already there, in any case, is the entry");
	snprintf(l.items[1].file, sizeof l.items[1].file, "Stardew Valley.sh");
	CHECK(!pm_listing_has(&l) && pm_listing_add(&l) && l.count == 3 &&
	      !strcmp(l.items[2].file, "PortMaster.sh") && !strcmp(l.items[0].file, "Celeste.sh"),
	      "ports already there keep their places, PortMaster's after them");
	free(l.items);

	if (fails) {
		printf("check-pminstall: %d failure(s)\n", fails);
		return 1;
	}
	printf("check-pminstall: ok\n");
	return 0;
}
