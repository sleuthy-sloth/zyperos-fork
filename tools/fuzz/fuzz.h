/* SPDX-License-Identifier: GPL-3.0-only */
/* What the fuzz targets share (docs/building.md, "Fuzzing the parsers").
 *
 * A target is one LLVMFuzzerTestOneInput: any bytes in, and nothing may read
 * or write past a buffer, overflow, leak or break what the header of the file
 * it drives promises. Built with libFuzzer (make fuzz) it looks for new
 * inputs; built with replay.c (make check-fuzz) it runs the seeds, and fixed
 * changes to them, the same every time. */
#ifndef ZYPEROS_FUZZ_H
#define ZYPEROS_FUZZ_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

#define FUZZ_CHECK(cond)                                                      \
	do {                                                                      \
		if (!(cond)) {                                                        \
			fprintf(stderr, "FAIL: %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
			abort();                                                          \
		}                                                                     \
	} while (0)

/* The input in a block of exactly its own size, so the sanitizer sees a read
 * one past it; `nul` adds the terminator a function that takes a string is
 * promised. */
static inline char *fuzz_copy(const uint8_t *data, size_t size, int nul)
{
	char *p = malloc(size + (nul ? 1 : 0) + (size == 0 && !nul));

	if (!p) abort();
	if (size) memcpy(p, data, size);
	if (nul) p[size] = '\0';
	return p;
}

#endif
