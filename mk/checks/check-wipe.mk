CHECKS += check-wipe
#| a secret cleared with `src/wipe.h` is gone at -O2, where the compiler drops a plain `memset`, and
#| no buffer in the launcher or the updater is cleared for the last time with a plain one
