CC ?= cc
OUT ?= build
WARN := -std=c11 -g -Wall -Wextra -Wpedantic -Werror
SRC := memory.c local.c objects.c dispatch.c
HDR := win16.h win16_internal.h
CFLAGS ?= -O2
.PHONY: all test stress sanitize clean
all: $(OUT)/test-win16
$(OUT):
	mkdir -p "$@"
$(OUT)/test-win16: $(SRC) $(HDR) tests/test_win16.c | $(OUT)
	$(CC) $(WARN) $(CFLAGS) -I. $(SRC) tests/test_win16.c -o "$@"
test: $(OUT)/test-win16
	"$<"
stress: $(OUT)/test-win16
	"$<" stress
$(OUT)/san-win16: $(SRC) $(HDR) tests/test_win16.c | $(OUT)
	$(CC) $(WARN) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -fno-pie -no-pie -I. $(SRC) tests/test_win16.c -o "$@"
sanitize: $(OUT)/san-win16
	ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 "$<"
	ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 "$<" stress
clean:
	$(RM) -r "$(OUT)"
