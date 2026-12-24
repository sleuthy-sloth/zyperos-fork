CHECKS += check-closedpic
#| the TrimUI handhelds' missing-files picture as plastron's splash reads it (`splash/src/closedpic.h`):
#| every language's on the Brick, the Smart Pro and the Smart Pro S unpacks at its panel's size and
#| no other, on its ground; the Smart Pro S's is turned as its panel shows it; the boot screen's
#| language is taken where it has a picture; and the DRM splash shows it when the start says the
#| card can't start

check-closedpic: build-native/closedpic-check
	@./build-native/closedpic-check

build-native/closedpic-check: tools/closedpic-check.c plastron/buildroot/package/splash/src/closedpic.h FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -Werror -O1 -g -o $@ tools/closedpic-check.c -lz
