CHECKS += check-ashwait
#| a script's `wait` ends when what started it blocks SIGCHLD, as the threads of a port on SDL or LOVE
#| do (`plastron/scripts/ash-wait-check.py`): on the computer's own bash, and that plastron's
#| BusyBox has the patch that does it (`board/zyperos/patches/busybox`), in the ash its images build,
#| each of which runs the same cases on the ash it made (`ports-post-build.sh`)

check-ashwait:
	@python3 plastron/scripts/ash-wait-check.py bash
	@grep -q '^+.*sigdelset(&waitmask, SIGCHLD)' plastron/buildroot/board/zyperos/patches/busybox/*.patch && \
	  grep -q 'ash-wait-check.py' plastron/buildroot/board/zyperos/ports-post-build.sh && \
	  grep -q 'ports-post-build.sh' plastron/buildroot/board/px2/post-build.sh && \
	  grep -q 'ports-post-build.sh' plastron/buildroot/board/brick/post-build.sh || \
	  { echo "check-ashwait: BusyBox's patch, or its check in the images' build, is gone" >&2; exit 1; }
	@echo "check-ashwait: the images' ash has the patch, and their build runs these cases on it"
