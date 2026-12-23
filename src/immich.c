/* SPDX-License-Identifier: GPL-3.0-only */
/* Immich's requests and replies. See src/immich.h. */
#include "immich.h"

#include "rajson.h"
#include "shotname.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

/* ---- the address -------------------------------------------------------- */

/* Four numbers of 0 to 255 as they are always written, no zero before one, and
 * nothing else; the first two kept */
static bool ipv4(const char *h, int *a, int *b)
{
	int v[4];

	for (int i = 0; i < 4; i++) {
		const size_t l = strspn(h, "0123456789");

		if (!l || l > 3 || (l > 1 && *h == '0')) return false;
		v[i] = atoi(h);
		h += l;
		if (v[i] > 255 || *h != (i < 3 ? '.' : '\0')) return false;
		if (i < 3) h++;
	}
	*a = v[0];
	*b = v[1];
	return true;
}

/* A host that ends in a number is an address to whoever connects to it, in
 * more ways than one: 134744072, 010.8.8.8 and 0x8.8.8.8 are all 8.8.8.8 */
static bool numeric(const char *h)
{
	size_t l = strlen(h), at;

	if (l && h[l - 1] == '.') l--;
	for (at = l; at && h[at - 1] != '.'; at--) ;
	h += at;
	l -= at;
	if (l >= 2 && h[0] == '0' && h[1] == 'x') return strspn(h + 2, "0123456789abcdef") >= l - 2;
	return l && strspn(h, "0123456789") >= l;
}

/* A host of a home network, which nobody outside it can reach and which no
 * certificate is given for: the private addresses, the ones two computers on
 * one cable give themselves, the ones a private network such as Tailscale
 * gives (100.64.0.0/10), a name with no dot, and the endings that are no
 * site's on the Internet */
static bool at_home(const char *h)
{
	static const char *const END[] = { ".local", ".lan", ".home", ".internal", ".localdomain", ".home.arpa" };
	const size_t l = strlen(h);
	int a, b;

	if (ipv4(h, &a, &b))
		return a == 10 || a == 127 || (a == 192 && b == 168) || (a == 172 && b >= 16 && b <= 31) || (a == 169 && b == 254) ||
		       (a == 100 && b >= 64 && b <= 127);
	for (size_t i = 0; i < sizeof END / sizeof *END; i++) {
		const size_t e = strlen(END[i]);

		if (l > e && !strcasecmp(h + l - e, END[i])) return true;
	}
	return !strchr(h, '.');
}

bool imm_url(const char *typed, char *out, size_t n)
{
	char host[IMM_URL_MAX], *colon, *end;
	const char *scheme = NULL, *p = typed;
	size_t l;
	long port = 0;
	int k, a, b;

	while (*p == ' ') p++;
	if (!strncasecmp(p, "https://", 8)) { scheme = "https"; p += 8; }
	else if (!strncasecmp(p, "http://", 7)) { scheme = "http"; p += 7; }
	l = strcspn(p, "/?# ");
	/* Two words are no address */
	if (p[l] == ' ' && p[l + strspn(p + l, " ")]) return false;
	if (!l || l >= sizeof host) return false;
	memcpy(host, p, l);
	host[l] = '\0';
	for (char *c = host; *c; c++) {
		*c = (char)tolower((unsigned char)*c);
		if (!isalnum((unsigned char)*c) && *c != '.' && *c != '-' && *c != '_' && *c != ':') return false;
	}
	if ((colon = strchr(host, ':'))) {
		*colon = '\0';
		if (!isdigit((unsigned char)colon[1])) return false;
		port = strtol(colon + 1, &end, 10);
		if (*end || port < 1 || port > 65535) return false;
	}
	if (!host[0] || host[0] == '.' || host[0] == '-' || strstr(host, "..")) return false;
	/* One way to write an address, so what is judged here is what is asked */
	if (numeric(host) && !ipv4(host, &a, &b)) return false;
	/* Anywhere but home the password and the key would cross the Internet for
	 * all to read: https there, whatever was typed */
	if (!at_home(host)) {
		scheme = "https";
	} else if (!scheme) {
		if (!port) port = IMM_PORT;
		scheme = port == IMM_PORT ? "http" : "https";
	}
	if (port) k = snprintf(out, n, "%s://%s:%ld", scheme, host, port);
	else k = snprintf(out, n, "%s://%s", scheme, host);
	return k > 0 && (size_t)k < n && k < IMM_URL_MAX;
}

