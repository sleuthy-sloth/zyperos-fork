/* SPDX-License-Identifier: GPL-3.0-only */
/* See tags.h. */
#include "tags.h"

#include "../mp4index.h"   /* MI_MS_MAX: the longest the index keeps */

#include <dirent.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include <libavformat/avformat.h>

/* More than any album has; a folder past it is answered from these. */
#define TAGS_MAX_FILES 200

/* A tag, the container's first and then the audio stream's: Ogg keeps Vorbis
 * and Opus comments on the stream, as dec_tag in dec.c says. */
static void tag_of(AVFormatContext *f, int si, const char *key, char *out, size_t n)
{
	AVDictionaryEntry *e = av_dict_get(f->metadata, key, NULL, 0);

	if (!e && si >= 0) e = av_dict_get(f->streams[si]->metadata, key, NULL, 0);
	snprintf(out, n, "%s", e && e->value ? e->value : "");
}

static int audio_stream(const AVFormatContext *f)
{
	unsigned i;

	for (i = 0; i < f->nb_streams; i++)
		if (f->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_AUDIO) return (int)i;
	return -1;
}

int tags_folder_artist(const char *dir, char *out, size_t n)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	char album_artist[256] = "", artist[256] = "", v[256], path[2048];
	bool aa_split = false, ar_split = false;
	int read = 0;

	out[0] = '\0';
	if (!d) return -1;
	while ((e = readdir(d)) && read < TAGS_MAX_FILES) {
		AVFormatContext *f = NULL;
		int si;

		if (e->d_name[0] == '.') continue;
		if (snprintf(path, sizeof path, "%s/%s", dir, e->d_name) >= (int)sizeof path)
			continue;
		if (avformat_open_input(&f, path, NULL, NULL) < 0) continue;
		if ((si = audio_stream(f)) < 0) { avformat_close_input(&f); continue; }
		read++;

		tag_of(f, si, "album_artist", v, sizeof v);
		if (v[0]) {
			if (!album_artist[0]) snprintf(album_artist, sizeof album_artist, "%s", v);
			else if (strcmp(album_artist, v)) aa_split = true;
		}
		tag_of(f, si, "artist", v, sizeof v);
		if (!v[0] || (artist[0] && strcmp(artist, v))) ar_split = true;
		else if (!artist[0]) snprintf(artist, sizeof artist, "%s", v);
		avformat_close_input(&f);
	}
	closedir(d);

	if (album_artist[0] && !aa_split) snprintf(out, n, "%s", album_artist);
	else if (artist[0] && !ar_split) snprintf(out, n, "%s", artist);
	return read;
}

/* The words: ID3's USLT comes as "lyrics-<language>", MP4's atom as
 * "lyrics", Vorbis comments as LYRICS or UNSYNCEDLYRICS; a key is matched in
 * any case, and by its start for the first */
static const char *const LYRICS[] = { "lyrics", "unsyncedlyrics", NULL };

static const char *lyrics_of(AVFormatContext *f, int si)
{
	int i;

	for (i = 0; LYRICS[i]; i++) {
		AVDictionaryEntry *e = av_dict_get(f->metadata, LYRICS[i], NULL, AV_DICT_IGNORE_SUFFIX);

		if (!e) e = av_dict_get(f->streams[si]->metadata, LYRICS[i], NULL, AV_DICT_IGNORE_SUFFIX);
		if (e && e->value && e->value[0]) return e->value;
	}
	return NULL;
}

int tags_lyrics_to(const char *path, const char *file)
{
	AVFormatContext *f = NULL;
	const char *words;
	char tmp[2048];
	FILE *out;
	int si, r = -1;

	if (snprintf(tmp, sizeof tmp, "%s.new", file) >= (int)sizeof tmp) return -1;
	if (avformat_open_input(&f, path, NULL, NULL) < 0) return -1;
	if ((si = audio_stream(f)) < 0 || !(words = lyrics_of(f, si))) { avformat_close_input(&f); return si < 0 ? -1 : 0; }
	if ((out = fopen(tmp, "wb"))) {
		const size_t len = strlen(words);
		const bool whole = fwrite(words, 1, len, out) == len;

		if (fclose(out) == 0 && whole && rename(tmp, file) == 0) r = 1;
		else remove(tmp);
	}
	avformat_close_input(&f);
	return r;
}

int tags_of_song(const char *path, tags_song *out)
{
	AVFormatContext *f = NULL;
	int si;

	memset(out, 0, sizeof *out);
	if (avformat_open_input(&f, path, NULL, NULL) < 0) return -1;
	if ((si = audio_stream(f)) < 0) { avformat_close_input(&f); return 0; }
	tag_of(f, si, "title", out->title, sizeof out->title);
	tag_of(f, si, "artist", out->artist, sizeof out->artist);
	tag_of(f, si, "album_artist", out->album_artist, sizeof out->album_artist);
	tag_of(f, si, "album", out->album, sizeof out->album);
	tag_of(f, si, "genre", out->genre, sizeof out->genre);
	tag_of(f, si, "track", out->track, sizeof out->track);
	tag_of(f, si, "disc", out->disc, sizeof out->disc);
	tag_of(f, si, "date", out->date, sizeof out->date);
	if (!out->date[0]) tag_of(f, si, "year", out->date, sizeof out->date);
	out->lyrics = lyrics_of(f, si) != NULL;
	if (f->duration == AV_NOPTS_VALUE) avformat_find_stream_info(f, NULL);
	if (f->duration != AV_NOPTS_VALUE && f->duration > 0) {
		const int64_t ms = f->duration / (AV_TIME_BASE / 1000);

		/* A damaged header can say any length: one the index does not
		 * keep is not known, as a file that says none */
		if (ms <= MI_MS_MAX) out->ms = (int)ms;
	}
	avformat_close_input(&f);
	return 1;
}

double tags_folder_length(const char *dir)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	char path[2048];
	double total = 0;
	int read = 0;

	if (!d) return 0;
	while ((e = readdir(d)) && read < TAGS_MAX_FILES) {
		AVFormatContext *f = NULL;

		if (e->d_name[0] == '.') continue;
		if (snprintf(path, sizeof path, "%s/%s", dir, e->d_name) >= (int)sizeof path)
			continue;
		if (avformat_open_input(&f, path, NULL, NULL) < 0) continue;
		if (audio_stream(f) < 0) { avformat_close_input(&f); continue; }
		read++;
		if (f->duration == AV_NOPTS_VALUE) avformat_find_stream_info(f, NULL);
		if (f->duration != AV_NOPTS_VALUE && f->duration > 0) total += f->duration / (double)AV_TIME_BASE;
		avformat_close_input(&f);
	}
	closedir(d);
	return total;
}
