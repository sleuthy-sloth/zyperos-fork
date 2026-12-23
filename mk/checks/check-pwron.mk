CHECKS += check-pwron
#| POWER's time to turn the handheld on, in its power chip (`src/pwron.h`), against a stand-in chip:
#| the RK817's bit and the AXP717's two as their datasheets have them, only those bits written and
#| only when they change, a time the chip has not taken as its nearest, a chip that does not answer
#| or does not take the write, and the chip found by its address and name among the kernel's I2C devices

check-pwron: build-native/pwron-check
	@./build-native/pwron-check

build-native/pwron-check: tools/pwron-check.c src/pwron.c src/pwron.h src/device/pwron_chips.h FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -O2 -g \
	      -o $@ tools/pwron-check.c src/pwron.c