void imm_url_short(const char *url, char *out, size_t n)
{
	const char *p = strstr(url, "://");
	char tail[16];
	size_t l, t;

	snprintf(out, n, "%s", p ? p + 3 : url);
	snprintf(tail, sizeof tail, ":%d", IMM_PORT);
	l = strlen(out);
	t = strlen(tail);
	if (l > t && !strcmp(out + l - t, tail)) out[l - t] = '\0';
}

bool imm_url_plain(const char *url)
{
	return !strncmp(url, "http://", 7);
}

/* ---- ids and versions --------------------------------------------------- */

bool imm_uuid(const char *s)
{
	int i;

	for (i = 0; i < 36; i++) {
		if (i == 8 || i == 13 || i == 18 || i == 23) {
			if (s[i] != '-') return false;
		} else if (!isxdigit((unsigned char)s[i])) {
			return false;
		}
	}
	return s[36] == '\0';
}

static int hexv(char c)
{
	return c >= '0' && c <= '9' ? c - '0' : (c | 32) - 'a' + 10;
}

bool imm_id_pack(const char *s, uint8_t out[16])
{
	int k = 0;

	if (!imm_uuid(s)) return false;
	for (; *s; s++) {
		if (*s == '-') continue;
		out[k++] = (uint8_t)(hexv(s[0]) << 4 | hexv(s[1]));
		s++;
	}
	return true;
}

void imm_id_text(const uint8_t id[16], char out[IMM_ID_MAX])
{
	static const char HEX[] = "0123456789abcdef";
	int at = 0;

	for (int i = 0; i < 16; i++) {
		if (i == 4 || i == 6 || i == 8 || i == 10) out[at++] = '-';
		out[at++] = HEX[id[i] >> 4];
		out[at++] = HEX[id[i] & 15];
	}
	out[at] = '\0';
}

bool imm_ping_read(const char *b, long len)
{
	char res[8];
	jsv v;

	return len > 0 && js_member(js_root(b, (size_t)len), "res", &v) && js_str(v, res, sizeof res) && !strcmp(res, "pong");
}

bool imm_version_read(const char *b, long len, imm_version *v)
{
	jsv r = js_root(b, len > 0 ? (size_t)len : 0), a, i, p;
	long n[3];

	if (!js_member(r, "major", &a) || !js_member(r, "minor", &i) || !js_member(r, "patch", &p)) return false;
	n[0] = js_int(a);
	n[1] = js_int(i);
	n[2] = js_int(p);
	for (int k = 0; k < 3; k++)
		if (n[k] < 0 || n[k] > 9999) return false;
	*v = (imm_version){ (int)n[0], (int)n[1], (int)n[2] };
	return true;
}

bool imm_version_ok(const imm_version *v)
{
	return v->major >= 2;
}

static bool at_least(const imm_version *v, int major, int minor)
{
	return v->major > major || (v->major == major && v->minor >= minor);
}

void imm_version_text(const imm_version *v, char *out, size_t n)
{
	snprintf(out, n, "%d.%d.%d", v->major, v->minor, v->patch);
}

bool imm_version_parse(const char *s, imm_version *v)
{
	return sscanf(s, "%d.%d.%d", &v->major, &v->minor, &v->patch) == 3;
}

/* ---- words into a buffer ------------------------------------------------ */

/* What is written goes in whole or `bad` says that it did not fit */
typedef struct { char *p; size_t n, at; bool bad; } put;

static put put_begin(char *out, size_t n)
{
	if (n) *out = '\0';
	return (put){ out, n, 0, n == 0 };
}

static void put_bytes(put *o, const char *s, size_t l)
{
	if (o->bad || o->at + l + 1 > o->n) { o->bad = true; return; }
	memcpy(o->p + o->at, s, l);
	o->at += l;
	o->p[o->at] = '\0';
}

static void put_s(put *o, const char *s) { put_bytes(o, s, strlen(s)); }

static void put_f(put *o, const char *fmt, ...)
{
	char b[160];
	va_list ap;
	int k;

	va_start(ap, fmt);
	k = vsnprintf(b, sizeof b, fmt, ap);
	va_end(ap);
	if (k < 0 || (size_t)k >= sizeof b) o->bad = true;
	else put_bytes(o, b, (size_t)k);
}

