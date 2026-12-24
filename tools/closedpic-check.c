/* SPDX-License-Identifier: GPL-3.0-only */
/* make check-closedpic
 *
 * The missing-files picture as plastron's splash reads it
 * (package/splash/src/closedpic.h), over the pictures design/tools/genclosed.py
 * draws: every language's on the Brick (1024x768), the Smart Pro (its
 * 1280x720 framebuffer) and the Smart Pro S (its 720x1280 panel) unpacks at
 * its size and not at another; its corner is its ground (Salt & Pepper's, or
 * Beard's on the Smart Pro S); the Smart Pro S's, turned back as its panel
 * shows it, has its three step marks where the screen draws them (x 520 to
 * 620 of 1280, y 240 to 560 of 720), so a picture turned the wrong way fails; the picture in the
 * boot screen's language is taken where there is one, English's otherwise;
 * and the DRM splash (splash.c) shows it when the start says the card can't
 * start (/tmp/zyperos-no-start). */
#include "../plastron/buildroot/package/splash/src/closedpic.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int failures, pictures;

#define CHECK(cond, ...) do { \
	if (!(cond)) { printf("  FAIL: "); printf(__VA_ARGS__); printf(" (line %d)\n", __LINE__); failures++; } \
} while (0)

#define PKG "plastron/buildroot/package/splash"

static uint8_t *slurp(const char *path, size_t *n)
{
	FILE *f = fopen(path, "rb");
	uint8_t *b = NULL;
	long len;

	if (!f) return NULL;
	if (fseek(f, 0, SEEK_END) == 0 && (len = ftell(f)) > 0 && fseek(f, 0, SEEK_SET) == 0 &&
	    (b = malloc(len)) && fread(b, 1, len, f) == (size_t)len) *n = len;
	else { free(b); b = NULL; }
	fclose(f);
	return b;
}

/* The Smart Pro S's step marks, Beard's accent-ink, turned back: a quarter
 * turn clockwise undoes genclosed's counter-clockwise one. genclosed draws
 * them at x 56 to 96 of 1368 units, in the tile from y 224 to 664 of 768, at
 * the panel's 1280x720 */
static void marks_in_place(const uint32_t *px, const char *name)
{
	unsigned w = 720, h = 1280, found = 0, in = 0;

	for (unsigned py = 0; py < h; py++)
		for (unsigned pxx = 0; pxx < w; pxx++) {
			if (px[py * w + pxx] != 0xff476b00) continue;
			unsigned x = h - 1 - py, y = pxx;   /* on the 1280x720 screen */

			found++;
			in += x >= 51 && x < 91 && y >= 210 && y < 622;
		}
	CHECK(found > 300 && in == found, "%s: its step marks where the screen draws them (%u of %u pixels there)",
	      name, in, found);
}

static void folder(const char *dir, unsigned w, unsigned h, uint32_t ground, int turned)
{
	char path[512];
	DIR *d = opendir(dir);
	struct dirent *e;
	uint32_t *px = malloc((size_t)w * h * 4), *other = malloc((size_t)w * h * 4);
	int n = 0;

	while (d && (e = readdir(d))) {
		size_t len;
		uint8_t *file;

		if (strncmp(e->d_name, "closed-missing", 14) || !strstr(e->d_name, ".bin")) continue;
		snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
		if (!(file = slurp(path, &len))) { CHECK(0, "%s read", path); continue; }
		n++;
		pictures++;
		CHECK(closedpic_decode(file, len, px, w, h) == 0, "%s unpacks at %ux%u", path, w, h);
		CHECK(closedpic_decode(file, len, other, h, w) != 0 || w == h, "%s refused at %ux%u", path, h, w);
		CHECK(px[0] == ground && px[(size_t)w * h - 1] == ground, "%s: its corners %08x %08x, ground %08x",
		      path, px[0], px[(size_t)w * h - 1], ground);
		if (turned) marks_in_place(px, path);
		free(file);
	}
	if (d) closedir(d);
	CHECK(n == 10, "%s: %d pictures, one a language (10)", dir, n);
	snprintf(path, sizeof path, "%s/closed-missing", dir);
	unsetenv("zylang");
	CHECK(closedpic_load(path, px, w, h) == 0 && px[0] == ground, "%s: English's loads by its name", dir);
	CHECK(closedpic_load(path, px, h + 1, w) != 0, "%s: none at another size", dir);
	free(px);
	free(other);
}

static void languages(void)
{
	char dir[] = "/tmp/closedpic-XXXXXX", p[256];

	if (!mkdtemp(dir)) { CHECK(0, "a scratch folder"); return; }
	snprintf(p, sizeof p, "%s/closed-missing.bin", dir);
	fclose(fopen(p, "w"));
	snprintf(p, sizeof p, "%s/closed-missing-de.bin", dir);
	fclose(fopen(p, "w"));
	snprintf(p, sizeof p, "%s/closed-missing", dir);
	setenv("zylang", "de", 1);
	CHECK(strstr(closedpic_path(p), "closed-missing-de.bin") != NULL, "German's picture in German");
	setenv("zylang", "fr", 1);
	CHECK(strstr(closedpic_path(p), "closed-missing.bin") != NULL, "English's where French has none");
	setenv("zylang", "../de", 1);
	CHECK(strstr(closedpic_path(p), "closed-missing.bin") != NULL, "a language with a slash names no file");
	unsetenv("zylang");
	CHECK(strstr(closedpic_path(p), "closed-missing.bin") != NULL, "English's with no language");
	snprintf(p, sizeof p, "rm -rf %s", dir);
	if (system(p)) {}
}

/* splash.c watches for the start's word that the card can't start */
static void drm_splash(void)
{
	size_t n = 0;
	char *src = (char *)slurp(PKG "/src/splash.c", &n);

	if (!src) { CHECK(0, "splash.c read"); return; }
	src = realloc(src, n + 1);
	src[n] = '\0';
	CHECK(strstr(src, "\"/tmp/zyperos-no-start\"") && strstr(src, "closedpic_load(") &&
	      strstr(src, "closedpic_wait_power()"),
	      "splash.c shows the picture when /tmp/zyperos-no-start appears, and waits for POWER");
	free(src);
	src = (char *)slurp(PKG "/splash.mk", &n);
	if (!src) { CHECK(0, "splash.mk read"); return; }
	src = realloc(src, n + 1);
	src[n] = '\0';
	/* The DRM branch's install (after "else") puts a board's pictures in */
	const char *drm = strstr(src, "\nelse\n");
	CHECK(drm && strstr(drm, "closed-missing*.bin"), "splash.mk's DRM install puts the board's closed-missing*.bin in");
	free(src);
}

int main(void)
{
	puts("closedpic");
	folder(PKG, 1024, 768, 0xffe6e4da, 0);
	folder(PKG "/smartpro", 1280, 720, 0xff111310, 0);
	folder(PKG "/smartpros", 720, 1280, 0xffe6e4da, 1);
	languages();
	drm_splash();
	if (failures) { printf("closedpic: %d FAILED\n", failures); return 1; }
	printf("closedpic: ok, %d pictures\n", pictures);
	return 0;
}
