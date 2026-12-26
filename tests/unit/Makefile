CC = clang
CFLAGS = -std=c11 -O2 -Wall -Wextra -Werror -ffp-contract=off
BUILD ?= build
SRC = ../../src/interp/x87.c

.PHONY: x87 x87-x86_64 clean

x87: $(BUILD)/x87_test_x86_64 $(BUILD)/x87_test_arm64
	set -o pipefail; arch -x86_64 $(BUILD)/x87_test_x86_64 --record - | $(BUILD)/x87_test_arm64 --replay -

x87-x86_64: $(BUILD)/x87_test_x86_64
	arch -x86_64 $(BUILD)/x87_test_x86_64

$(BUILD)/x87_test_%: x87_test.c $(SRC) ../../src/interp/interp.h ../../src/gmem.h | $(BUILD)
	$(CC) -arch $* $(CFLAGS) $(SRC) x87_test.c -o $@ -lm

$(BUILD):
	mkdir -p $@

clean:
	rm -rf $(BUILD)
