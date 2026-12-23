CHECKS += check-musicseq
#| the order of Downloads' music lane (src/musicseq.h) with parts of the check's own: the covers then
#| the lyrics as one run with one count, a part with nothing to ask about passed over, no run of nothing,
#| a part that stops for a reason ending the run, and an end cancelling the part that runs alone

check-musicseq: build-native/musicseq-check
	@./build-native/musicseq-check

build-native/musicseq-check: tools/musicseq-check.c src/musicseq.c src/musicseq.h FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -O1 -g -o $@ tools/musicseq-check.c src/musicseq.c