/* A JSON string */
static void put_js(put *o, const char *s)
{
	put_s(o, "\"");
	for (; *s; s++) {
		unsigned char c = (unsigned char)*s;

		if (c == '"' || c == '\\') put_bytes(o, (char[2]){ '\\', (char)c }, 2);
		else if (c < 0x20) put_f(o, "\\u%04x", c);
		else put_bytes(o, s, 1);
	}
	put_s(o, "\"");
}

/* Words inside XML */
static void put_xml(put *o, const char *s)
{
	for (; *s; s++) {
		if (*s == '&') put_s(o, "&amp;");
		else if (*s == '<') put_s(o, "&lt;");
		else if (*s == '>') put_s(o, "&gt;");
		else if (*s == '"') put_s(o, "&quot;");
		else if ((unsigned char)*s < 0x20) put_s(o, " ");
		else put_bytes(o, s, 1);
	}
}

/* A string of a reply that is a UUID; "" for one that is not */
static bool id_of(jsv o, const char *name, char *out, size_t n)
{
	jsv v;

	if (n < IMM_ID_MAX || !js_member(o, name, &v) || !js_str(v, out, n) || !imm_uuid(out)) {
		if (n) *out = '\0';
		return false;
	}
	return true;
}

/* Cut to `n` bytes at a letter's edge, never inside one */
static void utf8_cut(char *s, size_t n)
{
	size_t l = strlen(s);

	if (l < n) return;
	l = n - 1;
	while (l && ((unsigned char)s[l] & 0xc0) == 0x80) l--;
	s[l] = '\0';
}

/* ---- the sign-in -------------------------------------------------------- */

const char *const imm_rights[IMM_RIGHTS] = {
	"asset.read", "asset.view", "asset.upload", "album.read", "album.create", "albumAsset.create", "apiKey.delete",
};

bool imm_login_body(const char *email, const char *password, char *out, size_t n)
{
	put o = put_begin(out, n);

	put_s(&o, "{\"email\":");
	put_js(&o, email);
	put_s(&o, ",\"password\":");
	put_js(&o, password);
	put_s(&o, "}");
	return !o.bad;
}

bool imm_login_read(const char *b, long len, imm_login *out)
{
	jsv r = js_root(b, len > 0 ? (size_t)len : 0), v;
	size_t l;

	memset(out, 0, sizeof *out);
	if (!js_member(r, "accessToken", &v) || !js_str(v, out->token, sizeof out->token) || !id_of(r, "userId", out->user, sizeof out->user)) return false;
	/* One that filled its room may have been cut there */
	l = strlen(out->token);
	if (!l || l == sizeof out->token - 1) return false;
	for (const char *c = out->token; *c; c++)
		if ((unsigned char)*c <= 0x20 || (unsigned char)*c >= 0x7f) return false;
	if (!js_member(r, "name", &v) || !js_str(v, out->name, sizeof out->name) || !out->name[0])
		if (!js_member(r, "userEmail", &v) || !js_str(v, out->name, sizeof out->name)) out->name[0] = '\0';
	return true;
}

bool imm_key_body(const char *name, char *out, size_t n)
{
	put o = put_begin(out, n);

	put_s(&o, "{\"name\":");
	put_js(&o, name);
	put_s(&o, ",\"permissions\":[");
	for (int i = 0; i < IMM_RIGHTS; i++) {
		if (i) put_s(&o, ",");
		put_js(&o, imm_rights[i]);
	}
	put_s(&o, "]}");
	return !o.bad;
}

bool imm_key_read(const char *b, long len, char *id, size_t idn, char *key, size_t keyn)
{
	jsv r = js_root(b, len > 0 ? (size_t)len : 0), k, v;
	size_t l;

	if (!js_member(r, "secret", &v) || !js_str(v, key, keyn)) return false;
	l = strlen(key);
	if (!l || l == keyn - 1) { *key = '\0'; return false; }
	for (const char *c = key; *c; c++)
		if ((unsigned char)*c <= 0x20 || (unsigned char)*c >= 0x7f) { *key = '\0'; return false; }
	/* In `apiKey`, at every version; since 4.0.0 beside the secret too */
	return js_member(r, "apiKey", &k) && id_of(k, "id", id, idn);
}

