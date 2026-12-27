CC ?= cc
PYTHON ?= python3
BUILD ?= build
M := ..
WARN := -std=c11 -Wall -Wextra -Wpedantic -Werror
SAN := -O1 -g -fno-omit-frame-pointer -fno-pie -no-pie -fsanitize=address,undefined -fno-sanitize-recover=all
I := -I. -Itests -I$(M)/app -I$(M)/ne -I$(M)/x86 -I$(M)/win16 -I$(M)/tasking/src
SRC := iso9660.c tests/probe.c $(M)/app/app.c $(M)/ne/ne.c $(M)/x86/x86.c $(M)/win16/memory.c $(M)/win16/local.c $(M)/win16/objects.c $(M)/win16/dispatch.c $(M)/tasking/src/task.c
HDR := iso9660.h tests/probe.h $(M)/app/app.h $(M)/ne/ne.h $(M)/x86/x86.h $(M)/win16/win16.h $(M)/tasking/src/task.h
.PHONY: all test sanitize guest
all: test
$(BUILD):
	mkdir -p "$@"
$(BUILD)/fixture.iso: tests/make_media.py $(M)/ne/examples/make_probe.py | $(BUILD)
	$(PYTHON) "$<" "$(BUILD)"
$(BUILD)/interop: tests/interop.c $(SRC) $(HDR) | $(BUILD)
	$(CC) $(WARN) $(CFLAGS) -O2 $(I) $(SRC) $< -o "$@"
$(BUILD)/unit: tests/unit.c iso9660.c iso9660.h | $(BUILD)
	$(CC) $(WARN) $(CFLAGS) -O2 -I. iso9660.c $< -o "$@"
$(BUILD)/interop-san: tests/interop.c $(SRC) $(HDR) | $(BUILD)
	$(CC) $(WARN) $(CFLAGS) $(SAN) $(I) $(SRC) $< -o "$@"
$(BUILD)/unit-san: tests/unit.c iso9660.c iso9660.h | $(BUILD)
	$(CC) $(WARN) $(CFLAGS) $(SAN) -I. iso9660.c $< -o "$@"
test: $(BUILD)/unit $(BUILD)/interop $(BUILD)/blockio $(BUILD)/fixture.iso
	"$(BUILD)/blockio"
	"$(BUILD)/unit"
	"$(BUILD)/interop" "$(BUILD)/fixture.iso"
sanitize: $(BUILD)/unit-san $(BUILD)/interop-san $(BUILD)/blockio-san $(BUILD)/fixture.iso
	ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$(BUILD)/blockio-san"
	ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$(BUILD)/unit-san"
	ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$(BUILD)/interop-san" "$(BUILD)/fixture.iso"
guest: $(BUILD)/fixture.iso
	sh tests/guest.sh "$(BUILD)"
$(BUILD)/iso-compare: tests/release.c iso9660.c iso9660.h | $(BUILD)
	$(CC) $(WARN) $(CFLAGS) -O2 -I. iso9660.c $< -o "$@"
.PHONY: optical
optical: | $(BUILD)
	sh tests/optical.sh "$(BUILD)"

$(BUILD)/blockio: tests/blockio.c iso_blockio.c iso_blockio.h iso9660.h | $(BUILD)
	$(CC) $(WARN) $(CFLAGS) -O2 -I. iso_blockio.c $< -o "$@"
$(BUILD)/blockio-san: tests/blockio.c iso_blockio.c iso_blockio.h iso9660.h | $(BUILD)
	$(CC) $(WARN) $(CFLAGS) $(SAN) -I. iso_blockio.c $< -o "$@"
.PHONY: optical-negative
optical-negative:
	sh tests/optical-negative.sh "$(BUILD)"
