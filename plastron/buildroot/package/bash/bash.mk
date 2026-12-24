# Buildroot's own bash package, with its readline inside it: this file only
# changes that package's options. Buildroot builds bash against the system's
# libreadline.so.8, 8.3. A port puts its own libraries first in
# LD_LIBRARY_PATH, dozens of them an older libreadline.so.8, and every bash
# script it runs after that stopped at bash itself: "/bin/bash: symbol lookup
# error: undefined symbol: rl_trim_arg_from_keyseq" (Tile World on 1.1.2,
# its GameSelector). bash's source carries the readline it is made for, and
# with that one linked in no port's copy can take its place. The system's
# readline stays for the programs that link it.
#
# Here and not in external.mk: scripts/build.sh builds a package again when a
# file in its folder here changes.
BASH_CONF_OPTS := $(filter-out --with-installed-readline,$(BASH_CONF_OPTS)) \
	--without-installed-readline
