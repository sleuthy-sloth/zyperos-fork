/* SPDX-License-Identifier: GPL-3.0-only */
/* make check-n64-crc32: ParallelN64's CRC-32 with the CPU's CRC32
 * instructions (mk/patches/parallel-n64-crc32-armv8.patch) gives the sums
 * the table gave.
 *
 * Glide64 names each texture it has seen by this CRC, and compares it with
 * CRCs it made earlier in the same game, so a sum that differed for some
 * length or some address would show as a wrong or a missing texture, in
 * some game, some of the time. Built once with the file before the patch
 * (crc_before) and once with the file after it (crc_after), this takes
 * every length from 0 to 600 bytes at each of 16 alignments, with three
 * start values, and holds both to a third CRC-32 that works a bit at a
 * time, which shares no code with either. The patch takes eight bytes a
 * step and leaves the rest to the table, so the lengths cover no whole
 * step, many, and every count of bytes left over; the alignments cover a
 * read of eight bytes from any address.
 *
 * Says "instructions" when the file after was built with them
 * (__ARM_FEATURE_CRC32) and "table" when the computer has none, where the
 * file after is the table again and the check proves less. */
#include <stdio.h>
#include <stdint.h>
#include <stddef.h>

uint32_t crc_before(uint32_t crc, const uint8_t *buf, size_t len);
uint32_t crc_after(uint32_t crc, const uint8_t *buf, size_t len);

static uint32_t crc_bits(uint32_t crc, const uint8_t *b, size_t n)
{
	int k;

	crc = ~crc;
	while (n--) {
		crc ^= *b++;
		for (k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
	}
	return ~crc;
}

int main(void)
{
	static uint8_t mem[1024];
	static const uint32_t start[3] = { 0xFFFFFFFFu, 0u, 0x1234ABCDu };
	uint32_t x = 2463534242u;
	size_t len, al, i;
	long cases = 0, bad = 0;

	for (i = 0; i < sizeof mem; i++) {
		x ^= x << 13; x ^= x >> 17; x ^= x << 5;
		mem[i] = (uint8_t)(x >> 11);
	}
	for (al = 0; al < 16; al++)
		for (len = 0; len <= 600; len++)
			for (i = 0; i < 3; i++) {
				uint32_t want = crc_bits(start[i], mem + al, len);
				uint32_t b = crc_before(start[i], mem + al, len);
				uint32_t a = crc_after(start[i], mem + al, len);

				cases++;
				if (b != want || a != want) {
					if (bad++ < 8)
						printf("  length %zu at +%zu from %08x: bit by bit %08x, before %08x, after %08x\n",
						       len, al, (unsigned)start[i], (unsigned)want, (unsigned)b, (unsigned)a);
				}
			}
	/* the well-known check value of CRC-32: "123456789" */
	if (crc_after(0, (const uint8_t *)"123456789", 9) != 0xCBF43926u) {
		printf("  \"123456789\" is %08x, not cbf43926\n", (unsigned)crc_after(0, (const uint8_t *)"123456789", 9));
		bad++;
	}
#if defined(__aarch64__) && defined(__ARM_FEATURE_CRC32)
	printf("%ld sums, %ld wrong (instructions)\n", cases, bad);
#else
	printf("%ld sums, %ld wrong (table)\n", cases, bad);
#endif
	return bad ? 1 : 0;
}
