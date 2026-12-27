CC ?= cc
OUT ?= .build
W16 := ../win16
WM := ../window
WARN = -std=c11 -Wall -Wextra -Wpedantic -Werror
SRC := usergdi.c $(WM)/wm.c $(WM)/raster.c $(W16)/memory.c $(W16)/local.c $(W16)/objects.c $(W16)/dispatch.c
HEADERS := usergdi.h $(WM)/wm.h $(WM)/wm_int.h $(W16)/win16.h $(W16)/win16_internal.h
.PHONY: test sanitize
test: $(OUT)/test
	$<
sanitize: $(OUT)/sanitize
	ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 $<
$(OUT):
	mkdir -p "$@"
$(OUT)/test: $(SRC) $(HEADERS) tests/test_usergdi.c | $(OUT)
	$(CC) $(WARN) $(CPPFLAGS) $(CFLAGS) -O2 $(SRC) tests/test_usergdi.c -o "$@"
$(OUT)/sanitize: $(SRC) $(HEADERS) tests/test_usergdi.c | $(OUT)
	$(CC) $(WARN) $(CPPFLAGS) $(CFLAGS) -O1 -g -fno-pie -no-pie -fsanitize=address,undefined -fno-omit-frame-pointer $(SRC) tests/test_usergdi.c -o "$@"
