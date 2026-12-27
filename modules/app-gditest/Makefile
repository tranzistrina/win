CC ?= cc
PYTHON ?= python3
BUILD ?= .build
M := ..
I := -I$(M)/app -I$(M)/ne -I$(M)/x86 -I$(M)/win16 -I$(M)/tasking/src -I$(BUILD)
COMMON := $(M)/app/app.c $(M)/ne/ne.c $(M)/x86/x86.c $(M)/win16/memory.c $(M)/win16/local.c $(M)/win16/objects.c $(M)/win16/dispatch.c $(M)/tasking/src/task.c $(M)/window/wm.c $(M)/window/raster.c $(M)/usergdi/usergdi.c
SRC := $(COMMON) tests/test_gdiapp.c
WARN := -std=c11 -Wall -Wextra -Wpedantic -Werror
.PHONY: test sanitize
$(BUILD):
	mkdir -p "$@"
$(BUILD)/fixture.h: fixtures/make_gdi.py | $(BUILD)
	$(PYTHON) "$<" "$(BUILD)"
$(BUILD)/test: $(SRC) $(BUILD)/fixture.h
	$(CC) $(WARN) -O2 $(CFLAGS) $(I) $(SRC) -o "$@"
$(BUILD)/san: $(SRC) $(BUILD)/fixture.h
	$(CC) $(WARN) -O1 -g -fno-pie -no-pie -fsanitize=address,undefined -fno-omit-frame-pointer $(CFLAGS) $(I) $(SRC) -o "$@"
test: $(BUILD)/test
	"$<"
sanitize: $(BUILD)/san
	ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$<"
