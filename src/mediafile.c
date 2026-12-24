/* SPDX-License-Identifier: GPL-3.0-only */
/* The Cover and Video page's files on the card: where the cover, Before's
 * and the video are, Use as Cover and Put Back, and a video's length. Apart
 * from src/mediafetch.c, which talks to the sources, so tools/media-check.c
 * can hold them to a card of small files with no network, no SDL. The
 * declarations are in src/mediafetch.h. */
#include "mediafetch.h"
#include "card2io.h"

#include <dirent.h>
#include <limits.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define MF_FILE_PATH 1600

bool mf_media_path(const char *roms, const char *folder, const char *stem,
                   const char *suffix, char *out, int n)
{
	int len = snprintf(out, (size_t)n, "%s/%s/.media/%s%s", roms, folder, stem, suffix);

	return len > 0 && len < n;
}

bool mf_before_path(const char *roms, const char *folder, const char *stem, char *out, int n)
{
	int len = snprintf(out, (size_t)n, "%s/%s/.media/.before/%s.png", roms, folder, stem);

	return len > 0 && len < n;
}

static bool copy_file(const char *from, const char *to)
{
	FILE *in = card2io_fopen(from, "rb"), *out;
	char buf[16384];
	size_t n;
	bool ok = true;

	if (!in) return false;
	if (!(out = card2io_fopen(to, "wb"))) { fclose(in); return false; }
	while ((n = fread(buf, 1, sizeof buf, in)) > 0)
		if (fwrite(buf, 1, n, out) != n) { ok = false; break; }
	if (ferror(in)) ok = false;
	fclose(in);
	/* Whole on the card before it has a cover's name */
	if (fflush(out) != 0 || fsync(fileno(out)) != 0) ok = false;
	if (fclose(out) != 0) ok = false;
	if (!ok) card2io_unlink(to);
	return ok;
}

/* .media and .media/.before, made where they are not */
static void media_dirs(const char *roms, const char *folder)
{
	char p[MF_FILE_PATH];

	if (snprintf(p, sizeof p, "%s/%s/.media", roms, folder) < (int)sizeof p) card2io_mkdir(p, 0777);
	if (snprintf(p, sizeof p, "%s/%s/.media/.before", roms, folder) < (int)sizeof p) card2io_mkdir(p, 0777);
}

/* A cover and its record change together: held by whoever renames one, the
 * page on the main thread and art_shrink on its own */
static pthread_mutex_t g_files = PTHREAD_MUTEX_INITIALIZER;

/* A file, 0 for none */
static long long size_of(const char *path)
{
	struct stat st;

	return card2io_stat(path, &st) == 0 && S_ISREG(st.st_mode) ? (long long)st.st_size : 0;
}

/* What was renamed into the folder `path` is in, on the card */
static void keep_folder_of(const char *path)
{
	char p[MF_FILE_PATH];
	char *slash;
	DIR *d;

	snprintf(p, sizeof p, "%s", path);
	if (!(slash = strrchr(p, '/'))) return;
	*slash = '\0';
	if (!(d = card2io_opendir(p))) return;
	(void)!fsync(dirfd(d));          /* a file system that syncs none is no failure */
	closedir(d);
}

/* A record that says a size, and not this one's */
static bool astray(const art_source *as, long long size)
{
	return as->src != AS_NONE && as->size > 0 && !artsrc_of(as, size);
}

static void settle(const char *roms, const char *folder, const char *stem)
{
	char dest[MF_FILE_PATH], before[MF_FILE_PATH];
	const art_source none = { .src = AS_NONE };
	art_source now, was, a, b;
	long long n, w;

	artsrc_get(folder, stem, &now);
	artsrc_get_before(folder, stem, &was);
	if (!mf_media_path(roms, folder, stem, ".png", dest, sizeof dest) ||
	    !mf_before_path(roms, folder, stem, before, sizeof before))
		return;
	n = size_of(dest);
	w = size_of(before);
	if (!astray(&now, n) && !astray(&was, w)) return;
	/* Each to the cover it is of, or to none. One that is not of its own file
	 * and is of the other's says more than no record there does. */
	a = astray(&was, w) && artsrc_of(&was, n) ? was : !astray(&now, n) ? now : none;
	b = astray(&now, n) && artsrc_of(&now, w) ? now : !astray(&was, w) ? was : none;
	artsrc_records(folder, stem, &a, &b);
}

