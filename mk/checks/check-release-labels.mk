CHECKS += check-release-labels
#| the names GitHub shows for a release's files (`tools/release-labels.py`, from ZyperOS Installer's
#| table): each Installer where to start, each card image its handhelds and that only ZyperOS Installer
#| writes it, but the GKD Pixel 2's, which any disk image writer writes; the file names stay

check-release-labels:
	@python3 tools/release-labels-check.py
