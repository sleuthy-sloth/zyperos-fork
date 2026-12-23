/* SPDX-License-Identifier: GPL-3.0-only */
/* Immich as words alone: src/immich.c's requests and replies, the list of
 * what of the card is there (src/immichup.c), and the pictures kept
 * (src/immichcache.c). No network, on folders of this check's own.
 *
 *     make check-immich
 *
 * The replies are as Immich's specification says they are, at v4.0.1 and at
 * v2.0.0, and as a server that lies or breaks would send them. */
#include "../src/immich.h"
#include "../src/immichcache.h"
#include "../src/recproto.h"
#include "../src/immichup.h"
#include "../src/shotname.h"
#include "../src/syncfile.h"

#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static int oks, fails;

#define CHECK(c, ...) do { \
	if (c) oks++; \
	else { fails++; printf("  FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } \
} while (0)

#define A "3f0c1f6e-7a52-4c1b-9d3e-0a1b2c3d4e5f"
#define B "aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeeeee"

/* ---- the address -------------------------------------------------------- */

static void addresses(void)
{
	static const struct { const char *typed, *url; } OK[] = {
		{ "192.168.1.20:2283", "http://192.168.1.20:2283" }, { "192.168.1.20", "http://192.168.1.20:2283" },
		{ "photos.example.com", "https://photos.example.com" }, { " Photos.Example.com/ ", "https://photos.example.com" },
		{ "https://photos.example.com/photos?at=1", "https://photos.example.com" }, { "photos.example.com:2283", "https://photos.example.com:2283" },
		{ "photos.example.com:8443", "https://photos.example.com:8443" }, { "http://10.0.0.4:3000/api", "http://10.0.0.4:3000" },
		{ "nas.local", "http://nas.local:2283" }, { "nas", "http://nas:2283" }, { "8.8.8.8", "https://8.8.8.8" },
		/* No http but at home, whatever is typed */
		{ "http://photos.example.com", "https://photos.example.com" }, { "HTTPS://x.org", "https://x.org" },
		{ "http://photos.example.com:2283/", "https://photos.example.com:2283" }, { "http://8.8.8.8:2283", "https://8.8.8.8:2283" },
		{ "172.32.0.1:2283", "https://172.32.0.1:2283" }, { "100.63.0.1:2283", "https://100.63.0.1:2283" }, { "100.128.0.1", "https://100.128.0.1" },
		{ "local.example.com:2283", "https://local.example.com:2283" }, { "nas.local.example.com", "https://nas.local.example.com" },
		{ "10.0.0.4.example.com:2283", "https://10.0.0.4.example.com:2283" }, { "xlan:2283", "http://xlan:2283" },
		/* A name may have numbers, but for its end */
		{ "nas2", "http://nas2:2283" }, { "10.example.com", "https://10.example.com" }, { "0xnas", "http://0xnas:2283" }, { "4.2.local", "http://4.2.local:2283" },
		/* The private networks, and home names */
		{ "100.64.0.1", "http://100.64.0.1:2283" }, { "100.127.255.254:2283", "http://100.127.255.254:2283" }, { "169.254.7.7", "http://169.254.7.7:2283" },
		{ "nas.lan:2283", "http://nas.lan:2283" }, { "immich.home.arpa", "http://immich.home.arpa:2283" }, { "https://nas.lan", "https://nas.lan" },
	};
	static const char *const NO[] = { "", " ", "/", "https://", "me@x.org", "two words", "x.org:", "x.org:99999", "x.org:80a", "a\"b", "x..org", ".org",
	                                  "ftp://x.org", "x\nurl = y", "-K", "http://user:pw@x.org",
	                                  /* 8.8.8.8 to who connects, and a home name or address to a careless look */
	                                  "134744072", "http://134744072:2283", "0x08080808:2283", "010.8.8.8:2283", "0x8.8.8.8", "8.526344", "10.8.8.010",
	                                  "10.0.0.0x8", "10.1", "10.0.0.4.", "10.0.0.256", "4294967306.0.0.1", "192.168.1", "192.168.1.20.5", "nas.0x" };
	char out[IMM_URL_MAX], big[600];

	for (size_t i = 0; i < sizeof OK / sizeof *OK; i++)
		CHECK(imm_url(OK[i].typed, out, sizeof out) && !strcmp(out, OK[i].url), "[%s] is [%s], not [%s]", OK[i].typed, OK[i].url, out);
	for (size_t i = 0; i < sizeof NO / sizeof *NO; i++) CHECK(!imm_url(NO[i], out, sizeof out), "[%s] was taken as [%s]", NO[i], out);
	memset(big, 'a', sizeof big - 1);
	big[sizeof big - 1] = '\0';
	CHECK(!imm_url(big, out, sizeof out), "an address of 599 letters was taken");
	imm_url_short("http://192.168.1.20:2283", out, sizeof out);
	CHECK(!strcmp(out, "192.168.1.20"), "said [%s]", out);
	imm_url_short("https://x.org:8443", out, sizeof out);
	CHECK(!strcmp(out, "x.org:8443"), "said [%s]", out);
	CHECK(imm_url_plain("http://x") && !imm_url_plain("https://x"), "which one has a lock");
}

/* ---- ids, versions, the sign-in ------------------------------------------- */

static void ids(void)
{
	static const char *const NO[] = { "", "3f0c1f6e", "3f0c1f6e-7a52-4c1b-9d3e-0a1b2c3d4e5", A "0", "../../../../etc/passwd-aaaa-bbbb-cccc", "3f0c1f6e_7a52-4c1b-9d3e-0a1b2c3d4e5f",
	                                  "3f0c1f6e-7a52-4c1b-9d3e-0a1b2c3d4e5/" };
	uint8_t id[16];
	char t[IMM_ID_MAX];

	CHECK(imm_id_pack(A, id), "a UUID is an id");
	imm_id_text(id, t);
	CHECK(!strcmp(t, A), "and comes back as [%s]", t);
	CHECK(imm_id_pack("3F0C1F6E-7A52-4C1B-9D3E-0A1B2C3D4E5F", id), "in capitals too");
	imm_id_text(id, t);
	CHECK(!strcmp(t, A), "...as the same id");
	for (size_t i = 0; i < sizeof NO / sizeof *NO; i++) CHECK(!imm_uuid(NO[i]), "[%s] is an id", NO[i]);
}

static void sign_in(void)
{
	char out[1024], id[IMM_ID_MAX], key[IMM_KEY_MAX], big[2000];
	imm_version v;
	imm_login in;
	const char *r;

	CHECK(imm_ping_read("{\"res\":\"pong\"}", 14) && !imm_ping_read("{\"res\":\"ping\"}", 14) && !imm_ping_read("pong", 4) && !imm_ping_read("", 0), "the greeting");
	r = "{\"major\":4,\"minor\":0,\"patch\":1,\"prerelease\":null}";
	CHECK(imm_version_read(r, (long)strlen(r), &v) && v.major == 4 && v.patch == 1 && imm_version_ok(&v), "4.0.1");
	r = "{\"major\":1,\"minor\":144,\"patch\":1}";
	CHECK(imm_version_read(r, (long)strlen(r), &v) && !imm_version_ok(&v), "1.144.1 is too old");
	CHECK(!imm_version_read("{\"major\":2}", 11, &v), "half a version is none");
	imm_version_text(&(imm_version){ 2, 0, 0 }, out, sizeof out);
	CHECK(!strcmp(out, "2.0.0") && imm_version_parse(out, &v) && imm_version_ok(&v), "2.0.0 is the oldest");

	CHECK(imm_login_body("sam@example.com", "a \"b\\ \t\xc3\xa9", out, sizeof out) &&
	      !strcmp(out, "{\"email\":\"sam@example.com\",\"password\":\"a \\\"b\\\\ \\u0009\xc3\xa9\"}"), "[%s]", out);
	CHECK(!imm_login_body("sam@example.com", "long", out, 20), "half a request is none");
	r = "{\"accessToken\":\"tok\",\"userId\":\"" A "\",\"name\":\"Sam\",\"userEmail\":\"s@x\"}";
	CHECK(imm_login_read(r, (long)strlen(r), &in) && !strcmp(in.token, "tok") && !strcmp(in.user, A) && !strcmp(in.name, "Sam"), "a sign-in");
	r = "{\"accessToken\":\"tok\",\"userId\":\"" A "\",\"name\":null,\"userEmail\":\"s@x\"}";
	CHECK(imm_login_read(r, (long)strlen(r), &in) && !strcmp(in.name, "s@x"), "an account with no name is its email");
	r = "{\"accessToken\":\"a\\nb\",\"userId\":\"" A "\"}";
	CHECK(!imm_login_read(r, (long)strlen(r), &in), "a token with a line break in it is none: it goes into a header");
	r = "{\"accessToken\":\"tok\",\"userId\":\"../x\"}";
	CHECK(!imm_login_read(r, (long)strlen(r), &in), "an account whose id is no UUID");
	snprintf(big, sizeof big, "{\"accessToken\":\"%0*d\",\"userId\":\"" A "\"}", 900, 1);
	CHECK(!imm_login_read(big, (long)strlen(big), &in), "a token longer than its room is not cut");

	CHECK(imm_key_body("ZyperOS, Pixel 2", out, sizeof out) && strstr(out, "\"asset.upload\"") && strstr(out, "\"albumAsset.create\""), "the key's rights");
	CHECK(!strstr(out, "asset.delete") && !strstr(out, "asset.update") && !strstr(out, "album.delete") && !strstr(out, "asset.download") && !strstr(out, "\"all\"") && !strstr(out, "apiKey.create"),
	      "none that changes or deletes a picture, or makes a key: [%s]", out);
	r = "{\"secret\":\"SECRET\",\"apiKey\":{\"id\":\"" A "\",\"name\":\"x\"}}";
	CHECK(imm_key_read(r, (long)strlen(r), id, sizeof id, key, sizeof key) && !strcmp(id, A) && !strcmp(key, "SECRET"), "a key made");
	r = "{\"secret\":\"SEC\\r\\nRET\",\"apiKey\":{\"id\":\"" A "\"}}";
	CHECK(!imm_key_read(r, (long)strlen(r), id, sizeof id, key, sizeof key), "a key with a line break in it is none");
	{
		char ids[2][IMM_ID_MAX];

		r = "[{\"id\":\"" A "\",\"name\":\"ZyperOS, Pixel 2\"},{\"id\":\"" B "\",\"name\":\"ZyperOS, Brick\"},{\"id\":\"x\",\"name\":\"ZyperOS, Pixel 2\"}]";
		CHECK(imm_keys_read(r, (long)strlen(r), "ZyperOS, Pixel 2", ids, 2) == 1 && !strcmp(ids[0], A) && imm_keys_read("{}", 2, "x", ids, 2) == -1, "the keys of one name");
	}
	CHECK(imm_stats_read("{\"images\":3,\"videos\":1,\"total\":4}", 34) == 4 && imm_stats_read("[]", 2) == -1, "how many photos");
}

/* ---- albums and photos ------------------------------------------------------- */

static void albums(void)
{
	const char *r = "[{\"id\":\"" A "\",\"albumName\":\"Lisbon \\\"26\\\"\",\"albumThumbnailAssetId\":\"" B "\",\"assetCount\":12,\"albumUsers\":[{\"user\":{\"id\":\"x\"}}]},"
	                "{\"id\":\"no\",\"albumName\":\"bad\"},{\"id\":\"" B "\",\"albumName\":\"../../etc\\n\",\"albumThumbnailAssetId\":null,\"assetCount\":-5}]";
	char long_name[400], body[700], out[200];
	imm_album a[4];

	CHECK(imm_albums_read(r, (long)strlen(r), a, 4) == 2, "two of three are albums");
	CHECK(!strcmp(a[0].name, "Lisbon \"26\"") && !strcmp(a[0].cover, B) && a[0].count == 12, "the first: [%s] [%s] %d", a[0].name, a[0].cover, a[0].count);
	CHECK(!strcmp(a[1].name, "../../etc ") && !a[1].cover[0] && a[1].count == 0, "a name is words to draw, whatever they are");
	CHECK(imm_albums_read(r, (long)strlen(r), a, 1) == 1, "no more than there is room for");
	CHECK(imm_albums_read("{}", 2, a, 4) == -1 && imm_albums_read("", 0, a, 4) == -1 && imm_albums_read("[]", 2, a, 4) == 0, "no list, and an empty one");
	for (int i = 0; i < 199; i++) memcpy(long_name + i * 2, "\xc3\xa9", 2);
	long_name[398] = '\0';
	snprintf(body, sizeof body, "[{\"id\":\"" A "\",\"albumName\":\"%s\"}]", long_name);
	CHECK(imm_albums_read(body, (long)strlen(body), a, 4) == 1 && strlen(a[0].name) == 94, "a long name is cut between letters: %zu", strlen(a[0].name));
	CHECK(imm_album_body("ZyperOS", out, sizeof out) && !strcmp(out, "{\"albumName\":\"ZyperOS\"}"), "[%s]", out);
	{
		const char id[2][IMM_ID_MAX] = { A, B };

		CHECK(imm_ids_body(id, 2, out, sizeof out) && !strcmp(out, "{\"ids\":[\"" A "\",\"" B "\"]}"), "[%s]", out);
		CHECK(!imm_ids_body(id, 2, out, 60), "half a list is none");
	}
}

static void photos(void)
{
	const imm_version v4 = { 4, 0, 1 }, v3 = { 3, 1, 0 }, v2 = { 2, 0, 0 };
	char out[2048], next[IMM_CURSOR_MAX];
	imm_photo p[4];
	uint8_t c[3];
	const char *r;
	int y, mo, d, h, mi, s;

	CHECK(imm_search_body(&v4, IMM_L_ALL, NULL, false, 250, "", out, sizeof out) &&
	      !strcmp(out, "{\"filter\":{\"visibility\":{\"eq\":\"timeline\"}},\"orderBy\":{\"field\":\"localDateTime\",\"direction\":\"desc\"},\"size\":250}"), "[%s]", out);
	CHECK(imm_search_body(&v4, IMM_L_ALBUM, A, true, 250, "c\"1", out, sizeof out) &&
	      !strcmp(out, "{\"filter\":{\"albumIds\":{\"any\":[\"" A "\"]}},\"orderBy\":{\"field\":\"localDateTime\",\"direction\":\"asc\"},\"size\":250,\"cursor\":\"c\\\"1\"}"), "[%s]", out);
	CHECK(imm_search_body(&v3, IMM_L_FAV, NULL, false, 250, "3", out, sizeof out) &&
	      !strcmp(out, "{\"page\":3,\"size\":250,\"order\":\"desc\",\"visibility\":\"timeline\",\"isFavorite\":true}"), "[%s]", out);
	CHECK(imm_search_body(&v2, IMM_L_ALBUM, A, false, 100, NULL, out, sizeof out) &&
	      !strcmp(out, "{\"page\":1,\"size\":100,\"order\":\"desc\",\"albumIds\":[\"" A "\"]}"), "[%s]", out);
	CHECK(!imm_search_body(&v2, IMM_L_ALBUM, "x\"", false, 100, NULL, out, sizeof out), "an album that is no id is not asked for");

	r = "{\"assets\":{\"count\":6,\"items\":["
	    "{\"id\":\"" A "\",\"type\":\"IMAGE\",\"localDateTime\":\"2026-11-18T21:40:05.000Z\",\"fileCreatedAt\":\"2026-11-19T00:40:05.000Z\",\"isFavorite\":true,\"isTrashed\":false,"
	    "\"visibility\":\"timeline\",\"duration\":null,\"thumbhash\":\"3OcRJYB4d3h/iIeHeEh3eIhw+j2w\",\"originalFileName\":\"IMG_1.HEIC\",\"people\":[{\"name\":\"a } ] \\\" b\"}]},"
	    "{\"id\":\"" B "\",\"type\":\"VIDEO\",\"localDateTime\":\"1985-07-02T10:00:00.000Z\",\"duration\":83456,\"thumbhash\":null,\"originalFileName\":\"../../x.mp4\"},"
	    "{\"id\":\"" B "\",\"type\":\"VIDEO\",\"localDateTime\":\"nonsense\",\"duration\":\"0:01:23.45600\"},"
	    "{\"id\":\"../../x\",\"type\":\"IMAGE\"},{\"id\":\"" A "\",\"type\":\"AUDIO\"},{\"id\":\"" A "\",\"type\":\"IMAGE\",\"visibility\":\"hidden\"}"
	    "],\"nextPage\":null,\"nextCursor\":\"abc=\"}}";
	CHECK(imm_search_read(r, (long)strlen(r), p, 4, next, sizeof next) == 3, "three of six are photos");
	shot_parts((long)p[0].when, &y, &mo, &d, &h, &mi, &s);
	CHECK(y == 2026 && mo == 11 && d == 18 && h == 21 && mi == 40 && s == 5, "its own wall clock: %d-%d-%d %d:%d", y, mo, d, h, mi);
	CHECK(p[0].flags == IMM_FAV && !p[0].ms && !strcmp(p[0].name, "IMG_1"), "a favorite, no length, [%s]", p[0].name);
	shot_parts((long)p[1].when, &y, &mo, &d, &h, &mi, &s);
	CHECK(p[1].when < 0 && y == 1985 && mo == 7 && d == 2 && h == 10, "a photo older than 2000: %d-%d-%d %d", y, mo, d, h);
	CHECK(p[1].flags == IMM_VIDEO && p[1].ms == 83456 && !strcmp(p[1].name, "../../x"), "a video's length, and a name that is only drawn");
	CHECK(p[2].ms == 83456, "a length as servers before 3 say it: %d", p[2].ms);
	CHECK(!strcmp(next, "abc="), "where to go on from: [%s]", next);
	r = "{\"assets\":{\"items\":[],\"nextPage\":\"2\"}}";
	CHECK(imm_search_read(r, (long)strlen(r), p, 4, next, sizeof next) == 0 && !strcmp(next, "2"), "the old shape's next page");
	r = "{\"assets\":{\"items\":[],\"nextPage\":\"2; DROP\"}}";
	CHECK(imm_search_read(r, (long)strlen(r), p, 4, next, sizeof next) == 0 && !*next, "a page that is no number is no page");
	CHECK(imm_search_read("{\"assets\":{\"items\":[{\"id\":\"", 27, p, 4, next, sizeof next) == 0, "a reply cut short is read to its end and no further");
	CHECK(imm_search_read("[]", 2, p, 4, next, sizeof next) == -1 && imm_search_read("", 0, p, 4, next, sizeof next) == -1, "no reply of its");
	/* thumbhash's own example (a sunrise), and the mean its reference gives */
	CHECK(imm_hash_color("1QcSHQRnh493V4dIh4eXh1h4kJUI", c) && c[0] == 86 && c[1] == 82 && c[2] == 88, "its color: %d %d %d", c[0], c[1], c[2]);
	CHECK(!imm_hash_color("", c) && !imm_hash_color("ab", c) && !imm_hash_color("ab!!", c), "no hash, no color");
}

/* ---- the backup's words --------------------------------------------------------- */

static void words(void)
{
	const char sha[2][41] = { "a9993e364706816aba3e25717850c26c9cd0d89d", "da39a3ee5e6b4b0d3255bfef95601890afd80709" };
	char out[2048], id[2][IMM_ID_MAX], t[40];
	const char *r = "{\"results\":[{\"id\":\"1\",\"action\":\"reject\",\"reason\":\"duplicate\",\"assetId\":\"" A "\",\"isTrashed\":false},{\"id\":\"0\",\"action\":\"accept\"},"
	                "{\"id\":\"9\",\"action\":\"reject\",\"assetId\":\"" B "\"},{\"id\":\"-1\",\"action\":\"reject\",\"assetId\":\"" B "\"}]}";

	CHECK(imm_check_body(sha, 2, out, sizeof out) && strstr(out, "{\"id\":\"1\",\"checksum\":\"da39a3ee"), "[%s]", out);
	CHECK(imm_check_read(r, (long)strlen(r), 2, id) && !id[0][0] && !strcmp(id[1], A), "the server has the second, and a place that is none is left");
	CHECK(!imm_check_read("{}", 2, 2, id), "no reply of its");
	CHECK(imm_upload_read("{\"id\":\"" A "\",\"status\":\"created\"}", 65, id[0], IMM_ID_MAX) && !imm_upload_read("{\"status\":\"created\"}", 20, id[0], IMM_ID_MAX), "an upload's reply");
	CHECK(imm_sidecar("Q*bert & <Pals> \xc2\xb7 \"NES\"", shot_secs(2026, 11, 18, 21, 40, 5), -180, out, sizeof out) &&
	      strstr(out, "exif:DateTimeOriginal=\"2026-11-18T21:40:05-03:00\"") && strstr(out, ">Q*bert &amp; &lt;Pals&gt; \xc2\xb7 &quot;NES&quot;<"), "[%s]", out);
	CHECK(!imm_sidecar("x", 0, 330, out, 100), "half a sidecar is none");
	imm_utc(1795045205, t, sizeof t);
	CHECK(!strcmp(t, "2026-11-19T00:40:05.000Z") || strlen(t) == 24, "[%s]", t);
}

/* ---- the card's list --------------------------------------------------------------- */

static void put(const char *root, const char *rel, const char *text)
{
	char p[1024], d[1024];
	FILE *f;

	snprintf(p, sizeof p, "%s/%s", root, rel);
	snprintf(d, sizeof d, "%s", p);
	*strrchr(d, '/') = '\0';
	syncfile_mkdirs(d);
	if ((f = fopen(p, "w"))) { fputs(text, f); fclose(f); }
}

static void the_list(const char *root)
{
	static const char *const TAKES[] = { "Screenshots/SNES/Super Metroid (USA) 2026-11-20 09.12.40.png", "Screenshots/SNES/Super Metroid (USA) 2026-11-20 09.12.40.mp4",
	                                     "Screenshots/ZyperOS/ZyperOS 2026-11-22 10.04.31.png", "Saves/openbor/ScreenShots/Beats of Rage - 0000.png", "Screenshots/A B/G 2026-01-01 00.00.00.MP4" };
	static const char *const NOT[] = { "Pictures/World Map.png", ".album/deleted/Screenshots/SNES/G 2026-11-20 09.12.40.png", "Screenshots/SNES/._G 2026-11-20 09.12.40.png",
	                                   "Screenshots/SNES/notes.txt", "Screenshots/SNES/sub/G 2026-11-20 09.12.40.png", "Screenshots/G 2026-11-20 09.12.40.png", "Screenshots/SNES/G 2026-13-20 09.12.40.mp4",
	                                   "Screenshots/../G 2026-11-20 09.12.40.png", "Videos/G 2026-11-20 09.12.40.mp4" };
	char card[512], game[64], p[1024], folder[64], sha[41], *b;
	immup_list *l;
	immup_file *f, one = { .path = "Screenshots/SNES/B 2026-11-20 09.10.00.png", .sha = "a9993e364706816aba3e25717850c26c9cd0d89d" };
	struct stat st;
	long when;
	int n, fd;

	snprintf(card, sizeof card, "%s/card", root);
	for (size_t i = 0; i < sizeof TAKES / sizeof *TAKES; i++) CHECK(immup_takes(TAKES[i], game, sizeof game, &when), "[%s] is not backed up", TAKES[i]);
	for (size_t i = 0; i < sizeof NOT / sizeof *NOT; i++) CHECK(!immup_takes(NOT[i], NULL, 0, NULL), "[%s] is backed up", NOT[i]);
	immup_takes(TAKES[1], game, sizeof game, &when);
	immup_folder(TAKES[1], folder, sizeof folder);
	CHECK(!strcmp(game, "Super Metroid (USA)") && when == shot_secs(2026, 11, 20, 9, 12, 40) && !strcmp(folder, "SNES"), "a recording's game, time and system");

	put(card, "Screenshots/SNES/B 2026-11-20 09.10.00.png", "abc");
	put(card, "Screenshots/SNES/A 2026-11-19 09.10.00.png", "older");
	put(card, "Screenshots/GB/C 2026-11-20 09.10.01.mp4", "video");
	put(card, "Screenshots/GB/Empty 2026-11-20 09.10.01.png", "");
	put(card, "Screenshots/GB/readme.txt", "x");
	put(card, "Screenshots/.hidden/D 2026-11-20 09.10.01.png", "x");
	put(card, "Pictures/E 2026-11-20 09.10.01.png", "x");
	CHECK(symlink("/etc/passwd", (snprintf(p, sizeof p, "%s/Screenshots/GB/L 2026-11-20 09.10.01.png", card), p)) == 0, "a link");

	CHECK(immup_read(card, A, &l) == IMMUP_NEW && l, "no list yet");
	n = immup_waiting(card, l, &f);
	CHECK(n == 3 && !strcmp(f[0].path, "Screenshots/SNES/A 2026-11-19 09.10.00.png") && !strcmp(f[1].path, one.path) && strstr(f[2].path, ".mp4"),
	      "three wait, the oldest first: %d", n);
	free(f);
	CHECK(!immup_add(card, &one, 1), "a line with no list to put it in is no line");
	CHECK(stat((snprintf(p, sizeof p, "%s/%s", card, one.path), p), &st) == 0, "the file");
	one.size = (long)st.st_size;
	one.mtime = (long)st.st_mtime;
	CHECK(immup_begin(card, A, "http://x:2283") && immup_add(card, &one, 1), "a list begun, and a line in it");
	immup_note(l, &one);
	CHECK(immup_has(l, one.path) && immup_has_sha(l, one.sha), "and in memory");
	immup_free(l);
	CHECK(immup_read(card, A, &l) == IMMUP_OURS && immup_has(l, one.path) && immup_has_sha(l, one.sha) && !immup_has(l, "x"), "read back");
	n = immup_waiting(card, l, &f);
	CHECK(n == 2, "two wait: %d", n);
	free(f);
	/* The same name, another picture */
	put(card, one.path, "another");
	n = immup_waiting(card, l, &f);
	CHECK(n == 3 && !immup_has(l, one.path) && immup_has_sha(l, one.sha), "a name with another picture in it waits: %d", n);
	free(f);
	put(card, one.path, "abc");
	immup_free(l);
	CHECK(immup_read(card, B, &l) == IMMUP_OTHER && !immup_has(l, one.path), "another account's list is not read as ours");
	immup_free(l);

	/* The power went in the middle of a line */
	snprintf(p, sizeof p, "%s/%s", card, IMMUP_LIST);
	fd = open(p, O_WRONLY | O_APPEND);
	CHECK(write(fd, "a9993e364706816aba3e25717850c26c9cd0d89d\t3.000\tScreenshots/SNES/A 2026-11", 73) == 73, "half a line");
	close(fd);
	CHECK(immup_read(card, A, &l) == IMMUP_OURS && immup_has(l, one.path) && !immup_has(l, "Screenshots/SNES/A 2026-11"), "half a line is none");
	immup_free(l);
	snprintf(one.path, sizeof one.path, "Screenshots/SNES/A 2026-11-19 09.10.00.png");
	CHECK(immup_add(card, &one, 1), "the next line after it");
	CHECK(immup_read(card, A, &l) == IMMUP_OURS && immup_has(l, one.path), "is whole");
	immup_free(l);
	b = syncfile_read(p, 100000, NULL);
	CHECK(b && !strstr(b, "2026-11a999"), "and the half is gone: [%s]", b ? b : "");
	free(b);
	CHECK(immup_sha((snprintf(p, sizeof p, "%s/Screenshots/SNES/B 2026-11-20 09.10.00.png", card), p), sha, NULL, NULL) &&
	      !strcmp(sha, "a9993e364706816aba3e25717850c26c9cd0d89d"), "a file's SHA-1: [%s]", sha);
	CHECK(!immup_sha("/nonexistent", sha, NULL, NULL), "a file that is not there has none");
	/* What a card from a computer can hold */
	put(card, IMMUP_LIST, "\xff\xfe garbage\n\n\n");
	CHECK(immup_read(card, A, &l) == IMMUP_NEW, "a file that is no list is no list");
	immup_free(l);
	put(card, IMMUP_LIST, "");
	CHECK(immup_read(card, A, &l) == IMMUP_NEW, "nor one of nothing");
	immup_free(l);
	/* One the card does not give */
	snprintf(p, sizeof p, "%s/%s", card, IMMUP_LIST);
	CHECK(chmod(p, 0) == 0 && immup_read(card, A, &l) == IMMUP_UNREAD, "a list that cannot be read is not no list");
	immup_free(l);
	CHECK(chmod(p, 0644) == 0 && unlink(p) == 0 && mkdir(p, 0755) == 0 && immup_read(card, A, &l) == IMMUP_UNREAD, "nor is a folder by its name");
	immup_free(l);
	CHECK(rmdir(p) == 0, "gone");
	/* Ten thousand of them */
	CHECK(immup_begin(card, A, "x"), "a list again");
	f = calloc(10000, sizeof *f);
	for (int i = 0; i < 10000; i++) {
		snprintf(f[i].path, sizeof f[i].path, "Screenshots/SNES/G%05d 2026-11-20 09.10.00.png", i);
		snprintf(f[i].sha, sizeof f[i].sha, "%040d", i);
	}
	CHECK(immup_add(card, f, 10000) && immup_read(card, A, &l) == IMMUP_OURS, "ten thousand lines");
	n = 0;
	for (int i = 0; i < 10000; i++) n += immup_has(l, f[i].path) && immup_has_sha(l, f[i].sha);
	CHECK(n == 10000 && !immup_has(l, "Screenshots/SNES/G10000 2026-11-20 09.10.00.png"), "every one is there: %d", n);
	immup_free(l);
	free(f);
}

/* ---- the pictures kept -------------------------------------------------------------- */

static void of_size(const char *path, long n, time_t at)
{
	FILE *f = fopen(path, "w");
	struct timespec t[2] = { { .tv_sec = at }, { .tv_sec = at } };

	if (!f) return;
	for (long i = 0; i < n; i++) fputc('x', f);
	fclose(f);
	utimensat(AT_FDCWD, path, t, 0);
}

static void id_n(int i, uint8_t id[16])
{
	memset(id, 0, 16);
	id[6] = 0x40;
	id[8] = 0x80;
	id[14] = (uint8_t)(i >> 8);
	id[15] = (uint8_t)i;
}

/* A card with this much free but for what is in the folder; under 0, one that
 * does not say */
static long long g_card_has;
static long long card_of(const char *dir)
{
	long long left = g_card_has;
	DIR *d = left < 0 ? NULL : opendir(dir);
	struct dirent *e;
	struct stat st;

	if (!d) return left;
	while ((e = readdir(d)))
		if (fstatat(dirfd(d), e->d_name, &st, 0) == 0 && S_ISREG(st.st_mode)) left -= st.st_size;
	closedir(d);
	return left;
}

static void cache_room(const char *root)
{
	const long long floor = (long long)RECP_MIN_FREE;
	char dir[1100], p[1300];
	uint8_t id[16];
	time_t now = time(NULL);
	imm_photo one = { .when = 5 };
	int n = 0;

	snprintf(dir, sizeof dir, "%s/room", root);
	imc_card(card_of, 1000);
	g_card_has = floor + 100000;
	CHECK(imc_open(dir, 10000, 4000), "the folder made");
	for (int i = 0; i < 90; i++) {
		id_n(i, id);
		imc_path(id, false, p, sizeof p);
		of_size(p, 100, now - (200 - i) * 86400);
	}
	imc_close();
	CHECK(imc_open(dir, 10000, 4000) && imc_room() && imc_bytes(&n) == 9000 && n == 90, "a card with room keeps them all: %d", n);
	/* The player's own files came: what is over goes, the oldest first */
	g_card_has = floor + 5000;
	CHECK(imc_room() && imc_bytes(&n) <= 5000 && n >= 40, "less room, fewer pictures: %d of them, %lld", n, imc_bytes(NULL));
	id_n(89, id);
	CHECK(imc_has(id, false), "the one seen last is there");
	id_n(0, id);
	CHECK(!imc_has(id, false), "and the one seen longest ago is not");
	n = (int)imc_bytes(NULL);
	CHECK(imc_room() && imc_bytes(NULL) == n, "asked again with nothing changed, nothing goes");
	/* Under the least there are none, and it stays so */
	g_card_has = floor + 900;
	CHECK(!imc_room() && imc_bytes(&n) == 0 && !n && !imc_room(), "no room: none is kept, and none is to be asked for");
	CHECK(!imc_list_save("all", &one, 1), "nor a list");
	g_card_has = floor - 5000;
	CHECK(!imc_room(), "nor under the player's room");
	g_card_has = -1;
	CHECK(imc_room(), "a card that does not say is not refused");
	imc_clear(dir);
	imc_close();
	imc_card(NULL, 0);
}

static void cache(const char *root)
{
	char dir[512], p[1100], q[1100];
	uint8_t id[16];
	imm_photo ph[3] = { { .when = -5, .name = "a" }, { .when = 7, .name = "b" }, { .when = 9, .name = "c" } }, *got = NULL;
	imm_album al = { .id = A, .name = "Lisbon", .count = 3 }, back[2];
	time_t now = time(NULL);
	struct stat st;
	int n = 0, there = 0;

	snprintf(dir, sizeof dir, "%s/user/album/immich", root);
	id_n(1, id);
	CHECK(!imc_has(id, false), "nothing before it is open");
	CHECK(imc_open(dir, 10000, 4000), "the folder made");
	/* A hundred small ones of 100 bytes, each seen a day after the last */
	for (int i = 0; i < 100; i++) {
		id_n(i, id);
		imc_path(id, false, p, sizeof p);
		of_size(p, 100, now - (200 - i) * 86400);
	}
	snprintf(p, sizeof p, "%s/evil.sh", dir);
	of_size(p, 10, now);
	snprintf(p, sizeof p, "%s/" A ".jpg.part", dir);
	of_size(p, 10, now);
	snprintf(p, sizeof p, "%s/" A "x.jpg", dir);
	of_size(p, 10, now);
	imc_close();
	CHECK(imc_open(dir, 10000, 4000) && imc_bytes(&n) == 10000 && n == 100, "a hundred are there, and no other file counts: %lld, %d", imc_bytes(NULL), n);
	snprintf(p, sizeof p, "%s/evil.sh", dir);
	snprintf(q, sizeof q, "%s/" A ".jpg.part", dir);
	CHECK(access(p, F_OK) != 0 && access(q, F_OK) != 0, "a file of no picture's name does not stay");
	id_n(0, id);
	imc_seen(id);   /* the oldest, on the screen now */
	id_n(500, id);
	imc_path(id, false, p, sizeof p);
	of_size(p, 100, now);
	imc_put(id, false);
	CHECK(imc_bytes(&n) <= 9000 && n == 90, "past the limit, down to nine tenths of it: %lld, %d", imc_bytes(NULL), n);
	CHECK(imc_has(id, false), "the new one is there");
	id_n(0, id);
	CHECK(imc_has(id, false), "and the one just seen");
	for (int i = 1; i <= 11; i++) {
		id_n(i, id);
		imc_path(id, false, p, sizeof p);
		there += imc_has(id, false) || access(p, F_OK) == 0;
	}
	CHECK(there == 0, "the eleven seen least recently are gone, and their files: %d", there);
	/* The larger ones have a limit of their own */
	for (int i = 20; i < 26; i++) {
		id_n(i, id);
		imc_path(id, true, p, sizeof p);
		of_size(p, 900, now);
		imc_put(id, true);
	}
	there = 0;
	for (int i = 20; i < 26; i++) {
		id_n(i, id);
		there += imc_has(id, true);
	}
	CHECK(there == 3 || there == 4, "of six larger ones, those that fit: %d", there);
	id_n(20, id);
	CHECK(imc_has(id, false), "a picture that lost its larger one keeps its small one");
	id_n(0, id);
	imc_path(id, false, p, sizeof p);
	imc_close();
	CHECK(stat(p, &st) == 0 && st.st_mtime >= now - 5, "when it was seen is on the card after");
	CHECK(!imc_has(id, false), "closed, it holds nothing");

	CHECK(!imc_list_save("all", ph, 3), "no list is kept while it is closed");
	CHECK(imc_open(dir, 10000, 4000), "again");
	CHECK(imc_list_save("all", ph, 3) && (n = imc_list_load("all", &got)) == 3 && got[0].when == -5 && !strcmp(got[2].name, "c"), "a list kept, and read");
	free(got);
	CHECK(!imc_list_save("../x", ph, 3) && !imc_list_save("", ph, 3) && !imc_list_save("a/b", ph, 3), "a name that leaves the folder is none");
	CHECK(imc_list_load("none", &got) == -1 && !got, "a list never kept");
	snprintf(p, sizeof p, "%s/all.list", dir);
	CHECK(truncate(p, 60) == 0 && imc_list_load("all", &got) == -1 && !got, "one cut short is none");
	CHECK(imc_albums_save(&al, 1) && imc_albums_load(back, 2) == 1 && !strcmp(back[0].name, "Lisbon"), "the albums");
	for (int i = 0; i < IMC_LISTS + 8; i++) {
		snprintf(q, sizeof q, "l%d", i);
		imc_list_save(q, ph, 3);
		snprintf(p, sizeof p, "%s/l%d.list", dir, i);
		of_size(p, 40, now - 1000 + i);
	}
	imc_close();
	imc_open(dir, 10000, 4000);
	snprintf(p, sizeof p, "%s/l0.list", dir);
	snprintf(q, sizeof q, "%s/l%d.list", dir, IMC_LISTS + 7);
	CHECK(access(p, F_OK) != 0 && access(q, F_OK) == 0, "the lists have a limit, the oldest first");
	imc_clear(dir);
	CHECK(access(dir, F_OK) != 0 && !imc_ready(), "Disconnect leaves no folder");
	imc_close();
}

int main(void)
{
	char root[] = "/tmp/zyperos-immich-XXXXXX", cmd[128];

	setenv("TZ", "UTC", 1);
	if (!mkdtemp(root)) return 1;
	addresses();
	ids();
	sign_in();
	albums();
	photos();
	words();
	the_list(root);
	cache(root);
	cache_room(root);
	snprintf(cmd, sizeof cmd, "rm -rf %s", root);
	if (system(cmd) != 0) printf("  note: %s is left\n", root);
	printf("immich-check: %d ok, %d failed\n", oks, fails);
	return fails ? 1 : 0;
}
