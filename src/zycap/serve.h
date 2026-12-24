/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYCAP_SERVE_H
#define ZYCAP_SERVE_H

/* The capture's door (CAP_SOCK, src/capshare.h): the readers, and the
 * programs that draw and say whether what they draw may be seen. */
#include "../capshare.h"

#define SERVE_PEERS 12

typedef struct {
	int      fd;
	uint32_t role;            /* 0: has not said yet */
	uint32_t fps, size;
	bool     clear;           /* a screen's word */
	bool     met;             /* had its welcome */
	bool     asked;           /* a reader to be answered */
	uint8_t  owed[8];         /* a screen's words not answered yet, in their order */
	int      owes;
	char     name[sizeof(((cap_hello *)0)->name) + 1];
} serve_peer;

typedef struct {
	int        door, ro;
	bool       show;          /* shown whatever the screens say: a tool's */
	serve_peer p[SERVE_PEERS];
	int        n;
	char       path[108];
} serve;

/* False where another capture has the door, or there can be none */
bool serve_open(serve *s, const char *path, int ro);
void serve_close(serve *s);

/* Waits `ms` at most and takes in who comes, goes and says something. True
 * where one of them is to be answered: call serve_answer once what it asked for
 * holds. */
bool serve_turn(serve *s, int ms);
void serve_answer(serve *s, uint32_t fps, uint32_t size);

int      serve_readers(const serve *s);
uint32_t serve_fps(const serve *s);       /* the most a reader asked for */
uint32_t serve_size(const serve *s);      /* CAP_HALF where all of them did */
bool     serve_hidden(const serve *s);

void serve_note(serve *s, uint32_t what, uint32_t fps, uint32_t size);

#endif
