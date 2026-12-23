CHECKS += check-feature-matrix
#@ handhelds
#| what each handheld has (`docs/feature-matrix.md`) and porting.md's "What a new handheld needs" are
#| what `tools/feature-matrix.py` writes from the profiles and the builds as the C compiler reads
#| them (one it cannot read fails), each image's Buildroot config as plastron merges it, its kernel's
#| patches and config, its start script, `config/devices`, the installers' data, the pages and the
#| site; every No has its line in `config/feature-gaps`, which says whether it is the hardware's, not
#| built yet or not tried yet, and why, and no line there is behind its cell; every profile field, build helper, plastron
#| package, `HAS_` line and part of the image's "has" line is read by a row or named as no feature,
#| so a new feature comes with its row;
#| and no handheld's profile says it has what its image lacks the part for (a network and no
#| Syncthing, Bluetooth and no bluez5_utils, Player 2 and no server, a second card slot and no
#| cardslot, side lights and no gauge)

check-feature-matrix:
	@python3 tools/feature-matrix.py --check

# Both files written again, after a profile, a build, an image's config, config/feature-gaps or a row changes
feature-matrix:
	python3 tools/feature-matrix.py

# What zyperos.com shows, from the code of the release that is out: run it
# as site/release.json's latest moves
.PHONY: site-features
site-features:
	python3 tools/feature-matrix.py --site

# For a person to read at each release: every sentence of the site and of
# README.md that names a handheld and a feature the release's table does not
# say Works for (--all: the ones it does too)
.PHONY: site-claims
site-claims:
	python3 mk/devices_page.py --claims
