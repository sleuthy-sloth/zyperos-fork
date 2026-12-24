/* A recording's encoder that makes no video (test/rec.py): it writes down
 * what Diatom hands it (src/recproto.h), a line a message, as the file it was
 * asked for, and answers as ZyperOS's zyrec does. FAKE_REC makes it a bad
 * one: "slow" takes four frames a second, "stuck" nothing for four seconds,
 * "full" says the card is after 30 frames, "big" that the file is, "dies" goes at the first byte,
 * "crash" after 30 frames, with what zyrec leaves of a file then, which
 * --finish makes the recording of. */
#include "recproto.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

static bool take(void *to, size_t n)
{
	char *p = to;

	while (n) {
		const ssize_t k = read(RECP_FD, p, n);

		if (k <= 0) return false;
		p += k;
		n -= (size_t)k;
	}
	return true;
}

int main(int argc, char **argv)
{
	const char *mode = getenv("FAKE_REC"), *out = argc > 2 ? argv[2] : "";
	const double rate = argc > 4 ? atof(argv[4]) : 1;
	char dir[1200], said[160];
	uint8_t *b = malloc(RECP_MAX_BYTES);
	long long end = -1, last = 0;
	recp_head h;
	int frames = 0;
	FILE *f;

	if (!mode) mode = "";
	if (!b) return 1;
	if (argc == 5 && !strcmp(argv[1], "--finish") && !strcmp(argv[3], "--as")) {
		static const char mended[] = "SAVED\tms=500\tframes=30\tbytes=1000\tcpu_ms=5\n";

		if (strcmp(mode, "crash") || rename(argv[2], argv[4]) != 0) return 1;
		return send(RECP_FD, mended, sizeof mended - 1, 0) < 0;
	}
	if (!strcmp(mode, "dies")) {
		take(b, 1);
		return 3;
	}
	if (!strcmp(mode, "stuck")) sleep(4);
	snprintf(dir, sizeof dir, "%s", out);
	for (char *s = dir + 1; *s; s++)
		if (*s == '/') {
			*s = '\0';
			mkdir(dir, 0755);
			*s = '/';
		}
	if (!strcmp(mode, "crash")) {
		const char *name = strrchr(out, '/') + 1;

		snprintf(dir, sizeof dir, "%.*s.%s%s", (int)(name - out), out, name, RECP_PART);
	}
	if (!(f = fopen(dir, "w"))) return 1;
	fprintf(f, "A");
	for (int i = 1; i < argc; i++) fprintf(f, "\t%s", argv[i]);
	fprintf(f, "\n");
	if (!strcmp(mode, "noroom") && send(RECP_FD, "FULL\n", 5, 0) != 5) return 1;
	while (take(&h, sizeof h) && h.bytes <= RECP_MAX_BYTES && take(b, h.bytes)) {
		last = h.at;
		if (h.kind == RECP_FRAME) {
			recp_frame p;

			memcpy(&p, b, sizeof p);
			fprintf(f, "F\t%lld\t%u\t%u\t%u\t%lu\t%u\n", (long long)h.at, p.w, p.h, p.fmt,
			        crc32(0L, b + sizeof p, h.bytes - (uInt)sizeof p), (unsigned)(h.bytes - sizeof p));
			frames++;
			if (!strcmp(mode, "slow")) usleep(250000);
			if (!strcmp(mode, "crash") && frames == 30) {
				fclose(f);
				_exit(139);
			}
			if (!strcmp(mode, "full") && frames == 30 && send(RECP_FD, "FULL\n", 5, 0) != 5) return 1;
			if (!strcmp(mode, "big") && frames == 30 && send(RECP_FD, "BIG\n", 4, 0) != 4) return 1;
		} else if (h.kind == RECP_SOUND) {
			bool loud = false;

			for (uint32_t i = 0; i < h.bytes && !loud; i++) loud = b[i] != 0;
			fprintf(f, "S\t%lld\t%u\t%d\n", (long long)h.at, h.bytes / 4, loud);
		} else {
			end = h.at;
			break;
		}
	}
	fprintf(f, "E\t%lld\n", end);
	fclose(f);
	if (!strcmp(mode, "noroom")) {
		unlink(out);
		return send(RECP_FD, "FAILED\twhy=the card is full\n", 29, 0) != 29;
	}
	snprintf(said, sizeof said, "SAVED\tms=%ld\tframes=%d\tbytes=1000\tcpu_ms=5\n", (long)((double)last * 1000 / rate), frames);
	return send(RECP_FD, said, strlen(said), 0) < 0;
}
