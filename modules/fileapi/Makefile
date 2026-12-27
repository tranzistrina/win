CC ?= cc
CLANG ?= clang
LD_ARM ?= ld.lld
QEMU_ARM ?= qemu-system-aarch64
WIN16 ?= ../win16
FAT ?= ../fat
BUILD ?= build
CPPFLAGS += -Iinclude -I$(FAT)/include -I$(WIN16)
WARN = -std=c11 -Wall -Wextra -Wpedantic -Werror
ARMFLAGS = $(WARN) $(CPPFLAGS) -O2 -ffreestanding -fno-builtin -mgeneral-regs-only -mstrict-align -fno-stack-protector
SRC = src/w16file.c $(FAT)/src/w31fat.c $(WIN16)/memory.c $(WIN16)/local.c $(WIN16)/objects.c $(WIN16)/dispatch.c tests/cases.c
HDR = include/w16file.h $(FAT)/include/w31fat.h $(WIN16)/win16.h
.PHONY: test sanitize cross guest
$(BUILD):
	mkdir -p "$@"
$(BUILD)/test-file: $(SRC) $(HDR) tests/main.c | $(BUILD)
	$(CC) $(CPPFLAGS) $(WARN) -O2 $(SRC) tests/main.c -o "$@"
test: $(BUILD)/test-file
	"$<"
sanitize: | $(BUILD)
	$(CC) $(CPPFLAGS) $(WARN) -O1 -g -fno-omit-frame-pointer -fno-pie -no-pie -fsanitize=address,undefined $(SRC) tests/main.c -o "$(BUILD)/san-file"
	ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$(BUILD)/san-file"
cross: | $(BUILD)
	$(CLANG) --target=aarch64-pc-windows-msvc $(ARMFLAGS) -mno-stack-arg-probe -c src/w16file.c -o "$(BUILD)/w16file.arm64.obj"
	$(CLANG) --target=aarch64-none-elf $(ARMFLAGS) -c src/w16file.c -o "$(BUILD)/w16file.arm64.o"
guest: cross
	$(CLANG) --target=aarch64-none-elf -c $(FAT)/tests/arm_start.S -o "$(BUILD)/start.o"
	set -eu; for s in $(SRC) tests/arm_guest.c; do $(CLANG) --target=aarch64-none-elf $(ARMFLAGS) -c "$$s" -o "$(BUILD)/$$(basename "$$s" .c).guest.o"; done
	$(LD_ARM) --no-undefined -T $(FAT)/tests/arm_guest.ld --build-id=none "$(BUILD)/start.o" "$(BUILD)"/*.guest.o -o "$(BUILD)/file-guest.elf"
	test -z "$$(nm -u "$(BUILD)/file-guest.elf")"
	timeout 15 $(QEMU_ARM) -M virt -cpu cortex-a57 -m 128 -nographic -nodefaults -serial none -monitor none -semihosting-config enable=on,target=native -kernel "$(BUILD)/file-guest.elf"
