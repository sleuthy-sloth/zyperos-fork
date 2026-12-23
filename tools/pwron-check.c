/* POWER's time to turn the handheld on, in its power chip (src/pwron.h):
 * the two chips' registers as their datasheets have them, against a stand-in
 * for the chip, and the chip found among a stand-in for the kernel's I2C
 * devices. Links src/pwron.c and nothing else. */
#include "../src/device/pwron_chips.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int fails;

static void ck(int cond, const char *what)
{
	if (!cond) { printf("  FAIL %s\n", what); fails++; }
}

/* A chip: its registers, how often one was written, and two ways to fail */
typedef struct {
	unsigned char reg[256];
	int  writes;
	bool dead;      /* no read answers */
	bool stuck;     /* a write is taken and changes nothing */
} chip;

static int c_get(void *ctx, unsigned char r)
{
	chip *c = ctx;

	return c->dead ? -1 : c->reg[r];
}

static int c_set(void *ctx, unsigned char r, unsigned char v)
{
	chip *c = ctx;

	c->writes++;
	if (!c->stuck) c->reg[r] = v;
	return 0;
}

static void the_rk817(void)
{
	chip c = { 0 };
	pwron_bus b = { c_get, c_set, &c };
	unsigned ms = 0;

	printf("the RK817 (0xF7, bit 7: 0 is 500 ms, 1 is 100 ms):\n");
	c.reg[0xf7] = 0x06;   /* as the Pixel 2 and the R36S come */
	ck(pwron_get(&PWRON_RK817, &b, &ms) && ms == 500, "as it comes, it says 500 ms");
	ck(pwron_set(&PWRON_RK817, &b, 0) && c.reg[0xf7] == 0x86 && c.writes == 1,
	   "the shortest sets bit 7 and leaves the other bits: one write");
	ck(pwron_get(&PWRON_RK817, &b, &ms) && ms == 100, "and then it says 100 ms");
	ck(pwron_set(&PWRON_RK817, &b, 100) && c.writes == 1, "set to what it has, nothing is written");
	ck(pwron_set(&PWRON_RK817, &b, 500) && c.reg[0xf7] == 0x06 && c.writes == 2, "500 ms clears the bit again");
	ck(pwron_set(&PWRON_RK817, &b, 2000) && c.reg[0xf7] == 0x06, "a time it has not is its nearest: 2 s is 500 ms");
	ck(pwron_set(&PWRON_RK817, &b, 300) && c.reg[0xf7] == 0x86, "and between two, the shorter");
	c.reg[0xf7] = 0x7e;
	ck(pwron_set(&PWRON_RK817, &b, 100) && c.reg[0xf7] == 0xfe && pwron_set(&PWRON_RK817, &b, 500) &&
	   c.reg[0xf7] == 0x7e, "whatever the other seven bits are, they stay");
	ck(c.reg[0xf6] == 0 && c.reg[0xf8] == 0, "no other register is written");
}

static void the_axp717(void)
{
	chip c = { 0 };
	pwron_bus b = { c_get, c_set, &c };
	unsigned ms = 0;

	printf("the AXP717 (0x26, bits 1:0: 128 ms, 512 ms, 1 s, 2 s):\n");
	c.reg[0x26] = 0x1e;   /* as TrimUI left the Brick's */
	ck(pwron_get(&PWRON_AXP717, &b, &ms) && ms == 1000, "as TrimUI left it, it says 1 s");
	ck(pwron_set(&PWRON_AXP717, &b, 0) && c.reg[0x26] == 0x1c && c.writes == 1,
	   "the shortest is 128 ms: 0x1c, the forced power-off and the long press as they were");
	ck(pwron_set(&PWRON_AXP717, &b, 512) && c.reg[0x26] == 0x1d, "512 ms");
	ck(pwron_set(&PWRON_AXP717, &b, 1000) && c.reg[0x26] == 0x1e, "1 s");
	ck(pwron_set(&PWRON_AXP717, &b, 2000) && c.reg[0x26] == 0x1f && pwron_get(&PWRON_AXP717, &b, &ms) && ms == 2000,
	   "2 s");
	ck(pwron_set(&PWRON_AXP717, &b, 100) && c.reg[0x26] == 0x1c, "the RK817's 100 ms is its 128 ms");
	ck(pwron_set(&PWRON_AXP717, &b, 500) && c.reg[0x26] == 0x1d, "and the RK817's 500 ms its 512 ms");
	ck(pwron_index(&PWRON_AXP717, 0) == 0 && pwron_index(&PWRON_AXP717, 60000) == 3 &&
	   pwron_index(&PWRON_AXP717, 750) == 1, "the nearest of four, the shorter of two as near");
}

