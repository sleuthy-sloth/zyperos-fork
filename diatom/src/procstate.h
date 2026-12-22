/* States for a core whose game is a process of its own, saved and loaded
 * with CRIU: FreeJ2ME-Plus, whose game is a Java app on two pipes.
 *
 * A save is taken between two frames: the app lets go of the sound device
 * and its log (the core's retro_freej2me_let_go), CRIU writes the process to
 * a work folder and leaves it stopped, the game's records
 * are copied while it stands, and it goes on. What is slow, packing that
 * folder into the state (procfile.h), is any thread's. A load is the way
 * back: unpacked on any thread, and between two frames CRIU makes the
 * process again as a child of this one, on new pipes, the records are put
 * back as the state has them, and the core takes the new process up. The app
 * that ran is ended only then, so a load that fails leaves the game as it
 * was.
 *
 * The records go with the state because the game has them in memory too: an
 * older game over newer records would write the older ones back piece by
 * piece. The launcher's Undo Load, a state of the moment before, so holds
 * the records of that moment. */
#ifndef DIATOM_PROCSTATE_H
#define DIATOM_PROCSTATE_H

#include "diatom.h"
#include "statefile.h"
#include "statekey.h"

/* This core's games are saved here: it can let go of its process, and this
 * system has CRIU and a kernel for it */
bool ps_active(const diatom_core *c);

/* This card's key for its states (statekey.h), in the file the launcher's
 * DIATOM_STATE_KEY names, made there with the first */
bool ps_key(uint8_t key[SK_KEY]);

/* The work folder, one for every state, since one is saved or loaded at a
 * time: beside the key and not beside the states, which Sync shares, so what
 * was checked is what CRIU reads. False when there is no key's place. */
bool ps_work(char *out, size_t n);

/* The game as it stands into `work`. On the frame thread. */
bool ps_take(diatom_core *c, const char *work);

/* The game `work` holds, in the place of the one that runs. On the frame
 * thread. False leaves the one that runs. */
bool ps_put(diatom_core *c, const char *work);

#endif
