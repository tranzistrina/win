CC ?= cc
PYTHON ?= python3
BUILD ?= .build
M := ..
I := -I$(M)/app -I$(M)/ne -I$(M)/x86 -I$(M)/win16 -I$(M)/tasking/src -I$(BUILD) -I.
SRC := $(M)/app/app.c $(M)/ne/ne.c $(M)/x86/x86.c $(M)/win16/memory.c $(M)/win16/local.c $(M)/win16/objects.c $(M)/win16/dispatch.c $(M)/tasking/src/task.c $(M)/window/wm.c $(M)/window/raster.c $(M)/usergdi/usergdi.c user_msg.c tests/test_msg.c
WARN := -std=c11 -Wall -Wextra -Wpedantic -Werror
.PHONY: test sanitize arm64
$(BUILD)/fixture.h: fixtures/make_ne.py fixtures/msgdemo.S
	$(PYTHON) fixtures/make_ne.py $(BUILD)
$(BUILD)/test: $(SRC) user_msg.h $(BUILD)/fixture.h
	$(CC) $(WARN) -O2 $(CFLAGS) $(I) $(SRC) -o $@
test: $(BUILD)/test
	$(BUILD)/test
$(BUILD)/san: $(SRC) user_msg.h $(BUILD)/fixture.h
	$(CC) $(WARN) -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -fno-pie -no-pie $(CFLAGS) $(I) $(SRC) -o $@
sanitize: $(BUILD)/san
	ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 $(BUILD)/san
arm64:
	tests/arm64.sh
