CC ?= cc
CLANG ?= clang
LD_ARM ?= ld.lld
QEMU_ARM ?= qemu-system-aarch64
PYTHON ?= python3
BUILD ?= build
M ?= ..
I := -I$(M)/app -I$(M)/ne -I$(M)/x86 -I$(M)/win16 -I$(M)/tasking/src -I$(M)/fat/include -I$(M)/fileapi/include -I$(BUILD)
WARN := -std=c11 -Wall -Wextra -Wpedantic -Werror
ARMFLAGS = $(WARN) $(I) -O2 -ffreestanding -fno-builtin -mgeneral-regs-only -mstrict-align -fno-stack-protector
SRC := tests/check.c $(M)/app/app.c $(M)/ne/ne.c $(M)/x86/x86.c $(M)/win16/memory.c $(M)/win16/local.c $(M)/win16/objects.c $(M)/win16/dispatch.c $(M)/tasking/src/task.c $(M)/fat/src/w31fat.c $(M)/fat/examples/ram_device.c $(M)/fileapi/src/w16file.c
.PHONY: test sanitize guest
$(BUILD):
	mkdir -p "$@"
$(BUILD)/fileprobe_data.h: make_fileprobe.py | $(BUILD)
	$(PYTHON) "$<" "$(BUILD)/FILEPROBE.EXE" "$@"
test: $(BUILD)/fileprobe_data.h
	$(CC) $(WARN) $(I) -O2 $(SRC) tests/main.c -o "$(BUILD)/test-fileapp"
	"$(BUILD)/test-fileapp"
sanitize: $(BUILD)/fileprobe_data.h
	$(CC) $(WARN) $(I) -O1 -g -fno-omit-frame-pointer -fno-pie -no-pie -fsanitize=address,undefined $(SRC) tests/main.c -o "$(BUILD)/san-fileapp"
	ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$(BUILD)/san-fileapp"
guest: $(BUILD)/fileprobe_data.h
	$(CLANG) --target=aarch64-none-elf -c $(M)/fat/tests/arm_start.S -o "$(BUILD)/start.o"
	set -eu; for s in $(SRC) tests/arm.c $(M)/integration/tests/a64_runtime.c; do $(CLANG) --target=aarch64-none-elf $(ARMFLAGS) -c "$$s" -o "$(BUILD)/$$(basename "$$s" .c).guest.o"; done
	$(LD_ARM) --no-undefined -T $(M)/fat/tests/arm_guest.ld --build-id=none "$(BUILD)/start.o" "$(BUILD)"/*.guest.o -o "$(BUILD)/fileapp-guest.elf"
	test -z "$$(nm -u "$(BUILD)/fileapp-guest.elf")"
	timeout 15 $(QEMU_ARM) -M virt -cpu cortex-a57 -m 128 -nographic -nodefaults -serial none -monitor none -semihosting-config enable=on,target=native -kernel "$(BUILD)/fileapp-guest.elf"