int imm_keys_read(const char *b, long len, const char *name, char (*id)[IMM_ID_MAX], int max)
{
	jsv r = js_root(b, len > 0 ? (size_t)len : 0), it = { 0 }, e, v;
	int n = 0;

	if (r.b >= r.e || *r.b != '[') return -1;
	while (n < max && js_next(r, &it, &e)) {
		char s[160];

		if (js_member(e, "name", &v) && js_str(v, s, sizeof s) && !strcmp(s, name) && id_of(e, "id", id[n], IMM_ID_MAX)) n++;
	}
	return n;
}

long imm_stats_read(const char *b, long len)
{
	jsv v;
	long n;

	if (len <= 0 || !js_member(js_root(b, (size_t)len), "total", &v)) return -1;
	n = js_int(v);
	return n < 0 ? 0 : n > 99999999 ? 99999999 : n;
}

/* ---- albums ------------------------------------------------------------- */

int imm_albums_read(const char *b, long len, imm_album *out, int max)
{
	jsv r = js_root(b, len > 0 ? (size_t)len : 0), it = { 0 }, e, v;
	int n = 0;

	if (r.b >= r.e || *r.b != '[') return -1;
	while (n < max && js_next(r, &it, &e)) {
		imm_album *a = &out[n];
		char name[IMM_NAME_MAX * 2];
		long c;

		memset(a, 0, sizeof *a);
		if (!id_of(e, "id", a->id, sizeof a->id) || !js_member(e, "albumName", &v) || !js_str(v, name, sizeof name)) continue;
		for (char *s = name; *s; s++)
			if ((unsigned char)*s < 0x20) *s = ' ';
		utf8_cut(name, sizeof a->name);
		snprintf(a->name, sizeof a->name, "%s", name[0] ? name : "Untitled");
		id_of(e, "albumThumbnailAssetId", a->cover, sizeof a->cover);
		c = js_member(e, "assetCount", &v) ? js_int(v) : 0;
		a->count = c < 0 ? 0 : c > 99999999 ? 99999999 : (int)c;
		n++;
	}
	return n;
}

bool imm_album_body(const char *name, char *out, size_t n)
{
	put o = put_begin(out, n);

	put_s(&o, "{\"albumName\":");
	put_js(&o, name);
	put_s(&o, "}");
	return !o.bad;
}

bool imm_album_read(const char *b, long len, char *id, size_t n)
{
	return len > 0 && id_of(js_root(b, (size_t)len), "id", id, n);
}

bool imm_ids_body(const char (*id)[IMM_ID_MAX], int n, char *out, size_t cap)
{
	put o = put_begin(out, cap);

	put_s(&o, "{\"ids\":[");
	for (int i = 0; i < n; i++) {
		if (i) put_s(&o, ",");
		put_js(&o, id[i]);
	}
	put_s(&o, "]}");
	return !o.bad;
}

/* ---- photos ------------------------------------------------------------- */

bool imm_search_body(const imm_version *v, imm_list list, const char *album, bool oldest, int size,
                     const char *at, char *out, size_t n)
{
	put o = put_begin(out, n);
	const char *dir = oldest ? "asc" : "desc";

	if (list == IMM_L_ALBUM && !imm_uuid(album)) return false;
	if (at_least(v, 3, 2)) {
		put_s(&o, "{\"filter\":{");
		if (list == IMM_L_ALBUM) {
			put_s(&o, "\"albumIds\":{\"any\":[");
			put_js(&o, album);
			put_s(&o, "]}");
		} else {
			put_s(&o, "\"visibility\":{\"eq\":\"timeline\"}");
			if (list == IMM_L_FAV) put_s(&o, ",\"isFavorite\":{\"eq\":true}");
		}
		put_f(&o, "},\"orderBy\":{\"field\":\"localDateTime\",\"direction\":\"%s\"},\"size\":%d", dir, size);
		if (at && *at) {
			put_s(&o, ",\"cursor\":");
			put_js(&o, at);
		}
	} else {
		long page = at && *at ? strtol(at, NULL, 10) : 1;

		if (page < 1) return false;
		put_f(&o, "{\"page\":%ld,\"size\":%d,\"order\":\"%s\"", page, size, dir);
		if (list == IMM_L_ALBUM) {
			put_s(&o, ",\"albumIds\":[");
			put_js(&o, album);
			put_s(&o, "]");
		} else {
			put_s(&o, ",\"visibility\":\"timeline\"");
			if (list == IMM_L_FAV) put_s(&o, ",\"isFavorite\":true");
		}
	}
	put_s(&o, "}");
	return !o.bad;
}

