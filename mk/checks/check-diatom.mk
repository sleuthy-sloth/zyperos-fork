CHECKS += check-diatom
#@ slots: 1
#| Diatom's own suite (diatom/Makefile's check) on its desktop port with the stub core: the port
#| seam, core facts, a core's options as OPTION lines (a long list carried on in OPTMORE lines,
#| whole values only), achievements, screens, the protocol, the state plane, resident cores, save
#| states packed and read back (old ones too),
#| a zipped .bin, or a kind the core does not know, told to the core as its shelf's kind, and a
#| Genesis Plus GX state made as the other console refused (test/resident.py), Same Buttons (`SETSAME`: port 1 reads port 0's
#| buttons and stick through the same map, refused between games, while player 2's guest has
#| port 1 and on a core with one port, off at every start), the card's frame of play written once a minute in
#| and never again, Auto Off in a game played with the sticks alone (test/idlesticks.py: a stick off its dead
#| middle is somebody there, IDLE only once they rest), a screenshot felt and said as it is taken (test/shotfeel.py, `check-shotfeel`'s
#| Diatom half), a volume or brightness step felt and heard (test/levelfeel_test.c: the motor's
#| tap as a step lands on the top and as the boost opens, each volume step's pop mixed into the
#| game's own sound at the level reached, 3 dB a cell, none at 0, none for the brightness, on the
#| sides Audio Channels gives, none with UI Sounds Off, SETPOP's file read or refused), the Microphone hotkey held a blow a core with a microphone open reads every frame
#| and silence otherwise, SELECT+Y the game's before it listens (test/mic.py), game after
#| game in one Diatom with each one's battery save on the card and no other's touched (test/savegames_test.c), a battery save
#| written back as the core's bytes, with the end of a longer file kept, the old file whole on a full card or a power cut and a save a full card refused written once there is room, and what can be read of a file the card can't read whole kept beside the new save (test/savetail_test.c), a game that starts
#| paused (RUN paused=1, test/startpaused.py: the launcher's lines with it all taken, then PAUSED
#| with one frame on the panel, the one it is paused at, and none of its sound; RESUME and it goes
#| on; STOP before the PAUSE ends it unseen, its state written); then the launcher's own Diatom link against it (tools/gamezone-check.c): the zone
#| chosen in Date & Time reaches a game's clock, a new zone the next game with no restart, and a
#| Diatom started again its first game (skips without SDL2)