void mf_file_settle(const char *roms, const char *folder, const char *stem)
{
	pthread_mutex_lock(&g_files);
	settle(roms, folder, stem);
	pthread_mutex_unlock(&g_files);
}

/* THE PICTURE IS COPIED IN BESIDE THE COVER, THEN RENAMED OVER IT, as a
 * fetch is (net.c's .part): the files it comes from are in RAM, another
 * filesystem, and a power cut during the copy leaves the cover there was.
 *
 * WHAT A POWER CUT LEAVES. The cover there was may be nowhere else, and it is
 * lost if what takes its place on the shelf is taken for one like it: the next
 * pick moves that to .before, over it. So the new picture's record is on the
 * card before the picture is, then the old cover is in .before, and only then
 * does the new one get its name. Between them the record is of a size that the
 * cover on the shelf has not, which makes that one the player's own. Where the
 * cover on the shelf goes for good, as one that can be had again, the record
 * has its size too, so it is not taken for the player's either. */
bool mf_file_use(const char *roms, const char *folder, const char *stem, const char *from,
                 const art_source *as, char *dest, int destn)
{
	char pick[MF_FILE_PATH], before[MF_FILE_PATH];
	art_source rec = { .src = AS_NONE }, now, was;
	long long there;
	bool moved;

	if (!from || !mf_media_path(roms, folder, stem, ".png", dest, destn) ||
	    !mf_media_path(roms, folder, stem, ".png.pick", pick, sizeof pick) ||
	    !mf_before_path(roms, folder, stem, before, sizeof before))
		return false;
	media_dirs(roms, folder);
	if (!copy_file(from, pick)) return false;
	pthread_mutex_lock(&g_files);
	settle(roms, folder, stem);
	artsrc_get(folder, stem, &now);
	artsrc_get_before(folder, stem, &was);
	there = size_of(dest);
	moved = there > 0;
	/* What can be had again does not push a cover out of .before that may be
	 * nowhere else: a screenshot, which is one of Screenshots, none at all;
	 * a source's, none with no record, the player's own. A record from before
	 * sizes were kept is taken at its word. */
	if (moved && mf_file_own_when(roms, folder, stem) >= 0)
		moved = !(as && as->src == AS_OWN) && !size_of(before);
	else if (moved && now.src != AS_NONE && now.src != AS_OWN)
		moved = was.src != AS_NONE || !size_of(before);
	if (as) {
		rec = *as;
		rec.size = size_of(pick);
		rec.small = moved ? 0 : there;
	}
	/* The records go as the files will: the shelf's to Before's */
	if (!artsrc_records(folder, stem, &rec, moved ? &now : &was)) goto no;
	if (moved) {
		if (card2io_rename(dest, before) != 0) goto no;
		keep_folder_of(before);
	}
	if (card2io_rename(pick, dest) != 0) {
		if (moved) card2io_rename(before, dest);
		goto no;
	}
	pthread_mutex_unlock(&g_files);
	return true;
no:
	artsrc_records(folder, stem, &now, &was);
	pthread_mutex_unlock(&g_files);
	card2io_unlink(pick);
	return false;
}

/* The folder and the name of the game whose cover is at `path`,
 * <roms>/<folder>/.media/<name>.png */
static bool cover_of(const char *path, char *folder, size_t fn, char *stem, size_t sn)
{
	const char *media = strstr(path, "/.media/"), *name, *from;
	size_t len;

	if (!media) return false;
	name = media + strlen("/.media/");
	len = strlen(name);
	if (strchr(name, '/') || len <= 4 || strcmp(name + len - 4, ".png") || len - 4 >= sn) return false;
	for (from = media; from > path && from[-1] != '/'; from--) ;
	if (from == media || (size_t)(media - from) >= fn) return false;
	snprintf(folder, fn, "%.*s", (int)(media - from), from);
	snprintf(stem, sn, "%.*s", (int)(len - 4), name);
	return true;
}

