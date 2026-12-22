/* Whose state it is. A process state (procfile.h) is a program's memory: one
 * made up by somebody else would run what they put in it. So each is signed
 * with a key this card made for itself, HMAC-SHA256 over the whole file, and
 * one that is not signed with it is never loaded. Every other core's states
 * are data to the core and need none. */
#ifndef DIATOM_STATEKEY_H
#define DIATOM_STATEKEY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SK_KEY 32
#define SK_TAG 32

typedef struct {
	uint32_t h[8];
	uint64_t n;
	uint8_t  b[64];
} sk_sha256;

void sk_sha256_start(sk_sha256 *s);
void sk_sha256_add(sk_sha256 *s, const void *p, size_t n);
void sk_sha256_end(sk_sha256 *s, uint8_t out[32]);

typedef struct { sk_sha256 in, out; } sk_mac;

void sk_mac_start(sk_mac *m, const uint8_t key[SK_KEY]);
void sk_mac_add(sk_mac *m, const void *p, size_t n);
void sk_mac_end(sk_mac *m, uint8_t tag[SK_TAG]);
/* Compared in the same time whatever differs */
bool sk_same(const uint8_t a[SK_TAG], const uint8_t b[SK_TAG]);

/* The key in the file at `path`, made there, of the kernel's random bytes,
 * when it has none. False when it can be neither read nor made. */
bool sk_key(const char *path, uint8_t key[SK_KEY]);

#endif
