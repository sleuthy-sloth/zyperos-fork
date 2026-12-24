CHECKS += check-recplane
#| the pill of a recording of the whole screen on the display's cursor window (src/recplane.h,
#| tools/recplane-check.c), against a display made there: each point where the frame has it on a panel
#| held on its side and on one that is not, its colors as the window takes them, never painted into
#| the picture that shows, taken down, and what each refusal comes to
.PHONY: check-recplane
check-recplane: build-native/recplane-check
	@./build-native/recplane-check

build-native/recplane-check: tools/recplane-check.c src/recplane.c src/recplane.h FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -O1 -g -fsanitize=address,undefined \
	      -o $@ tools/recplane-check.c src/recplane.c
