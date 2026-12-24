CHECKS += check-design-files
#| design/ is the one place a design file is kept: no tracked file outside it is a byte copy of one in it,
#| and no font, 3D model or interface sound is kept outside it (`tools/design-files-check.py`)

check-design-files:
	@python3 tools/design-files-check.py
