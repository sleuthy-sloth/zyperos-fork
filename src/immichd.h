/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_IMMICHD_H
#define ZYPEROS_IMMICHD_H

/* The player's Immich server (DESIGN.md 11.68, "Immich"): the account this
 * handheld is signed in to, and the backup of its screenshots and
 * recordings. src/immich.h builds the requests, src/net.h sends them,
 * src/immichup.h knows what of the card is there already, and
 * src/immichpics.h has the photos Album shows.
 *
 * Off until the player connects: with no account nothing here starts a
 * thread, opens a file or asks a network anything, and the tick is one
 * comparison.
 *
 * The key. The password is used for one sign-in and wiped; what stays is an
 * API key this handheld made for itself, with the rights src/immich.h names
 * and no others. It is in the handheld's own settings, a file only the
 * launcher reads, under a name that ends in ".key" and so is in no dump
 * (src/db.c); it goes to curl in the request's own file; no log says it; and
 * it is in none of Sync's groups (src/syncgroups.c), so each handheld signs
 * in for itself and can be cut off by itself.
 *
 * The backup runs as a game ends, as Album opens, as a network comes back,
 * and on Back Up Now; never while a game runs, and not on a battery under
 * IMMICHD_LOW with no charger. One run goes through what waits, the oldest
 * first, and ends: a server that does not answer is asked again at the next
 * of those, never by a timer. The work is a thread's; the calls below read
 * what it last knew, or leave it something to do, and return at once. */
#include "immich.h"
#include "net.h"

#include <stdbool.h>
#include <stddef.h>

#define IMMICHD_LOW   10
#define IMMICHD_ALBUM "ZyperOS"        /* the album in Immich */
#define IMMICHD_CHOSEN 200             /* the albums a player can choose */

/* The settings' names, in the handheld's own (db_dev) */
#define IMMICHD_KEY_PREFIX "immich."

typedef struct { const char *folder, *name; } immichd_system;
/* `wifi`: the name of the Wi-Fi it is on, "" for none or another way out */
#define IMMICHD_WIFI_MAX 33
typedef struct { bool network, charging; int battery; char wifi[IMMICHD_WIFI_MAX]; } immichd_facts;

/* The account, as the settings keep it: once they are open */
void immichd_load(void);
/* At the start: the handheld's name (its key's in Immich) and the card's
 * systems, whose names go beside a game's */
void immichd_init(const char *self, const immichd_system *sys, int n);
/* Every pass of a screen, `home` for the shelf's own, where no game runs.
 * True when what the row, the marks or the words say changed (a redraw). */
bool immichd_tick(const immichd_facts *f, bool home);
/* The Wi-Fi's name alone, from a page that waits for a job and draws no
 * shelf to tick from */
void immichd_wifi(const char *name);
void immichd_game_begin(void);
void immichd_game_end(void);
/* The launcher ends: whatever is on its way is let go, and the threads */
void immichd_quit(void);

/* ---- the account -------------------------------------------------------- */

bool immichd_on(void);
void immichd_name(char *out, size_t n);
void immichd_url(char *out, size_t n);
/* The key's name in Immich, for the player to find it there */
void immichd_key_name(char *out, size_t n);

/* What Album shows of the account */
typedef enum { IMMICHD_ALL, IMMICHD_SOME, IMMICHD_NONE } immichd_show;
immichd_show immichd_shows(void);
bool immichd_chosen(const char *album);
int  immichd_nchosen(void);
void immichd_set_shows(immichd_show s, const char (*album)[IMM_ID_MAX], int n);

/* ---- connecting --------------------------------------------------------- */

/* Immich looked for on this network (src/immichfind.h), once. The servers so
 * far; *looking until every address was asked. */
void immichd_find(void);
int  immichd_found(char (*url)[IMM_URL_MAX], int max, bool *looking);

/* One job at a time, the player waiting for it */
typedef enum {
	IMMICHD_J_NONE, IMMICHD_J_WORKING, IMMICHD_J_DONE,
	IMMICHD_J_NO_ANSWER,      /* nothing answered there */
	IMMICHD_J_BAD_LOCK,       /* its certificate is nobody's we know */
	IMMICHD_J_NOT_IMMICH,     /* something answered, and it is not Immich */
	IMMICHD_J_OLD,            /* a server older than 2.0.0 */
	IMMICHD_J_WRONG,          /* the email or the password */
	IMMICHD_J_REFUSED,        /* it would not make a key, or answered nonsense */
	IMMICHD_J_STOPPED
} immichd_job;
immichd_job immichd_job_now(void);
/* B: the job ends as soon as it can, and what it had made is taken back */
void immichd_job_stop(void);

