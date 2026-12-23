/* SPDX-License-Identifier: GPL-3.0-only */
/* POWER's time to turn the handheld on, in its power chip (src/pwron.h) */
#include "pwron.h"

#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifdef __linux__
#include <linux/i2c.h>
#include <linux/i2c-dev.h>
#include <sys/ioctl.h>
#endif

int pwron_index(const pwron_chip *c, unsigned ms)
{
	int i, best = 0;
	unsigned far = ~0u;

	if (!c) return 0;
	for (i = 0; i < c->n; i++) {
		unsigned d = ms > c->times[i].ms ? ms - c->times[i].ms : c->times[i].ms - ms;

		if (d < far) { far = d; best = i; }
	}
	return best;
}

bool pwron_get(const pwron_chip *c, const pwron_bus *b, unsigned *ms)
{
	int v, i;

	if (!c || !b || !b->get || (v = b->get(b->ctx, c->reg)) < 0) return false;
	for (i = 0; i < c->n; i++)
		if ((v & c->mask) == c->times[i].bits) {
			if (ms) *ms = c->times[i].ms;
			return true;
		}
	return false;
}

bool pwron_set(const pwron_chip *c, const pwron_bus *b, unsigned ms)
{
	int v, want;

	if (!c || !b || !b->get || !b->set || !c->n) return false;
	if ((v = b->get(b->ctx, c->reg)) < 0) return false;
	want = (v & ~c->mask) | c->times[pwron_index(c, ms)].bits;
	if (want == v) return true;
	if (b->set(b->ctx, c->reg, (unsigned char)want) < 0) return false;
	return b->get(b->ctx, c->reg) == want;
}

/* `name` has one of the space-separated `words` in it */
static bool has_word(const char *name, const char *words)
{
	char w[32];

	while (*words) {
		size_t n = strcspn(words, " ");

		if (n && n < sizeof w) {
			memcpy(w, words, n);
			w[n] = '\0';
			if (strstr(name, w)) return true;
		}
		words += n;
		while (*words == ' ') words++;
	}
	return false;
}

int pwron_find_bus(const pwron_chip *c, const char *sysdir)
{
	DIR *d;
	struct dirent *e;
	int found = -1;

	if (!c || !sysdir || !(d = opendir(sysdir))) return -1;
	while (found < 0 && (e = readdir(d))) {
		char path[512], name[64] = "";
		unsigned bus, addr;
		char tail;
		FILE *f;

		/* "0-0020": the bus, then the address in four hex digits */
		if (sscanf(e->d_name, "%u-%4x%c", &bus, &addr, &tail) != 2 || addr != c->addr) continue;
		snprintf(path, sizeof path, "%s/%s/name", sysdir, e->d_name);
		if (!(f = fopen(path, "r"))) continue;
		if (fgets(name, sizeof name, f) && has_word(name, c->names)) found = (int)bus;
		fclose(f);
	}
	closedir(d);
	return found;
}

#ifdef __linux__
typedef struct { int fd; } i2c_ctx;

static int i2c_byte(int fd, char rw, unsigned char reg, unsigned char *v)
{
	union i2c_smbus_data data;
	struct i2c_smbus_ioctl_data io = { .read_write = rw, .command = reg,
	                                   .size = I2C_SMBUS_BYTE_DATA, .data = &data };

	data.byte = *v;
	if (ioctl(fd, I2C_SMBUS, &io) < 0) return -1;
	*v = data.byte;
	return 0;
}

static int i2c_get(void *ctx, unsigned char reg)
{
	unsigned char v = 0;

	return i2c_byte(((i2c_ctx *)ctx)->fd, I2C_SMBUS_READ, reg, &v) < 0 ? -1 : v;
}

static int i2c_set(void *ctx, unsigned char reg, unsigned char v)
{
	return i2c_byte(((i2c_ctx *)ctx)->fd, I2C_SMBUS_WRITE, reg, &v);
}

bool pwron_open(const pwron_chip *c, pwron_bus *out)
{
	char dev[32];
	i2c_ctx *x;
	int bus = pwron_find_bus(c, "/sys/bus/i2c/devices"), fd;

	if (!out || bus < 0) return false;
	snprintf(dev, sizeof dev, "/dev/i2c-%d", bus);
	if ((fd = open(dev, O_RDWR | O_CLOEXEC)) < 0) return false;
	/* The kernel's driver has the address: taken beside it (pwron.h) */
	if (ioctl(fd, I2C_SLAVE_FORCE, (long)c->addr) < 0 || !(x = malloc(sizeof *x))) {
		close(fd);
		return false;
	}
	x->fd = fd;
	*out = (pwron_bus){ i2c_get, i2c_set, x };
	return true;
}

void pwron_close(pwron_bus *b)
{
	if (!b || !b->ctx) return;
	close(((i2c_ctx *)b->ctx)->fd);
	free(b->ctx);
	*b = (pwron_bus){ 0 };
}
#else
bool pwron_open(const pwron_chip *c, pwron_bus *out) { (void)c; (void)out; return false; }
void pwron_close(pwron_bus *b) { (void)b; }
#endif
