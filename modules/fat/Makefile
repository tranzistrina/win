CC ?= cc
CLANG ?= clang
BUILD ?= build
CPPFLAGS += -Iinclude
STRICT = -std=c11 -Wall -Wextra -Wpedantic -Werror
ASAN_DETECT_LEAKS ?= 1
CORE = src/w31fat.c
HDR = include/w31fat.h
.PHONY: test sanitize cross interop
$(BUILD):
	mkdir -p "$@"
$(BUILD)/test-fat: $(CORE) $(HDR) tests/test.c | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(STRICT) -O2 $(CORE) tests/test.c -o "$@"
test: $(BUILD)/test-fat
	"$(BUILD)/test-fat"
sanitize: | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(STRICT) -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-pie -no-pie $(CORE) tests/test.c -o "$(BUILD)/test-fat-san"
	ASAN_OPTIONS=detect_leaks=$(ASAN_DETECT_LEAKS):halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$(BUILD)/test-fat-san"
cross: | $(BUILD)
	$(CLANG) --target=aarch64-none-elf $(CPPFLAGS) $(STRICT) -O2 -ffreestanding -fno-builtin -mgeneral-regs-only -mstrict-align -fno-stack-protector -c $(CORE) -o "$(BUILD)/w31fat.arm64.o"
	$(CLANG) --target=aarch64-none-elf $(CPPFLAGS) $(STRICT) -O2 -ffreestanding -fno-builtin -mgeneral-regs-only -mstrict-align -fno-stack-protector -c examples/ram_device.c -o "$(BUILD)/ram.arm64.o"
	$(CLANG) --target=aarch64-pc-windows-msvc $(CPPFLAGS) $(STRICT) -O2 -ffreestanding -fno-builtin -mgeneral-regs-only -mstrict-align -fno-stack-protector -mno-stack-arg-probe -c $(CORE) -o "$(BUILD)/w31fat.arm64.obj"
	test -z "$$(nm -u "$(BUILD)/w31fat.arm64.o")"
interop: $(BUILD)/test-fat
	sh tests/interop.sh "$(BUILD)/test-fat"

LD_ARM ?= ld.lld
QEMU_ARM ?= qemu-system-aarch64
ARMFLAGS = --target=aarch64-none-elf $(CPPFLAGS) -std=c11 -O2 -Wall -Wextra -Werror -ffreestanding -fno-builtin -mgeneral-regs-only -mstrict-align -fno-stack-protector
.PHONY: guest
guest: cross
	$(CLANG) $(ARMFLAGS) -c tests/arm_guest.c -o "$(BUILD)/guest.o"
	$(CLANG) --target=aarch64-none-elf -c tests/arm_start.S -o "$(BUILD)/start.o"
	$(LD_ARM) -T tests/arm_guest.ld --build-id=none "$(BUILD)/start.o" "$(BUILD)/guest.o" "$(BUILD)/w31fat.arm64.o" "$(BUILD)/ram.arm64.o" -o "$(BUILD)/fat-guest.elf"
	timeout 15 $(QEMU_ARM) -M virt -cpu cortex-a57 -m 128 -nographic -nodefaults -serial none -monitor none -semihosting-config enable=on,target=native -kernel "$(BUILD)/fat-guest.elf"
