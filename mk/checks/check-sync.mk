CHECKS += check-sync
#@ quiet
#@ handhelds
#| Sync's parts that need no handheld (`src/syncpair.c`, `src/syncrule.c`, `src/synclists.c`,
#| `src/syncgroups.c`, `src/syncfolders.c`, `src/syncconfl.c`): the six digits both handhelds show
#| when they pair (vectors from Python's hashlib, the same whichever asked, none for one device
#| twice or what is no ID); when Syncthing may run (never in a game, never without a network, a
#| phone's tethering one, under 5% off the charger and while Getting hot it waits: 4% waits, 5% and
#| 17% run); the ring, a sync cut short in warning until it finishes, and the row's words; Up to
#| Date once a check finds every paired device reached and matched, its time renewed at each check
#| with nothing moved, gone as a device goes, files move or the engine stops; a check that does not
#| reach every one says Synced ... ago, and names the one not seen longest ("Den PC: not seen")
#| only once it was away 6 min while the engine ran 6 min (`SYNCSTAT_AWAY_S`); a device's last
#| seen time on Devices; Favorites and Play Time
#| between two handhelds' own libraries (a favorite and its removal travel, the newer word wins,
#| a session added on the other and listed only by the one that played it, a second pass writes
#| nothing); the settings of the groups on (a shipped value never takes back a choice, a group
#| off takes nothing, nothing of one handheld's hardware in any file, the accounts only with
#| their group, the networks only the ones a handheld lacks); the folders other devices see (one
#| a system, the PSP's one, the states' without the library, the PSP's without the shader caches PPSSPP makes for
#| each handheld, Staggered for 30 days, and a line added since a folder was shared sent to it
#| with its owner's own lines kept); two saves
#| of one game told apart by who played each (Play Time's sessions, never a copy's name, which
#| carries whose change won), each auto state with the save it was made with, a save alone after
#| a state, the pick under the game's names and the rest in the older copies at the folder's root,
#| a refused resume set aside, and one put back; a game's save folder decided by its save, never by a cartridge's
#| clock (`.rtc`) alone, the clock copied in with its save; Syncthing (a stand-in, tools/sync-fake.py) stopped for a game with no
#| CPU at all, going on and scanning the game's folders as it ends, waiting under 5% off the charger,
#| while hot and with no network, and stopped when Sync goes off; the row with no page open Up to Date
#| with its one paired device (its time renewed by a later check), a server introduced through it and
#| away 3 h (Syncthing's lastSeen) named only once the engine ran 6 min, Sync Now (one job for two
#| presses, the device away paused then resumed, the connected one left alone, every folder of the
#| plan scanned, then Up to Date as the server comes back), a device a power-off left paused resumed
#| as the devices are read; the folders shared only with the devices the player confirmed (and the
#| handhelds a confirmed computer introduced), a pairing done only when Syncthing says so, a datagram's
#| "no" only from the pairing's address, and a REST path with a game's name in it encoded (a space, a
#| control byte or a # refused); the BIOS group (`src/syncbios.c`): Bios/ shared with no delete taken
#| and scanned only when Sync asks, a file judged by its firmware line's size, what a held file or one
#| of a wrong size becomes (rule 1 sent, rule 2 the good one, rule 3 the shared one stays), the
#| ignore lines held and read back, Syncthing's blocksHash (Python's vectors), the folder's files
#| without Syncthing's own, a conflict copy's name, and a file set aside into .stversions by its path;
#| a game spelled in two cases (`src/synccase.c`): the clash found on both cards, one rule from either
#| side, one renames, both then at 100%, a write keeping the card's spelling, Two Saves across cases,
#| and the engine stuck at Syncing 99% until it renames; Auto Off held while Sync works, and no
#| longer once nothing moves (TASK_SYNC); a game's start (`tools/synclaunch-check.c`, the stand-in
#| answering each request 20 ms late): nothing on its way answered at the first ask from what the
#| events keep, no request and no wait, right after a game too, and a connected device the folders
#| are not shared with holding nothing; a newer save on the confirmed device, an index the folder's
#| summary has not counted, a summary begun before the index came, and a device just connected
#| still holding it; a newer save waited for that turned out made apart from this one's own, held
#| until its conflict copy is on the card, and not held with its device gone; and Syncthing in every image a release builds
#| (`tools/sync-image-check.py`: each RELEASE=1 flavor's defconfig and fragments) whose handheld has
#| a way to a network, as its profile says (Wi-Fi, an adapter, a host port), so a new handheld's
#| image cannot come without it

check-sync: build-native/sync-check build-native/syncd-check build-native/synclaunch-check
	@./build-native/sync-check
	@./build-native/syncd-check tools/sync-fake.py
	@./build-native/synclaunch-check tools/sync-fake.py
	@python3 tools/sync-image-check.py

SYNC_CHECK_SRC := src/syncpair.c src/syncrule.c src/synclists.c src/syncgroups.c src/syncfolders.c \
                  src/syncconfl.c src/syncbios.c src/synccase.c src/syncfile.c src/syncpeers.c src/stapi.c src/cableid.c src/db.c \
                  src/atomic.c src/resumesave.c

build-native/sync-check: tools/sync-check.c $(SYNC_CHECK_SRC) $(SYNC_CHECK_SRC:.c=.h) $(I18N_SRC) FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -Werror -D_GNU_SOURCE -O1 -g $(MEDIA_SAN) \
	      -o $@ tools/sync-check.c $(SYNC_CHECK_SRC) $(I18N_SRC) -lsqlite3 -lpthread

# The engine around a game with tools/sync-fake.py as Syncthing: started on,
# stopped (SIGSTOP, no CPU) for a game and every pass of it, going on and
# scanning the game's folders as it ends, waiting under 5% off the charger,
# while hot and with no network, no folder for an unconfirmed device, told
# to stop when Sync goes off; Up to Date, a device away, Sync Now
SYNCD_CHECK_SRC := src/syncd.c $(SYNC_CHECK_SRC) src/spawn.c src/rajson.c src/taskhold.c

build-native/syncd-check: tools/syncd-check.c tools/sync-fake.py $(SYNCD_CHECK_SRC) src/syncd.h $(I18N_SRC) FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -Werror -D_GNU_SOURCE -O1 -g $(shell sdl2-config --cflags 2>/dev/null) \
	      -o $@ tools/syncd-check.c $(SYNCD_CHECK_SRC) $(I18N_SRC) -lsqlite3 -lpthread

# A game's start with Sync on, against the stand-in answering each request
# 20 ms late: nothing on its way, answered at once with no request of its
# own; a newer save, or an index not counted yet, holds the start
build-native/synclaunch-check: tools/synclaunch-check.c tools/sync-fake.py $(SYNCD_CHECK_SRC) src/syncd.h $(I18N_SRC) FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -Werror -D_GNU_SOURCE -O1 -g $(shell sdl2-config --cflags 2>/dev/null) \
	      -o $@ tools/synclaunch-check.c $(SYNCD_CHECK_SRC) $(I18N_SRC) -lsqlite3 -lpthread