/* Signs in: the server's version, the sign-in, the key, how many photos the
 * account has, its albums, and out again. `password` is copied for the job
 * and wiped here; the job wipes its copy as it is sent. Nothing is kept yet:
 * immichd_connect keeps it, and whatever way the player leaves otherwise,
 * immichd_forget takes it back.
 *
 * `wifi` is the network it is done on. An http:// server has no lock, so
 * whoever shares the network can read the key as it goes: such an account is
 * its home network's alone, and on any other nothing is asked of it, by
 * itself or not. Signed in again elsewhere, that is its home. An https://
 * one is asked from anywhere. */
void immichd_sign_in(const char *url, const char *email, char *password, const char *wifi);
void immichd_signed(char *name, size_t n, long *photos);
/* The server's version, for a page that says it is too old */
void immichd_server_version(char *out, size_t n);
/* The account's albums, as the sign-in or the last immichd_albums_ask read
 * them; -1 for not read yet */
int  immichd_albums(imm_album *out, int max);
void immichd_albums_ask(void);         /* a job */
/* How many of the card's screenshots and recordings the account signed in to
 * does not have, counted as the sign-in ended: what a backup would send at
 * once. -1 when it is the account that is connected already, whose backup
 * is on or off as the player left it. */
int  immichd_to_send(void);
/* Keeps it. `backup` is the player's own answer for an account that is new
 * here: with it the first files go at once, and without it nothing goes
 * till Back Up Screenshots is turned on. For the account that is connected
 * already it says nothing, and the setting stays. */
bool immichd_connect(immichd_show s, const char (*album)[IMM_ID_MAX], int n, bool backup);
/* The sign-in left, at any moment of it: under way, it ends, and takes what
 * it made back; done and not kept, its key is deleted. With neither, nothing:
 * the account's own key is never touched. A server that does not answer
 * then has the key still, and the log says so, by its name. */
void immichd_forget(void);
/* Disconnect: the key taken off the server, if it answers, then everything
 * of it off the handheld. A job: DONE, or NO_ANSWER when the server still
 * has the key. */
void immichd_disconnect(void);

/* ---- the backup --------------------------------------------------------- */

bool immichd_backup(void);
void immichd_set_backup(bool on);
typedef enum {
	IMMICHD_OFF,              /* no account, or Back Up Screenshots off */
	IMMICHD_DONE,             /* nothing waits */
	IMMICHD_BUSY,             /* `done` of `total` */
	IMMICHD_NO_NETWORK,       /* `total` wait for one */
	IMMICHD_AWAY,             /* `total` wait for the home network (immichd_sign_in) */
	IMMICHD_BATTERY,          /* `total` wait for more of it */
	IMMICHD_NO_SERVER,        /* `total` wait: it did not answer */
	IMMICHD_SIGN_IN,          /* the server does not know the key any more */
	IMMICHD_OTHER_CARD,       /* this card's list is another account's */
	IMMICHD_NOT_TAKEN,        /* `total` the server would not have */
	IMMICHD_CARD              /* the card would not have the list, or not give it */
} immichd_state;
immichd_state immichd_status(int *done, int *total);
/* A run asked for: Album opened, or a file of it went */
void immichd_look(void);
/* Back Up Now: the files a server would not have asked again too */
void immichd_now(void);
/* This card backed up to this account from now on: a new list */
void immichd_take_card(void);
/* A picture of the card, by its path, waits to be sent */
bool immichd_waits(const char *path);
/* Where it is known to be: in Immich too only when this account's list says
 * so. With no list looked at yet, or a card that is another account's,
 * nothing is known, and nothing is claimed. */
typedef enum { IMMICHD_AT_UNKNOWN, IMMICHD_AT_WAITS, IMMICHD_AT_THERE } immichd_at;
immichd_at immichd_where(const char *path);
/* Files move: how far, 0 to 100 */
bool immichd_moving(int *pct);

/* ---- for src/immichpics.c ----------------------------------------------- */

typedef struct {
	char url[IMM_URL_MAX], key[IMM_KEY_MAX];
	imm_version v;
	char user[IMM_ID_MAX];
	char wifi[IMMICHD_WIFI_MAX];  /* where it was signed in */
} immichd_account;
bool immichd_account_now(immichd_account *a);
/* A request with the account's key, its path after "/api" */
bool immichd_ask(const immichd_account *a, net_method method, const char *path, const char *json, long max,
                 bool (*stop)(void *), void *ctx, net_reply *out);
/* The server's version asked with no key, before the key is sent anywhere:
 * whether an Immich is there. Kept when it changed. */
bool immichd_there(immichd_account *a, bool (*stop)(void *), void *ctx);
/* It said 401: the key is no key any more */
void immichd_refused(void);
/* Not now: a game runs, or the launcher ends */
bool immichd_halted(void);
bool immichd_network(void);
/* A network, and not the one an account with no lock is kept to */
bool immichd_away(void);
/* That one's name */
void immichd_home(char *out, size_t n);
/* The folder of its pictures (src/immichcache.h) */
void immichd_cache_dir(char *out, size_t n);

/* A shot's made-up state (--immich KIND, src/immich_screen.h) */
void immichd_shot(const char *kind);

#endif
