#ifndef WIPE_H
#define WIPE_H

#include <stddef.h>
#include <string.h>

/* Clears a secret nothing reads again. A plain memset there is a dead store,
 * and the compiler drops it at -O2: the call goes through a volatile pointer,
 * which it cannot see through (tools/wipe-check.c). */
static inline void wipe(void *p, size_t n)
{
	static void *(*const volatile set)(void *, int, size_t) = memset;

	set(p, 0, n);
}

#endif
