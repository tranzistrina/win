CC ?= cc
WARN = -std=c11 -Wall -Wextra -Wpedantic -Werror -Wconversion -Wshadow
BUILD ?= .build
SRC = wm.c raster.c
HDR = wm.h wm_int.h
.PHONY: test sanitize
test: $(BUILD)/test-window
	$<
sanitize: $(BUILD)/test-window-san
	ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 $<
$(BUILD):
	mkdir -p "$@"
$(BUILD)/test-window: $(SRC) $(HDR) tests/test_window.c | $(BUILD)
	$(CC) $(WARN) $(CPPFLAGS) $(CFLAGS) -O2 $(SRC) tests/test_window.c -o "$@"
$(BUILD)/test-window-san: $(SRC) $(HDR) tests/test_window.c | $(BUILD)
	$(CC) $(WARN) $(CPPFLAGS) $(CFLAGS) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer $(SRC) tests/test_window.c -o "$@"