/* "2026-11-18T21:40:05.000Z", its zone left aside: localDateTime is the
 * wall clock where the photo was taken, whatever the letter after it says */
static bool when_of(jsv o, const char *name, long *when)
{
	int y, mo, d, h, mi, s;
	char t[40];
	jsv v;

	return js_member(o, name, &v) && js_str(v, t, sizeof t) &&
	       sscanf(t, "%4d-%2d-%2dT%2d:%2d:%2d", &y, &mo, &d, &h, &mi, &s) == 6 && shot_secs_any(y, mo, d, h, mi, s, when);
}

/* Milliseconds: a number since 3.0.0, and before it "0:01:23.45600" */
static int32_t ms_of(jsv o)
{
	char t[32];
	double s = 0;
	int h = 0, m = 0;
	long n;
	jsv v;

	if (!js_member(o, "duration", &v)) return 0;
	if (js_str(v, t, sizeof t)) {
		if (sscanf(t, "%d:%d:%lf", &h, &m, &s) != 3 || h < 0 || h > 500 || m < 0 || m > 59 || !(s >= 0 && s < 61)) return 0;
		return (int32_t)(((h * 60L + m) * 60L) * 1000L + (long)(s * 1000));
	}
	n = js_int(v);
	return n < 0 ? 0 : n > 2000000000L ? 2000000000 : (int32_t)n;
}

int imm_search_read(const char *b, long len, imm_photo *out, int max, char *next, size_t nn)
{
	jsv r = js_root(b, len > 0 ? (size_t)len : 0), a, items, it = { 0 }, e, v;
	int n = 0;

	*next = '\0';
	if (!js_member(r, "assets", &a) || !js_member(a, "items", &items) || items.b >= items.e || *items.b != '[') return -1;
	while (n < max && js_next(items, &it, &e)) {
		imm_photo *p = &out[n];
		char id[IMM_ID_MAX], kind[16] = "", s[512], *dot;
		long when;

		memset(p, 0, sizeof *p);
		if (!id_of(e, "id", id, sizeof id) || !imm_id_pack(id, p->id)) continue;
		if (!js_member(e, "type", &v) || !js_str(v, kind, sizeof kind)) continue;
		if (!strcmp(kind, "VIDEO")) p->flags |= IMM_VIDEO;
		else if (strcmp(kind, "IMAGE")) continue;
		if (js_member(e, "isTrashed", &v) && js_is_true(v)) continue;
		if (js_member(e, "visibility", &v) && js_str(v, s, sizeof s) && (!strcmp(s, "hidden") || !strcmp(s, "locked"))) continue;
		if (!when_of(e, "localDateTime", &when) && !when_of(e, "fileCreatedAt", &when)) when = 0;
		p->when = when;
		if (js_member(e, "isFavorite", &v) && js_is_true(v)) p->flags |= IMM_FAV;
		if (p->flags & IMM_VIDEO) p->ms = ms_of(e);
		if (!js_member(e, "thumbhash", &v) || !js_str(v, s, sizeof s) || !imm_hash_color(s, p->rgb)) memset(p->rgb, 128, 3);
		if (js_member(e, "originalFileName", &v) && js_str(v, s, sizeof s)) {
			if ((dot = strrchr(s, '.')) && dot != s) *dot = '\0';
			for (char *c = s; *c; c++)
				if ((unsigned char)*c < 0x20) *c = ' ';
			utf8_cut(s, sizeof p->name);
			memcpy(p->name, s, strlen(s) + 1);
		}
		n++;
	}
	/* Where to go on from: words of the server's, handed back to it as they
	 * came. One too long for its room is no way on. */
	if (js_member(a, "nextCursor", &v) && js_str(v, next, nn) && *next) {
		if (strlen(next) == nn - 1) *next = '\0';
	} else if (!js_member(a, "nextPage", &v) || !js_str(v, next, nn) || strlen(next) > 9 || strspn(next, "0123456789") != strlen(next)) {
		*next = '\0';
	}
	return n;
}

