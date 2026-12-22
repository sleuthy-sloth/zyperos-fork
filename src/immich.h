/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_IMMICH_H
#define ZYPEROS_IMMICH_H

/* Immich's HTTP API as Album speaks it (DESIGN.md 11.68, "Immich"): each
 * request's words built and each reply read, and nothing more. No socket, no
 * file and no SDL: src/immichd.c asks, and tools/immich-check.c holds this
 * (make check-immich).
 *
 * From Immich's own specification (open-api/immich-openapi-specs.json in
 * github.com/immich-app/immich), read at v4.0.1. A server is accepted from
 * 2.0.0: the first whose API its makers call stable, and every request here
 * is in it. Two differ between versions, by the server's own number:
 *
 *   the search     from 3.2.0 `filter`, `orderBy` and `cursor`; before it
 *                  `page`, `albumIds` and `isFavorite`, deprecated since
 *   the upload     before 3.0.0 `deviceAssetId` and `deviceId` must be there
 *
 * Whatever a server says is a stranger's: a reply is read by its length, an
 * id is a UUID or nothing, a number has bounds, and a name is words to draw
 * and never a path. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define IMM_PORT       2283
#define IMM_URL_MAX    256
#define IMM_KEY_MAX    128      /* a key is 43 letters today */
#define IMM_ID_MAX     37       /* a UUID and its NUL */
#define IMM_NAME_MAX   96
#define IMM_CURSOR_MAX 1024
/* An access token, which a sign-in uses for a few seconds */
#define IMM_TOKEN_MAX  512

/* ---- the address -------------------------------------------------------- */

/* What the player typed, as the server's root with no "/" at its end:
 * https:// where none was typed, but http:// for Immich's own port, and for
 * a bare address of a home network (192.168.1.20, a name with no dot, one
 * that ends in .local), which gets that port. A path is dropped (one copied
 * from a browser). False for what is no address. */
bool imm_url(const char *typed, char *out, size_t n);
/* The part to show: no scheme, and no port where it is Immich's own */
void imm_url_short(const char *url, char *out, size_t n);
/* A server with no lock on the way: http:// */
bool imm_url_plain(const char *url);

/* ---- ids and versions --------------------------------------------------- */

/* 8-4-4-4-12 hex digits and nothing after */
bool imm_uuid(const char *s);
/* As its sixteen bytes, and back in lowercase */
bool imm_id_pack(const char *s, uint8_t out[16]);
void imm_id_text(const uint8_t id[16], char out[IMM_ID_MAX]);

typedef struct { int major, minor, patch; } imm_version;
bool imm_ping_read(const char *b, long len);
bool imm_version_read(const char *b, long len, imm_version *v);
bool imm_version_ok(const imm_version *v);
void imm_version_text(const imm_version *v, char *out, size_t n);
bool imm_version_parse(const char *s, imm_version *v);

/* ---- the sign-in -------------------------------------------------------- */

/* The rights of the key a handheld makes, each used and nothing else:
 *   asset.read         the search: All Photos, Favorites, an album's
 *   asset.view         a picture's small and larger copies
 *   asset.upload       a screenshot sent, and asked for by its SHA-1
 *   album.read         the albums
 *   album.create       the album ZyperOS, made when it is not there
 *   albumAsset.create  a screenshot put into it
 *   apiKey.delete      Disconnect: the key takes itself away. No right to
 *                      list the others, whose ids it would need. */
#define IMM_RIGHTS 7
extern const char *const imm_rights[IMM_RIGHTS];

/* False when it does not fit: never half a request */
bool imm_login_body(const char *email, const char *password, char *out, size_t n);
typedef struct {
	char token[IMM_TOKEN_MAX];
	char user[IMM_ID_MAX];        /* the account's id */
	char name[IMM_NAME_MAX];      /* its name, or its email with none */
} imm_login;
bool imm_login_read(const char *b, long len, imm_login *out);
bool imm_key_body(const char *name, char *out, size_t n);
bool imm_key_read(const char *b, long len, char *id, size_t idn, char *key, size_t keyn);
/* The ids of the account's keys that have this name, `max` at most, asked
 * with a sign-in's own session: a key has no right to it. -1 for no reply. */
int  imm_keys_read(const char *b, long len, const char *name, char (*id)[IMM_ID_MAX], int max);
/* How many pictures and videos the account has; -1 for no reply of its */
long imm_stats_read(const char *b, long len);

/* ---- albums ------------------------------------------------------------- */

typedef struct {
	char id[IMM_ID_MAX];
	char name[IMM_NAME_MAX];
	char cover[IMM_ID_MAX];       /* the picture on it; "" for none */
	int  count;
} imm_album;
/* Each that has an id and a name, `max` at most, as the server orders them;
 * how many, -1 for no list of albums */
int  imm_albums_read(const char *b, long len, imm_album *out, int max);
bool imm_album_body(const char *name, char *out, size_t n);
/* The new album's id */
bool imm_album_read(const char *b, long len, char *id, size_t n);
bool imm_ids_body(const char (*id)[IMM_ID_MAX], int n, char *out, size_t cap);

/* ---- photos ------------------------------------------------------------- */

enum { IMM_VIDEO = 1, IMM_FAV = 2 };
/* One picture of a list, small: a list can be a hundred thousand long */
typedef struct {
	uint8_t id[16];
	int64_t when;                 /* its own wall clock, as src/shotname.h keeps one (before 2000: below 0) */
	int32_t ms;                   /* a video's length; 0 for a picture */
	uint8_t rgb[3];               /* its color, from the server's own hash of it */
	uint8_t flags;
	char    name[32];             /* its file's name with no extension, cut */
} imm_photo;

typedef enum { IMM_L_ALL, IMM_L_FAV, IMM_L_ALBUM } imm_list;
/* The search for a page of a list: `at` "" for the first, or what the page
 * before said is next */
bool imm_search_body(const imm_version *v, imm_list list, const char *album, bool oldest, int size,
                     const char *at, char *out, size_t n);
/* How many it read into `out`; -1 for no such reply. `next` is "" at the
 * list's end. A picture that is hidden, in the trash or no picture and no
 * video is left out. */
int  imm_search_read(const char *b, long len, imm_photo *out, int max, char *next, size_t nn);
/* The mean color of a picture, from its thumbhash (base64) */
bool imm_hash_color(const char *hash, uint8_t rgb[3]);

/* ---- the backup --------------------------------------------------------- */

/* Which of these SHA-1s the server has: the request, each named by its
 * place, and the ids of those it has ("" for the others) */
bool imm_check_body(const char (*sha)[41], int n, char *out, size_t cap);
bool imm_check_read(const char *b, long len, int n, char (*id)[IMM_ID_MAX]);
bool imm_upload_read(const char *b, long len, char *id, size_t n);
/* What goes beside a file: its words and its own time, as an XMP sidecar,
 * which the server reads with the picture. The key has no right to change a
 * picture, so they are said as it is sent or never. `off_min` is the zone's
 * minutes east of Greenwich. */
bool imm_sidecar(const char *about, long when, int off_min, char *out, size_t n);
/* A time in UTC as the API takes one */
void imm_utc(long long unix_s, char *out, size_t n);

#endif
