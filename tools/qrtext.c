/* SPDX-License-Identifier: GPL-3.0-only */
/* qrtext TEXT: TEXT's QR code as src/qr.c makes it, for the pictures drawn
 * on the host (design/tools/genclosed.py draws the missing-files screen's
 * code from it): the modules on a side, then each row as a line of 0 (light)
 * and 1 (dark), with no quiet zone. make check-qr holds it to qr_encode. */
#include "../src/qr.h"

#include <stdio.h>

int main(int argc, char **argv)
{
	static unsigned char m[QR_SIZE_MAX * QR_SIZE_MAX];
	int size;

	if (argc != 2) {
		fputs("usage: qrtext TEXT\n", stderr);
		return 2;
	}
	size = qr_encode(argv[1], m);
	if (!size) {
		fprintf(stderr, "qrtext: %s does not fit in a version %d code\n", argv[1], QR_VERSION_MAX);
		return 1;
	}
	printf("%d\n", size);
	for (int y = 0; y < size; y++) {
		for (int x = 0; x < size; x++) putchar(m[y * size + x] ? '1' : '0');
		putchar('\n');
	}
	return 0;
}
