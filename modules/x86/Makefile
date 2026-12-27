CC ?= cc
CFLAGS ?= -O2
WARN = -std=c11 -Wall -Wextra -Wpedantic -Werror
BUILD ?= .build
HOSTSYS := $(shell uname -s)-$(shell uname -m)
NATIVE ?= $(if $(filter Linux-x86_64,$(HOSTSYS)),1,0)
ifeq ($(NATIVE),1)
ORACLE := tests/oracle_x64.S
DEFS := -DX86_NATIVE_ORACLE
endif
.PHONY: check sanitize freestanding
$(BUILD):
	mkdir -p "$@"
$(BUILD)/test: x86.c x86.h tests/test_cpu.c $(ORACLE) | $(BUILD)
	$(CC) $(WARN) $(CFLAGS) $(DEFS) x86.c tests/test_cpu.c $(ORACLE) -o "$@"
check: $(BUILD)/test
	$(BUILD)/test
$(BUILD)/test-san: x86.c x86.h tests/test_cpu.c $(ORACLE) | $(BUILD)
	$(CC) $(WARN) -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined $(DEFS) x86.c tests/test_cpu.c $(ORACLE) -o "$@"
sanitize: $(BUILD)/test-san
	ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 $(BUILD)/test-san
freestanding: | $(BUILD)
	$(CC) $(WARN) $(CFLAGS) -ffreestanding -fno-builtin -c x86.c -o "$(BUILD)/x86.o"