static void a_chip_that_does_not_answer(void)
{
	chip c = { 0 };
	pwron_bus b = { c_get, c_set, &c };
	unsigned ms = 77;

	printf("a chip that does not answer, or does not take it:\n");
	c.dead = true;
	ck(!pwron_get(&PWRON_RK817, &b, &ms) && ms == 77, "no read: no time, and nothing said for one");
	ck(!pwron_set(&PWRON_RK817, &b, 100) && c.writes == 0, "and nothing written");
	c.dead = false;
	c.stuck = true;
	c.reg[0xf7] = 0x06;
	ck(!pwron_set(&PWRON_RK817, &b, 100), "a write that changed nothing is not a time set");
	ck(!pwron_get(NULL, &b, &ms) && !pwron_set(&PWRON_RK817, NULL, 100) && pwron_index(NULL, 5) == 0,
	   "no chip, no bus: nothing, safely");
}

static char dir[] = "/tmp/zyperos-pwron-check-XXXXXX";

static void dev(const char *entry, const char *name)
{
	char p[256];
	FILE *f;

	snprintf(p, sizeof p, "%s/%s", dir, entry);
	mkdir(p, 0755);
	snprintf(p, sizeof p, "%s/%s/name", dir, entry);
	if ((f = fopen(p, "w"))) { fputs(name, f); fclose(f); }
}

static void undev(const char *entry)
{
	char p[256];

	snprintf(p, sizeof p, "%s/%s/name", dir, entry); unlink(p);
	snprintf(p, sizeof p, "%s/%s", dir, entry); rmdir(p);
}

static void the_chip_among_the_buses(void)
{
	printf("the chip found among the kernel's I2C devices:\n");
	if (!mkdtemp(dir)) { ck(0, "a folder for the stand-in"); return; }
	ck(pwron_find_bus(&PWRON_RK817, dir) == -1, "none there: none found");
	dev("i2c-0", "i2c-0");
	dev("2-001a", "es8316\n");
	dev("0-0020", "rk817\n");
	ck(pwron_find_bus(&PWRON_RK817, dir) == 0, "the Pixel 2's: rk817 at 0x20 on bus 0");
	ck(pwron_find_bus(&PWRON_AXP717, dir) == -1, "an AXP717 is not there");
	dev("6-0034", "axp2202\n");
	ck(pwron_find_bus(&PWRON_AXP717, dir) == 6, "the Brick's kernel names it axp2202: bus 6");
	undev("6-0034");
	dev("3-0034", "axp717\n");
	ck(pwron_find_bus(&PWRON_AXP717, dir) == 3, "Linux's own name, axp717: bus 3");
	undev("3-0034");
	dev("3-0034", "ft5x06\n");
	ck(pwron_find_bus(&PWRON_AXP717, dir) == -1, "another chip at the same address is not it");
	undev("0-0020");
	dev("0-0021", "rk817\n");
	ck(pwron_find_bus(&PWRON_RK817, dir) == -1, "nor the name at another address");
	undev("0-0021"); undev("3-0034"); undev("2-001a"); undev("i2c-0");
	rmdir(dir);
	ck(pwron_find_bus(&PWRON_RK817, "/nonexistent/zyperos") == -1, "no such folder: none");
}

int main(void)
{
	the_rk817();
	the_axp717();
	a_chip_that_does_not_answer();
	the_chip_among_the_buses();
	if (fails) { printf("\n%d FAILED\n", fails); return 1; }
	printf("\nok: POWER's time to turn the handheld on is set as each chip keeps it\n");
	return 0;
}