bool imm_hash_color(const char *hash, uint8_t rgb[3])
{
	static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	unsigned h = 0;
	float l, p, q, c[3];

	/* The hash's first three bytes, four letters, hold the mean of its
	 * lightness and of its two color axes, six bits each, the low ones
	 * first (thumbhash's own format) */
	for (int i = 0; i < 4; i++) {
		const char *at = hash[i] ? strchr(B64, hash[i]) : NULL;

		if (!at) return false;
		h = h << 6 | (unsigned)(at - B64);
	}
	h = (h >> 16 & 255) | (h & 0xff00) | (h & 255) << 16;
	l = (float)(h & 63) / 63;
	p = (float)(h >> 6 & 63) / 31.5f - 1;
	q = (float)(h >> 12 & 63) / 31.5f - 1;
	c[2] = l - 2.0f / 3 * p;
	c[0] = (3 * l - c[2] + q) / 2;
	c[1] = c[0] - q;
	for (int i = 0; i < 3; i++) rgb[i] = (uint8_t)(255 * (c[i] < 0 ? 0 : c[i] > 1 ? 1 : c[i]) + .5f);
	return true;
}

/* ---- the backup --------------------------------------------------------- */

bool imm_check_body(const char (*sha)[41], int n, char *out, size_t cap)
{
	put o = put_begin(out, cap);

	put_s(&o, "{\"assets\":[");
	for (int i = 0; i < n; i++) put_f(&o, "%s{\"id\":\"%d\",\"checksum\":\"%s\"}", i ? "," : "", i, sha[i]);
	put_s(&o, "]}");
	return !o.bad;
}

bool imm_check_read(const char *b, long len, int n, char (*id)[IMM_ID_MAX])
{
	jsv r = js_root(b, len > 0 ? (size_t)len : 0), res, it = { 0 }, e, v;

	for (int i = 0; i < n; i++) id[i][0] = '\0';
	if (!js_member(r, "results", &res) || res.b >= res.e || *res.b != '[') return false;
	while (js_next(res, &it, &e)) {
		char who[8], what[16], *end;
		long i;

		if (!js_member(e, "id", &v) || !js_str(v, who, sizeof who) || !js_member(e, "action", &v) || !js_str(v, what, sizeof what)) continue;
		i = strtol(who, &end, 10);
		if (end == who || *end || i < 0 || i >= n) continue;
		if (!strcmp(what, "reject")) id_of(e, "assetId", id[i], IMM_ID_MAX);
	}
	return true;
}

bool imm_upload_read(const char *b, long len, char *id, size_t n)
{
	return len > 0 && id_of(js_root(b, (size_t)len), "id", id, n);
}

bool imm_sidecar(const char *about, long when, int off_min, char *out, size_t n)
{
	int y, mo, d, h, mi, s, off = off_min < 0 ? -off_min : off_min;
	put o = put_begin(out, n);

	shot_parts(when, &y, &mo, &d, &h, &mi, &s);
	put_s(&o, "<?xpacket begin=\"\" id=\"W5M0MpCehiHzreSzNTczkc9d\"?>\n"
	          "<x:xmpmeta xmlns:x=\"adobe:ns:meta/\">\n"
	          " <rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\">\n"
	          "  <rdf:Description rdf:about=\"\"\n"
	          "    xmlns:dc=\"http://purl.org/dc/elements/1.1/\"\n"
	          "    xmlns:exif=\"http://ns.adobe.com/exif/1.0/\"\n");
	put_f(&o, "    exif:DateTimeOriginal=\"%04d-%02d-%02dT%02d:%02d:%02d%c%02d:%02d\">\n", y, mo, d, h, mi, s,
	      off_min < 0 ? '-' : '+', off / 60, off % 60);
	put_s(&o, "   <dc:description><rdf:Alt><rdf:li xml:lang=\"x-default\">");
	put_xml(&o, about);
	put_s(&o, "</rdf:li></rdf:Alt></dc:description>\n"
	          "  </rdf:Description>\n"
	          " </rdf:RDF>\n"
	          "</x:xmpmeta>\n"
	          "<?xpacket end=\"w\"?>\n");
	return !o.bad;
}

void imm_utc(long long unix_s, char *out, size_t n)
{
	time_t t = (time_t)unix_s;
	struct tm tm;

	gmtime_r(&t, &tm);
	strftime(out, n, "%Y-%m-%dT%H:%M:%S.000Z", &tm);
}
