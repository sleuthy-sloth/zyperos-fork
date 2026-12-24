/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_COREOPTS_H
#define ZYPEROS_COREOPTS_H

/* The core options a game is sent (src/platform.c, plat_coreopt): the
 * player's own rows in the library database ("coreopt.<tag>.<option>", an
 * empty tag for every system), and under them the defaults, given at run
 * time and never written to the library: the device's (its profile's
 * coreopts, src/device/profile.h), then every device's (here). So a row in
 * the library is only ever the player's, and it holds on whatever handheld
 * the card is in. No SDL. */

#include <stdbool.h>

#include "db.h"
#include "device/profile.h"   /* dev_default */

/* One option as it is sent: its system's tag ("" for every system) and
 * "option=value" */
typedef struct { char tag[8]; char kv[192]; } coreopt;

/* Adds `key` ("coreopt.<tag>.<option>") = `value` to `set` (`*n` of `max`)
 * unless it holds that tag's option already. False, and nothing added,
 * for a key with no tag, a tag of 8 characters or more, a pair too long for
 * `kv` (half a pair would still look meant), or a full set. */
bool coreopt_add(coreopt *set, int *n, int max, const char *key, const char *value);

/* The defaults under what `set` holds: the device's `dev` (ending in
 * { NULL, NULL }; NULL for none), then every device's, each only where
 * `set` has none of that option; then `set` sorted by key as the library's
 * own scan is, so the order sent is the order 1.0.5 sent. A default that
 * does not fit is dropped, and said on stderr. */
void coreopt_defaults(coreopt *set, int *n, int max, const dev_default *dev);

/* The `want`th option `tag`'s games are sent, from 0, into *out: every
 * system's first, then the tag's own, so a system's overrides one for
 * every system. 0 past the last. */
int coreopt_nth(const coreopt *set, int n, const char *tag, int want, const char **out);

/* Every device's defaults, ending in { NULL, NULL } */
const dev_default *coreopt_shared(void);

/* The default ZyperOS gives `tag`'s option `opt` (no "coreopt." and no
 * tag) on a handheld whose own are `dev`: the one coreopt_defaults puts
 * under the player's rows and coreopt_nth sends last - the tag's own over
 * every system's, the device's over every device's. NULL where ZyperOS
 * gives none, so the core's own default stands. */
const char *coreopt_default(const dev_default *dev, const char *tag, const char *opt);

/* Whether a pick of `value` is what the game gets with no row of the
 * player's: ZyperOS's default `zyperos` where there is one (from
 * coreopt_default), else the core's own `core`. Only such a pick is
 * dropped from the library (Core Settings, DESIGN.md 11.65); one that is
 * the core's default but not ZyperOS's is kept, or ZyperOS's comes back at
 * the next start. */
bool coreopt_at_default(const char *zyperos, const char *core, const char *value);

/* Core Settings' Reset Core Settings row (DESIGN.md 11.65): how many of the
 * `n` options `opts` (the running core's, no "coreopt." and no tag) have a
 * row of the player's for `tag` in `lib` - the row is live while one has.
 * 0 for an empty tag: the page never writes every system's rows. */
int coreopts_own(db *lib, const char *tag, const char *const *opts, int n);

/* ...and takes those rows out, so each option goes back to what the game
 * gets with no row: ZyperOS's default where it gives one, else the core's.
 * Every system's rows, another system's, and the rows of options not in
 * `opts` (the other core's on a shelf of two, Gambatte's under mGBA) stay.
 * How many went. */
int coreopts_reset(db *lib, const char *tag, const char *const *opts, int n);

/* ---- with no game running: a system's menu, and a start that failed --------
 *
 * The same Reset with no core to ask (DESIGN.md 11.65): a system's menu's
 * Reset Core Settings, and the question after a start that ended before its
 * first frame. Which of a system's picks are a core's comes from what that
 * core said it offers, the last time it ran: Core Settings' OPTIONS, kept in
 * `lib` as COREOPTS_KEYS_KEY<core>, one option a line. */

/* The longest option name a pick is kept for */
#define COREOPTS_KEY 96
/* The most picks a system's core is taken to have */
#define COREOPTS_PICKS 128
#define COREOPTS_KEYS_KEY "coreopts.keys."
/* The picks the player kept after the question: "coreopts.kept.<tag>.<core>" */
#define COREOPTS_KEPT_KEY "coreopts.kept."

/* `core`'s options, as it declared them (`n` names, no "coreopt." and no
 * tag), kept for when it does not run. False for no core, no names or a
 * library that would not take them. */
bool coreopts_keys_note(db *lib, const char *core, const char *const *opts, int n);

/* `tag`'s picks of the player's (its "coreopt.<tag>." rows) that are
 * `core`'s, on a shelf whose other cores with options are `others` (`nothers`
 * of them): every pick where there are no others; else the picks `core`
 * declared, where its options were seen (coreopts_keys_note); else the picks
 * no other core declared. Their option names into `out` (`max`), in the
 * library's order; how many. */
int coreopts_core_picks(db *lib, const char *tag, const char *core, const char *const *others,
                        int nothers, char (*out)[COREOPTS_KEY], int max);

/* After a start of `core` on `tag` that ended before its first frame, with
 * these `n` picks (coreopts_core_picks): whether to ask to put them back.
 * Not with none, and not again for the very picks, values and all, the
 * player kept after the question last time (coreopts_start_kept). */
bool coreopts_start_asks(db *lib, const char *tag, const char *core, char (*picks)[COREOPTS_KEY], int n);
/* The player kept them (Cancel): the question waits for picks that differ */
void coreopts_start_kept(db *lib, const char *tag, const char *core, char (*picks)[COREOPTS_KEY], int n);

/* Once on a card (COREOPTS_MIGRATED_KEY says it was): the rows 1.0.5 seeded
 * and nobody changed - each "coreopt." row whose value is every device's
 * default or the Pixel 2's for its key - taken out of the library, so a
 * card moved to another handheld does not carry the Pixel 2's tuning. A
 * row the player changed stays. True on the start that did it. */
#define COREOPTS_MIGRATED_KEY "coreopts.runtime_106"
bool coreopts_migrate(db *lib);

/* The PSP's "God of War at 30 fps" row of 1.1.3's test builds, now one of
 * Frame Rate's: a player's Off there is Up to 60, unless Frame Rate has a
 * value already, and the old row goes. True when there was one. */
bool coreopts_gow_to_rate(db *lib);

#endif
