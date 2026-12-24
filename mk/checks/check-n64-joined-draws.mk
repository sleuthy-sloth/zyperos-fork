CHECKS += check-n64-joined-draws
#| ParallelN64's Glide64 with its draws joined (`mk/patches/parallel-n64-glide64-joined-draws.patch`)
#| draws what the pinned core draws: the build script applies the patch and the core is stamped
#| with it, the patch fits the pin, and `tools/n64-joined-draws-check.c`, built with the pin's
#| `geometry.c` and with the patched one against a GL that only keeps state, gives the same log
#| for 16 seeds of 200,000 random calls: each triangle with the same GL state and in the same
#| order among the clears, uploads, reads and deletes, in fewer draw calls. The run needs the
#| core's build image and the pin's source archive on the computer, and says so when it skips

check-n64-joined-draws:
	@sh tools/n64-joined-draws-check.sh
