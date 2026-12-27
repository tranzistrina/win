CC ?= cc
PYTHON ?= python3
BUILD ?= build
WARN := -std=c11 -Wall -Wextra -Wpedantic -Wconversion -Werror
OPT ?= -O2
SAN ?= -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
.PHONY: all test sanitize corpus probe clean
all: test
$(BUILD):
	mkdir -p "$@"
$(BUILD)/test-ne: ne.c ne.h tests/test_ne.c tests/fixture.c tests/fixture.h | $(BUILD)
	$(CC) $(WARN) $(OPT) $(CFLAGS) ne.c tests/test_ne.c tests/fixture.c -o "$@"
$(BUILD)/test-san: ne.c ne.h tests/test_ne.c tests/fixture.c tests/fixture.h | $(BUILD)
	$(CC) $(WARN) $(SAN) $(CFLAGS) ne.c tests/test_ne.c tests/fixture.c -o "$@"
$(BUILD)/mutate-san: ne.c ne.h tests/mutate.c tests/fixture.c tests/fixture.h | $(BUILD)
	$(CC) $(WARN) $(SAN) $(CFLAGS) ne.c tests/mutate.c tests/fixture.c -o "$@"
$(BUILD)/PROBE.EXE: examples/make_probe.py | $(BUILD)
	$(PYTHON) "$<" "$@"
$(BUILD)/test-probe: ne.c ne.h tests/test_probe.c | $(BUILD)
	$(CC) $(WARN) $(OPT) $(CFLAGS) ne.c tests/test_probe.c -o "$@"
test: $(BUILD)/test-ne
	"$<"
sanitize: $(BUILD)/test-san
	ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$<"
corpus: $(BUILD)/mutate-san
	ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$<"
probe: $(BUILD)/PROBE.EXE $(BUILD)/test-probe
	"$(BUILD)/test-probe" "$(BUILD)/PROBE.EXE"
clean:
	$(RM) $(BUILD)/test-ne $(BUILD)/test-san $(BUILD)/mutate-san $(BUILD)/test-probe $(BUILD)/PROBE.EXE

.PHONY: resources
$(BUILD)/test-resources: ne.c ne.h ne_resources.c ne_resources.h tests/fixture.c tests/test_resources.c | $(BUILD)
	$(CC) $(WARN) $(SAN) $(CFLAGS) ne.c ne_resources.c tests/fixture.c tests/test_resources.c -o "$@"
resources: $(BUILD)/test-resources
	ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$<"
