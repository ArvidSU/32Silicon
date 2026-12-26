# SSE/MMX unit test: sse.c against real SSE (x86_64 under Rosetta), plus a native arm64 replay.
#   make -f tests/unit/sse.mk sse-test
SSE_OUT ?= build/tests
SSE_CC ?= clang
SSE_CFLAGS ?= -std=c11 -O2 -Wall -Wextra -Werror
SSE_SRC = src/interp/sse.c tests/unit/sse_test.c
SSE_DEPS = $(SSE_SRC) src/interp/interp.h src/gmem.h tests/unit/sse.mk

$(SSE_OUT)/sse_test_x86_64: $(SSE_DEPS)
	@mkdir -p $(SSE_OUT)
	$(SSE_CC) $(SSE_CFLAGS) -arch x86_64 $(SSE_SRC) -lm -o $@

$(SSE_OUT)/sse_test_arm64: $(SSE_DEPS)
	@mkdir -p $(SSE_OUT)
	$(SSE_CC) $(SSE_CFLAGS) -arch arm64 $(SSE_SRC) -lm -o $@

sse-test: $(SSE_OUT)/sse_test_x86_64 $(SSE_OUT)/sse_test_arm64
	set -o pipefail; arch -x86_64 $(SSE_OUT)/sse_test_x86_64 --emit | $(SSE_OUT)/sse_test_arm64 --replay

.PHONY: sse-test
