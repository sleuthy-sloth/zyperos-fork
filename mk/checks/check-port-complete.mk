CHECKS += check-port-complete
#@ handhelds
#| every handheld is a complete port (`tools/port-complete.py`): each part of `docs/porting.md`'s table "What a
#| complete port has" (its drawing, its 3D model and pictures, its page and the picture for links in each language,
#| its place on the site, in the README, the user guide, the blog and `llms.txt`, its developer notes, both
#| installers), for one with an image of its own, one another's image carries and one that wears another's profile;
#| each row of the installer's Board list on a handheld's line in `config/family-boards`; and `config/port-gaps`, what
#| older handhelds still lack, only getting shorter; one that is `coming` lacks what it says until `config/handhelds`
#| has it. Then `tools/port-complete-check.py` adds a made-up handheld of each kind to a copy of the tree and takes
#| each part away in turn: each fails by its name, and the guide's paths are the ones looked for

check-port-complete:
	@python3 tools/port-complete.py
	@python3 tools/port-complete-check.py