bool mf_file_shrunk(const char *path, const char *tmp, const struct stat *was)
{
	char folder[256], stem[512];
	art_source as, before;
	struct stat now, st;
	bool ok;
	FILE *f;

	if ((f = card2io_fopen(tmp, "rb"))) {
		(void)!fsync(fileno(f));
		fclose(f);
	}

	pthread_mutex_lock(&g_files);
	ok = card2io_stat(path, &now) == 0 && now.st_size == was->st_size && now.st_mtime == was->st_mtime &&
	     card2io_stat(tmp, &st) == 0;
	/* First the record, with both sizes: a power cut between the two leaves
	 * one that knows the file either way */
	if (ok && cover_of(path, folder, sizeof folder, stem, sizeof stem) &&
	    artsrc_get(folder, stem, &as) && as.size == (long long)now.st_size) {
		as.small = (long long)st.st_size;
		artsrc_get_before(folder, stem, &before);
		ok = artsrc_records(folder, stem, &as, &before);
	}
	ok = ok && card2io_rename(tmp, path) == 0;
	pthread_mutex_unlock(&g_files);
	return ok;
}

long mf_file_own_when(const char *roms, const char *folder, const char *stem)
{
	char dest[MF_FILE_PATH];
	art_source as;
	struct stat st;
	long when;

	if (!artsrc_get(folder, stem, &as) || as.src != AS_OWN || sscanf(as.by, "%ld", &when) != 1 ||
	    !mf_media_path(roms, folder, stem, ".png", dest, sizeof dest) || card2io_stat(dest, &st) != 0 ||
	    !artsrc_of(&as, (long long)st.st_size))
		return -1;
	return when;
}

bool mf_file_use_own(const char *roms, const char *folder, const char *stem, const char *from,
                     long when, char *dest, int destn)
{
	art_source as = { .src = AS_OWN, .kind = AK_SHOT };

	snprintf(as.by, sizeof as.by, "%ld", when);
	return mf_file_use(roms, folder, stem, from, &as, dest, destn);
}

void mf_file_record(const char *folder, const char *stem, const char *path, const art_source *as)
{
	art_source rec = *as;
	struct stat st;

	pthread_mutex_lock(&g_files);
	rec.size = card2io_stat(path, &st) == 0 ? (long long)st.st_size : 0;
	rec.small = 0;
	artsrc_set(folder, stem, &rec);
	pthread_mutex_unlock(&g_files);
}

bool mf_file_own_off(const char *roms, const char *folder, const char *stem)
{
	char dest[MF_FILE_PATH];
	bool ok;

	pthread_mutex_lock(&g_files);
	ok = mf_file_own_when(roms, folder, stem) >= 0 && mf_media_path(roms, folder, stem, ".png", dest, sizeof dest) &&
	     card2io_unlink(dest) == 0;
	if (ok) artsrc_set(folder, stem, NULL);
	pthread_mutex_unlock(&g_files);
	return ok;
}

static bool put_back(const char *roms, const char *folder, const char *stem)
{
	char dest[MF_FILE_PATH], before[MF_FILE_PATH], swap[MF_FILE_PATH];
	art_source now, was;
	struct stat st;

	settle(roms, folder, stem);
	artsrc_get(folder, stem, &now);
	artsrc_get_before(folder, stem, &was);
	if (!mf_media_path(roms, folder, stem, ".png", dest, sizeof dest) ||
	    !mf_before_path(roms, folder, stem, before, sizeof before) ||
	    !mf_media_path(roms, folder, stem, ".png.swap", swap, sizeof swap))
		return false;
	if (card2io_stat(before, &st) != 0) return false;
	if (card2io_stat(dest, &st) == 0) {
		if (card2io_rename(dest, swap) != 0) return false;
		if (card2io_rename(before, dest) != 0) { card2io_rename(swap, dest); return false; }
		card2io_rename(swap, before);
	} else if (card2io_rename(before, dest) != 0) {
		return false;
	}
	keep_folder_of(before);
	keep_folder_of(dest);
	/* After a power cut before this one, settle() puts them right */
	artsrc_records(folder, stem, &was, &now);
	return true;
}

bool mf_file_put_back(const char *roms, const char *folder, const char *stem)
{
	bool ok;

	pthread_mutex_lock(&g_files);
	ok = put_back(roms, folder, stem);
	pthread_mutex_unlock(&g_files);
	return ok;
}

