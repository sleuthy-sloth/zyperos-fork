CHECKS += check-private
#| every screen with a password, a PIN, a way in as a QR code, typed text, or a name that tells who
#| and where the player is hides it from a recording of the system (src/private.h): a new one with
#| no mark fails, and so does each known mark when it is taken out (tools/private-check.py, source
#| only); and a frame with a secret goes up only once a capture says it is hidden, which looks again
#| once the last one has left the panel, against captures that answer, are slow, say nothing and end
#| by themselves; with none there asking costs nothing, and a still screen draws the frames it takes
#| (tools/private-gate-check.c, no window)
.PHONY: check-private
check-private: build-native/private-gate-check
	@python3 tools/private-check.py
	@./build-native/private-gate-check

build-native/private-gate-check: tools/private-gate-check.c src/private.c src/private.h src/capsay.c \
                                 src/capsay.h src/capshare.h
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -O1 -g -Isrc \
	      -o $@ tools/private-gate-check.c src/private.c src/capsay.c -lpthread
