/*
 * The A133's system and GPU supply (the Brick kernel's patch 0072), its driver
 * itself built for this computer and probed on made-up chips: the voltage it
 * asks for is the one TrimUI's boot0 picks for that chip, whose table is
 * written again here from boot0's own code (the Brick's 1.1.1, at 0x21788):
 *
 *   version 0, 3, 4                       950 mV
 *   grade 0x8000                          940 mV
 *   grade 0x200 0x600 0x620 0x640 0x800
 *         0x1000 0x1400 0x2000 0x4000     bin 4: 920 mV, else 940
 *   any other grade                       the fuses' extra bit: 920 mV, else
 *                                         by the bin, as above
 *
 * and nothing at all for a chip whose grade reads as nothing, or a supply that
 * is not there yet. tools/a133supply-check.sh builds it.
 */
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* What the driver takes from the kernel */
typedef uint32_t u32;
typedef uint64_t phys_addr_t;
#define __iomem
#define IS_ERR(p) ((intptr_t)(p) < 0 && (intptr_t)(p) > -4096)
#define PTR_ERR(p) ((int)(intptr_t)(p))
#define EPROBE_DEFER 517
struct device { int unused; };
struct platform_device { struct device dev; void *data; };
struct of_device_id { const char *compatible; };
struct platform_driver {
	int (*probe)(struct platform_device *);
	struct { const char *name; const struct of_device_id *of_match_table; bool suppress_bind_attrs; } driver;
};
struct regulator { int uv, asked, takes; };
static struct regulator g_sys;
static intptr_t g_get;                  /* the supply's answer: 0 it, or an error */
static u32 g_version, g_grade, g_bin, g_ext;
static int g_mapped;
static u32 g_word;

static void *ioremap(phys_addr_t at, unsigned n)
{
	(void)n;
	g_word = at == 0x03000024 ? g_version : at == 0x03006200 ? g_grade : at == 0x0300621c ? g_bin :
		 at == 0x03006228 ? g_ext : 0xdeadbeef;
	g_mapped++;
	return &g_word;
}
static u32 readl(const void *p) { return *(const u32 *)p; }
static void iounmap(void *p) { (void)p; g_mapped--; }
static struct regulator *devm_regulator_get_optional(struct device *d, const char *id)
{
	(void)d;
	if (strcmp(id, "sys")) return (struct regulator *)(intptr_t)-ENODEV;
	return g_get ? (struct regulator *)g_get : &g_sys;
}
static int regulator_get_voltage(struct regulator *r) { return r->uv; }
static int regulator_set_voltage(struct regulator *r, int lo, int hi)
{
	r->asked++;
	if (lo != hi || !r->takes) return -EINVAL;
	r->uv = lo;
	return 0;
}
static void platform_set_drvdata(struct platform_device *p, void *d) { p->data = d; }
#define dev_info(d, ...) ((void)(d), (void)snprintf(g_said, sizeof g_said, __VA_ARGS__))
#define dev_warn dev_info
#define dev_err dev_info
#define builtin_platform_driver(d) static struct platform_driver *const g_driver = &(d)
static char g_said[200];

#include "sun50iw10-sys-voltage.c"

static int g_fails, g_n;

static void chip(u32 version, u32 grade, u32 bin, u32 ext, int want)
{
	struct platform_device p = { { 0 }, NULL };
	int ret;

	/* The registers' other bits set too: only the fields count */
	g_version = 0x18550000 | 0x40 | version;
	g_grade = 0x92c00000 | grade;
	g_bin = 0xabc00000 | bin << 12 | 0x5a5;
	g_ext = ext << 31 | 0x1234;
	g_sys = (struct regulator){ 900000, 0, 1 };
	ret = g_driver->probe(&p);
	g_n++;
	if (ret || g_sys.uv != want || g_mapped) {
		printf("  FAIL version %u grade 0x%04x bin %u ext %u: %d uV (%d), boot0 sets %d\n",
		       version, grade, bin, ext, g_sys.uv, ret, want);
		g_fails++;
	}
}

static void expect(bool good, const char *what)
{
	g_n++;
	if (good) return;
	printf("  FAIL %s (%s)\n", what, g_said);
	g_fails++;
}

int main(void)
{
	static const u32 fast[] = { 0x200, 0x600, 0x620, 0x640, 0x800, 0x1000, 0x1400, 0x2000, 0x4000 };
	static const u32 others[] = { 0x0400, 0x0001, 0x0c00, 0x8001, 0xc000 };
	struct platform_device p = { { 0 }, NULL };
	unsigned v, i, b, e;

	for (v = 0; v < 8; v++)
		for (b = 0; b < 16; b++)
			for (e = 0; e < 2; e++) {
				bool early = v == 0 || v == 3 || v == 4;
				int by_bin = b == 4 ? 920000 : 940000;

				chip(v, 0x8000, b, e, early ? 950000 : 940000);
				for (i = 0; i < sizeof fast / sizeof *fast; i++)
					chip(v, fast[i], b, e, early ? 950000 : by_bin);
				for (i = 0; i < sizeof others / sizeof *others; i++)
					chip(v, others[i], b, e, early ? 950000 : e ? 920000 : by_bin);
			}
	/* A grade that reads as nothing: the voltage it has, never asked */
	for (i = 0; i < 2; i++) {
		chip(6, i ? 0xffff : 0, 0, 0, 900000);
		expect(!g_sys.asked, "a chip whose grade is not read asked for a voltage");
	}
	/* The supply not there yet: later, and one that refuses keeps its own */
	g_get = -EPROBE_DEFER;
	expect(g_driver->probe(&p) == -EPROBE_DEFER, "a supply not there yet is not waited for");
	g_get = 0;
	g_grade = 0x8000;
	g_version = 6;
	g_sys = (struct regulator){ 900000, 0, 0 };
	expect(g_driver->probe(&p) == -EINVAL && g_sys.uv == 900000, "a refused voltage is not said");
	if (g_fails) return 1;
	printf("  ok   %d made-up chips: boot0's voltage for each, and none for one that is not read\n", g_n);
	return 0;
}
