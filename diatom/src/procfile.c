/* See procfile.h. */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "lz4.h"
#include "procfile.h"

#define PIECE (1u << 20)

static void put32(uint8_t *p, uint32_t v)
{
	int i;

	for (i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i));
}

static uint32_t get32(const uint8_t *p)
{
	return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* A file of the folder's own: neither "." nor "..", nor another folder */
static bool plain(const char *dir, const char *name, char *path, size_t n)
{
	struct stat st;

	return (size_t)snprintf(path, n, "%s/%s", dir, name) < n && !lstat(path, &st) &&
	       S_ISREG(st.st_mode);
}

static void empty_folder(const char *dir)
{
	char path[2048];
	struct dirent *e;
	DIR *d = opendir(dir);

	if (!d) return;
	while ((e = readdir(d)))
		if (plain(dir, e->d_name, path, sizeof path)) unlink(path);
	closedir(d);
}

bool pf_folder_new(const char *dir)
{
	struct stat st;

	empty_folder(dir);
	return (mkdir(dir, 0755) == 0 || errno == EEXIST) && !stat(dir, &st) && S_ISDIR(st.st_mode);
}

void pf_folder_drop(const char *dir)
{
	empty_folder(dir);
	rmdir(dir);
}

bool pf_dir_sync(const char *dir)
{
	int  fd = open(dir, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
	/* A filesystem with no sync of folders says EINVAL: nothing to wait for */
	bool ok = fd >= 0 && (fsync(fd) == 0 || errno == EINVAL);

	if (fd >= 0) close(fd);
	return ok;
}

bool pf_copy(const char *from, const char *to, bool sync)
{
	char    buf[32768];
	int     in = open(from, O_RDONLY | O_CLOEXEC), out;
	ssize_t n = -1;

	if (in < 0) return false;
	out = open(to, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
	if (out >= 0) {
		while ((n = read(in, buf, sizeof buf)) > 0)
			if (write(out, buf, (size_t)n) != n) { n = -1; break; }
		if (sync && n == 0 && fsync(out) != 0) n = -1;
		if (close(out) != 0) n = -1;
		if (n != 0) unlink(to);
	}
	close(in);
	return n == 0;
}

/* Bytes of the state, signed as they go by */
static bool put_bytes(FILE *f, sk_mac *m, const void *p, size_t n)
{
	sk_mac_add(m, p, n);
	return !n || fwrite(p, n, 1, f) == 1;
}

static bool get_bytes(FILE *f, sk_mac *m, void *p, size_t n)
{
	if (n && fread(p, n, 1, f) != 1) return false;
	sk_mac_add(m, p, n);
	return true;
}

/* One file's pieces; `raw` and `packed` are a piece's and its bound's */
static bool write_pieces(FILE *f, sk_mac *m, FILE *in, uint8_t *raw, uint8_t *packed, int bound, size_t *total)
{
	uint8_t h[8];
	size_t  n;

	while ((n = fread(raw, 1, PIECE, in)) > 0) {
		int k = LZ4_compress_default((const char *)raw, (char *)packed, (int)n, bound);
		bool small = k > 0 && (size_t)k < n;

		put32(h, (uint32_t)n);
		put32(h + 4, small ? (uint32_t)k : (uint32_t)n);
		if (!put_bytes(f, m, h, sizeof h) || !put_bytes(f, m, small ? packed : raw, small ? (size_t)k : n))
			return false;
		*total += n;
	}
	memset(h, 0, sizeof h);
	return !ferror(in) && put_bytes(f, m, h, sizeof h);
}

bool pf_write(const char *path, const char *work, const char *core_name,
              const char *core_version, const uint8_t mark[SF_SAVEMARK], const uint8_t key[SK_KEY],
              size_t *raw_n)
{
	int      bound = LZ4_compressBound((int)PIECE);
	uint8_t *raw = malloc(PIECE), *packed = malloc((size_t)bound), head[SF_HEADER], end = PF_END, tag[SK_TAG];
	sk_mac   m;
	FILE    *f = fopen(path, "wbe");
	DIR     *d = opendir(work);
	bool     ok = raw && packed && f && d;
	struct dirent *e;

	*raw_n = 0;
	sk_mac_start(&m, key);
	sf_header(head, core_name, core_version, 0);
	put32(head + 8, PF_VERSION);
	ok = ok && put_bytes(f, &m, head, sizeof head);
	while (ok && (e = readdir(d))) {
		char    from[2048];
		bool    rec = !strncmp(e->d_name, PF_RECORD_PREFIX, strlen(PF_RECORD_PREFIX));
		const char *name = e->d_name + (rec ? strlen(PF_RECORD_PREFIX) : 0);
		size_t  n = strlen(name);
		uint8_t h[2] = { rec ? PF_RECORD : PF_IMAGE, (uint8_t)n };
		FILE   *in;

		if (!plain(work, e->d_name, from, sizeof from)) continue;
		if (n == 0 || n > 255 || !(in = fopen(from, "rbe"))) { ok = false; break; }
		ok = put_bytes(f, &m, h, 2) && put_bytes(f, &m, name, n) &&
		     write_pieces(f, &m, in, raw, packed, bound, raw_n);
		fclose(in);
	}
	if (ok) {
		ok = put_bytes(f, &m, &end, 1);
		sk_mac_add(&m, mark, SF_SAVEMARK);
		sk_mac_end(&m, tag);
		ok = ok && fwrite(tag, sizeof tag, 1, f) == 1 && fwrite(mark, SF_SAVEMARK, 1, f) == 1 &&
		     fflush(f) == 0 && fsync(fileno(f)) == 0;
	}
	if (f && fclose(f) != 0) ok = false;
	if (d) closedir(d);
	free(raw);
	free(packed);
	if (!ok) unlink(path);
	return ok;
}

static sf_error read_pieces(FILE *f, sk_mac *m, FILE *out, uint8_t *raw, uint8_t *packed)
{
	uint8_t h[8];

	for (;;) {
		uint32_t n, k;

		if (!get_bytes(f, m, h, sizeof h)) return SF_TRUNCATED;
		n = get32(h);
		k = get32(h + 4);
		if (n == 0) return k ? SF_DAMAGED : SF_OK;
		if (n > PIECE || k == 0 || k > n) return SF_DAMAGED;
		if (!get_bytes(f, m, k < n ? packed : raw, k)) return SF_TRUNCATED;
		if (k < n && LZ4_decompress_safe((const char *)packed, (char *)raw, (int)k,
		                                 (int)PIECE) != (int)n)
			return SF_DAMAGED;
		if (fwrite(raw, n, 1, out) != 1) return SF_NO_MEMORY;
	}
}

sf_error pf_read(const char *path, const char *work, const uint8_t key[SK_KEY],
                 char core_name[64], char core_version[32])
{
	uint8_t *raw = malloc(PIECE), *packed = malloc(PIECE), h[SF_HEADER], mark[SF_SAVEMARK];
	uint8_t  tag[SK_TAG], want[SK_TAG];
	sk_mac   m;
	FILE    *f = fopen(path, "rbe");
	sf_error e = SF_OK;

	sk_mac_start(&m, key);
	if (!raw || !packed) e = SF_NO_MEMORY;
	else if (!f || !get_bytes(f, &m, h, sizeof h) || memcmp(h, "DIATOMST", 8) ||
	         get32(h + 8) != PF_VERSION)
		e = SF_NOT_STATE;
	if (e == SF_OK) {
		memcpy(core_name, h + 16, 64);
		core_name[63] = '\0';
		memcpy(core_version, h + 80, 32);
		core_version[31] = '\0';
	}
	while (e == SF_OK) {
		uint8_t kind, n;
		char  name[256], to[2048];
		FILE *out;

		if (!get_bytes(f, &m, &kind, 1)) { e = SF_TRUNCATED; break; }
		if (kind == PF_END) {
			if (fread(tag, sizeof tag, 1, f) != 1 || !get_bytes(f, &m, mark, sizeof mark)) {
				e = SF_TRUNCATED;
				break;
			}
			sk_mac_end(&m, want);
			if (!sk_same(tag, want)) e = SF_FOREIGN;
			break;
		}
		if (kind != PF_IMAGE && kind != PF_RECORD) { e = SF_DAMAGED; break; }
		if (!get_bytes(f, &m, &n, 1) || !get_bytes(f, &m, name, n)) { e = SF_TRUNCATED; break; }
		name[n] = '\0';
		/* A name stays in the folder, whoever wrote the file */
		if (n == 0 || strlen(name) != n || strchr(name, '/') || !strcmp(name, ".") ||
		    !strcmp(name, "..") ||
		    (kind == PF_IMAGE && !strncmp(name, PF_RECORD_PREFIX, strlen(PF_RECORD_PREFIX)))) {
			e = SF_DAMAGED;
			break;
		}
		if ((size_t)snprintf(to, sizeof to, "%s/%s%s", work,
		                     kind == PF_RECORD ? PF_RECORD_PREFIX : "", name) >= sizeof to ||
		    !(out = fopen(to, "wbe"))) { e = SF_NO_MEMORY; break; }
		e = read_pieces(f, &m, out, raw, packed);
		if (fclose(out) != 0 && e == SF_OK) e = SF_NO_MEMORY;
	}
	if (f) fclose(f);
	free(raw);
	free(packed);
	return e;
}
