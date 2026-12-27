CC ?= cc
PYTHON ?= python3
BUILD ?= build
M := ..
I := -I. -I$(M)/ne -I$(M)/x86 -I$(M)/win16 -I$(M)/tasking/src -I$(BUILD)
SRC := app.c $(M)/ne/ne.c $(M)/x86/x86.c $(M)/win16/memory.c $(M)/win16/local.c $(M)/win16/objects.c $(M)/win16/dispatch.c $(M)/tasking/src/task.c tests/test_app.c
WARN := -std=c11 -Wall -Wextra -Wpedantic -Werror
SAN ?= -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
.PHONY: all test sanitize
all: test
$(BUILD):
	mkdir -p "$@"
$(BUILD)/probe_data.h: tests/gen_probe.py $(M)/ne/examples/make_probe.py | $(BUILD)
	$(PYTHON) "$<" "$@"
$(BUILD)/test-app: $(SRC) app.h $(BUILD)/probe_data.h
	$(CC) $(WARN) -O2 $(CFLAGS) $(I) $(SRC) -o "$@"
$(BUILD)/test-app-san: $(SRC) app.h $(BUILD)/probe_data.h
	$(CC) $(WARN) $(SAN) $(CFLAGS) $(I) $(SRC) -o "$@"
test: $(BUILD)/test-app
	"$<"
sanitize: $(BUILD)/test-app-san
	ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$<"
