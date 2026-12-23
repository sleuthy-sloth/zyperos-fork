CHECKS += check-fuzz
#| the parsers that read what a network, a card or a download holds (File Transfer's server and
#| paths, the RetroAchievements JSON reader, System Update's release list, Diatom's zip) take any
#| bytes: seeds and thousands of fixed changes to each, the same every run, under the address and
#| undefined behavior sanitizers where the compiler has them, and what each one's header promises
#| held (a path inside its root, a string ended in its buffer, a request's end said once). `make fuzz`
#| looks for new inputs (the release list's part skips without libcrypto, the zip's without liblzma)

# The fuzz targets (tools/fuzz/): a parser each, any bytes in. check-fuzz
# builds them with replay.c, any compiler's; make fuzz with libFuzzer, which
# Apple's clang does not come with (Homebrew's llvm does).
#
#     make fuzz                   each target for FUZZ_TIME seconds (60)
#     make fuzz FUZZ=httpd FUZZ_TIME=600
#
# The inputs that reached new code are kept in build-native/fuzz/found/TARGET/
# for the next run. One that ends a target is build-native/fuzz/TARGET-crash-*,
# run again alone with build-native/fuzz/TARGET-fuzz FILE.
FUZZ_DIR     := build-native/fuzz
FUZZ         ?= rajson xfer httpd manifest zip
FUZZ_TIME    ?= 60
# Changes to each seed in check-fuzz; httpd has ten times the seeds, and a
# connection an input
FUZZ_CHANGES       ?= 2000
FUZZ_CHANGES_httpd ?= 200
FUZZ_CC      ?= $(firstword $(wildcard /opt/homebrew/opt/llvm/bin/clang /usr/local/opt/llvm/bin/clang) clang)
FUZZ_FLAGS   := -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -D_GNU_SOURCE -O1 -g
FUZZ_SAN      = $(shell echo 'int main(void){return 0;}' | $(CC) -fsanitize=address,undefined -x c - -o /dev/null 2>/dev/null && echo -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)

# Each target's sources beside its own, and what they link
FUZZ_SRC_rajson    = src/rajson.c
FUZZ_SRC_xfer      = src/xfer.c $(I18N_SRC)
FUZZ_SRC_httpd     =
FUZZ_LIBS_httpd    = -lz
FUZZ_SRC_manifest  = update/manifest.c
FUZZ_LIBS_manifest = $(shell pkg-config --cflags --libs libcrypto 2>/dev/null)
FUZZ_SRC_zip       = diatom/src/zip.c
FUZZ_LIBS_zip      = -Idiatom/include -Idiatom/src $(LZMA_CFLAGS) $(LZMA_LIBS) -lz
FUZZ_NEEDS_manifest := libcrypto
FUZZ_NEEDS_zip      := liblzma

FUZZ_LACKS = $(strip $(foreach n,$(FUZZ_NEEDS_$*),$(shell pkg-config --exists $(n) 2>/dev/null || echo $(n))))

.PHONY: check-fuzz fuzz fuzz-seeds $(FUZZ:%=fuzz-replay-%) $(FUZZ:%=fuzz-look-%)
check-fuzz: $(FUZZ:%=fuzz-replay-%)
	@echo "check-fuzz: ok"

fuzz: $(FUZZ:%=fuzz-look-%)
	@echo "fuzz: nothing found"

fuzz-seeds:
	@python3 tools/fuzz/seeds.py $(FUZZ_DIR)/seeds

# A target says nothing but its result; its whole output, the sanitizer's
# report in it, only when it failed
$(FUZZ:%=fuzz-replay-%): fuzz-replay-%: fuzz-seeds $(I18N_SRC)
	@if [ -n "$(FUZZ_LACKS)" ]; then echo "  $*: skipped, no $(FUZZ_LACKS)"; exit 0; fi; \
	$(CC) $(FUZZ_FLAGS) $(FUZZ_SAN) -o $(FUZZ_DIR)/$*-replay tools/fuzz/replay.c tools/fuzz/$*.c \
	      $(FUZZ_SRC_$*) $(FUZZ_LIBS_$*) || exit 1; \
	$(FUZZ_DIR)/$*-replay $(or $(FUZZ_CHANGES_$*),$(FUZZ_CHANGES)) $(FUZZ_DIR)/seeds/$*/* 2> $(FUZZ_DIR)/$*-replay.log || \
		{ tail -60 $(FUZZ_DIR)/$*-replay.log; echo "  FAIL: $*"; exit 1; }

$(FUZZ:%=fuzz-look-%): fuzz-look-%: fuzz-seeds $(I18N_SRC)
	@mkdir -p $(FUZZ_DIR)/found/$*
	@$(FUZZ_CC) $(FUZZ_FLAGS) -fsanitize=fuzzer,address,undefined -fno-sanitize-recover=all \
	      -o $(FUZZ_DIR)/$*-fuzz tools/fuzz/$*.c $(FUZZ_SRC_$*) $(FUZZ_LIBS_$*)
	@echo "  $*: $(FUZZ_TIME) s, its log in $(FUZZ_DIR)/$*-fuzz.log"
	@$(FUZZ_DIR)/$*-fuzz -max_total_time=$(FUZZ_TIME) -timeout=10 -max_len=16384 -print_final_stats=1 \
	      -artifact_prefix=$(FUZZ_DIR)/$*- $(FUZZ_DIR)/found/$* $(FUZZ_DIR)/seeds/$* \
	      > $(FUZZ_DIR)/$*-fuzz.log 2>&1 || { tail -60 $(FUZZ_DIR)/$*-fuzz.log; echo "  FAIL: $*"; exit 1; }
