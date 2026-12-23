/* A process state's file: a core whose game is another process (FreeJ2ME-
 * Plus's Java app) has no bytes to serialize, so its state is that process as
 * CRIU writes it, a folder of images, and the game's own records beside it.
 * One file for the launcher, as every state is, so its slots, Undo Load and
 * delete need not know.
 *
 * The header is statefile.h's with version 3 and no payload: the core's name
 * is where it always was, and a Diatom from before says it is no state. Then
 * the entries, each
 *
 *     kind       1   PF_IMAGE, PF_RECORD; PF_END, the last, has no more
 *     name       1 + n   its length and its bytes: a file's, never a path
 *     pieces         each up to 1 MB: a u32 of its size and a u32 of its
 *                    bytes here, an LZ4 block when that is fewer; a size of
 *                    0 ends the file
 *
 * then 32 bytes that sign all the rest with this card's key (statekey.h), and
 * the save mark's 24 bytes last (statefile.h). In pieces, since the images
 * are about 100 MB and a handheld has 1 GB: 2 MB is what it holds at once.
 * Little-endian. Plain C, no core and no CRIU: test/procfile_test.c. */
#ifndef DIATOM_PROCFILE_H
#define DIATOM_PROCFILE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "statefile.h"
#include "statekey.h"

#define PF_VERSION 3u
#define PF_IMAGE   'I'
#define PF_RECORD  'R'
#define PF_END     'E'

/* A name of a record in the work folder, beside the images: this and it. No
 * file of CRIU's, nor a log of its (procstate.c), may start so: it would be
 * put with the game's records */
#define PF_RECORD_PREFIX "record."

/* `work`'s files as one state at `path`, written as given and synced: the
 * caller puts it in its place. False, and nothing at `path`, when it could
 * not. *raw is the files' bytes. */
bool pf_write(const char *path, const char *work, const char *core_name,
              const char *core_version, const uint8_t mark[SF_SAVEMARK], const uint8_t key[SK_KEY],
              size_t *raw);

/* The state at `path` into `work`, a folder made empty for it. SF_OK, or why
 * not, with whatever was unpacked left in `work`, which is then not to be
 * used: SF_FOREIGN is known only at the file's end. */
sf_error pf_read(const char *path, const char *work, const uint8_t key[SK_KEY],
                 char core_name[64], char core_version[32]);

/* The folder made, with no file in it; and gone, with its files */
bool pf_folder_new(const char *dir);
void pf_folder_drop(const char *dir);

/* `dir`'s names on the card: a rename there outlasts a power cut from here */
bool pf_dir_sync(const char *dir);

/* One file to another's place, whole */
bool pf_copy(const char *from, const char *to, bool sync);

#endif