/* ---- no way out ------------------------------------------------------------ */

bool mf_unreachable(const mf_state *st)
{
	int i, asked = 0;

	if (!st) return false;
	if (st->offline) return true;
	if (st->n > 0 || st->video_offer) return false;
	for (i = 0; i < AS_SOURCES; i++) {
		if (st->q[i] == MFQ_WAIT || st->q[i] == MFQ_ASKING) return false;
		if (st->q[i] == MFQ_OFF || st->q[i] == MFQ_NOT_HERE) continue;
		if (st->q[i] != MFQ_NO_ANSWER) return false;
		asked++;
	}
	return asked > 0;
}

/* ---- an MP4's length ------------------------------------------------------- */

static uint32_t be32(const unsigned char *p)
{
	return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

/* The most boxes walked at one level: a real file has a handful */
#define MF_MAX_BOXES 4096

/* The box of `type` among those from `at` to `end`: its body's offset and
 * length; false when there is none.
 *
 * THE FILE IS NOT TRUSTED. A video snap is whatever a server sent, so every
 * size it states is held to the room there is: a box past LONG_MAX, shorter
 * than its own header, or running past `end` (the parent's end, or the
 * file's) ends the walk, as does one that would not move it forward, and no
 * more than MF_MAX_BOXES are looked at. */
static bool find_box(FILE *f, long at, long end, const char *type, long *body, long *len)
{
	unsigned char h[16];
	int walked;

	for (walked = 0; walked < MF_MAX_BOXES && at >= 0 && end - at >= 8; walked++) {
		uint64_t size;
		long hl = 8, next;

		if (fseek(f, at, SEEK_SET) != 0 || fread(h, 1, 8, f) != 8) return false;
		size = be32(h);
		if (size == 1) {
			if (end - at < 16 || fread(h + 8, 1, 8, f) != 8) return false;
			size = (uint64_t)be32(h + 8) << 32 | be32(h + 12);
			hl = 16;
		} else if (size == 0) {
			size = (uint64_t)(end - at);       /* to the end of its parent */
		}
		if (size > (uint64_t)LONG_MAX || size < (uint64_t)hl) return false;
		if ((long)size > end - at) return false;
		next = at + (long)size;
		if (next <= at) return false;
		if (!memcmp(h + 4, type, 4)) {
			*body = at + hl;
			*len = (long)size - hl;
			return true;
		}
		at = next;
	}
	return false;
}

int mf_mp4_seconds(const char *path)
{
	FILE *f = path ? card2io_fopen(path, "rb") : NULL;
	unsigned char m[32];
	long end, moov, moov_len, mvhd, mvhd_len;
	uint64_t scale, dur, secs;
	size_t want, got;
	int out = -1;

	if (!f) return -1;
	if (fseek(f, 0, SEEK_END) != 0 || (end = ftell(f)) < 0) { fclose(f); return -1; }
	if (!find_box(f, 0, end, "moov", &moov, &moov_len) ||
	    !find_box(f, moov, moov + moov_len, "mvhd", &mvhd, &mvhd_len) ||
	    mvhd_len <= 0 || fseek(f, mvhd, SEEK_SET) != 0) {
		fclose(f);
		return -1;
	}
	/* The header's version says how much of it there must be: 20 bytes to
	 * the duration in version 0, 32 in version 1 */
	want = (unsigned long)mvhd_len < sizeof m ? (size_t)mvhd_len : sizeof m;
	got = fread(m, 1, want, f);
	fclose(f);
	if (got < 1) return -1;
	if (m[0] == 1) {
		if (mvhd_len < 32 || got < 32) return -1;
		scale = be32(m + 20);
		dur = (uint64_t)be32(m + 24) << 32 | be32(m + 28);
	} else {
		if (mvhd_len < 20 || got < 20) return -1;
		scale = be32(m + 12);
		dur = be32(m + 16);
	}
	if (!scale) return -1;
	secs = dur / scale + (dur % scale >= (scale + 1) / 2 ? 1 : 0);
	if (secs <= (uint64_t)INT_MAX) out = (int)secs;
	return out;
}
