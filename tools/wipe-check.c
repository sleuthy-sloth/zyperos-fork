/* check-wipe: a secret a function clears with src/wipe.h before it returns is
 * gone from the stack it used. The function runs in a thread on a stack of this
 * check's own, which is then searched; built with -O2, where a plain memset in the
 * same place is dropped. A function that clears nothing goes first, so the
 * search is known to find a secret that stays. */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/wipe.h"

enum { SECRET = 32, STACK = 1024 * 1024 };

static unsigned char g_stack[STACK] __attribute__((aligned(16384)));
static volatile unsigned char g_sum;

/* The secret, never whole in memory but where fill() puts it */
static unsigned char secret_at(int i) { return (unsigned char)(0xa5 ^ (i * 37 + 11)); }

static __attribute__((noinline)) void fill(unsigned char *b)
{
	for (int i = 0; i < SECRET; i++) b[i] = secret_at(i);
}

static __attribute__((noinline)) void use(const unsigned char *b)
{
	for (int i = 0; i < SECRET; i++) g_sum ^= b[i];
}

static void leaves(void)
{
	unsigned char b[SECRET];

	fill(b);
	use(b);
}

static void clears(void)
{
	unsigned char b[SECRET];

	fill(b);
	use(b);
	wipe(b, sizeof b);
}

/* fn far down the stack, where neither the search nor the thread's end
 * writes over what it leaves */
static __attribute__((noinline)) void deep(void (*fn)(void))
{
	volatile unsigned char room[STACK / 4];

	room[0] = 0;
	fn();
	g_sum ^= room[0];
}

static int g_found;

static void *run(void *fn)
{
	deep(*(void (**)(void))fn);
	g_found = 0;
	for (size_t at = 0; at + SECRET <= sizeof g_stack && !g_found; at++) {
		int i = 0;

		while (i < SECRET && g_stack[at + (size_t)i] == secret_at(i)) i++;
		g_found = i == SECRET;
	}
	return NULL;
}

static int found_after(void (*fn)(void))
{
	pthread_attr_t a;
	pthread_t t;

	memset(g_stack, 0, sizeof g_stack);
	if (pthread_attr_init(&a) || pthread_attr_setstack(&a, g_stack, sizeof g_stack) ||
	    pthread_create(&t, &a, run, &fn) || pthread_join(t, NULL)) {
		printf("wipe-check: no thread on a stack of its own\n");
		exit(1);
	}
	pthread_attr_destroy(&a);
	return g_found;
}

int main(void)
{
	if (!found_after(leaves)) {
		printf("wipe-check: the search does not find a secret that was left: it proves nothing\n");
		return 1;
	}
	if (found_after(clears)) {
		printf("wipe-check: a secret cleared with wipe() is still on the stack\n");
		return 1;
	}
	printf("wipe-check: ok\n");
	return 0;
}
