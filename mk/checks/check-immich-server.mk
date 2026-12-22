CHECKS += check-immich-server
#| the launcher's side of Immich (src/immichd.h, src/immichpics.h) with the real curl against a strict
#| stand-in for its server (tools/immich-fake.py) on 127.0.0.1: a sign-in and each way it fails; 200
#| files backed up once, the oldest first, and none by a second run; the power gone at every step of
#| a run; a card of another account; a key taken away; a file refused; answers cut short; nothing
#| asked in a game, under 10% of battery, or by a handheld that never connected; the photos a page at
#| a time, their pictures kept and shown with no network; and the key on no command line, in no log,
#| no dump, no file but the settings and none of Sync's groups (Pillow)
