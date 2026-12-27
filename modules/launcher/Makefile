CC ?= cc
CLANG ?= clang
LD_ARM ?= ld.lld
QEMU_ARM ?= qemu-system-aarch64
PYTHON ?= python3
BUILD ?= build
M ?= ..
I := -Isrc -I$(M)/app -I$(M)/ne -I$(M)/x86 -I$(M)/win16 -I$(M)/tasking/src -I$(M)/fat/include -I$(M)/fileapi/include -I$(BUILD)
WARN := -std=c11 -Wall -Wextra -Wpedantic -Werror
ARMFLAGS = $(WARN) $(I) -O2 -ffreestanding -fno-builtin -mgeneral-regs-only -mstrict-align -fno-stack-protector
SRC := src/launcher.c tests/check.c $(M)/app/app.c $(M)/ne/ne.c $(M)/x86/x86.c $(M)/win16/memory.c $(M)/win16/local.c $(M)/win16/objects.c $(M)/win16/dispatch.c $(M)/tasking/src/task.c $(M)/fat/src/w31fat.c $(M)/fat/examples/ram_device.c $(M)/fileapi/src/w16file.c
.PHONY: test sanitize guest
$(BUILD):
	mkdir -p "$@"
$(BUILD)/fileprobe_data.h: $(M)/app-filetest/make_fileprobe.py | $(BUILD)
	$(PYTHON) "$<" "$(BUILD)/FILEPROB.EXE" "$@"
$(BUILD)/probe_data.h: $(M)/ne/examples/make_probe.py | $(BUILD)
	$(PYTHON) "$<" "$(BUILD)/PROBE.EXE"
	$(PYTHON) -c 'from pathlib import Path; b=Path("$(BUILD)/PROBE.EXE").read_bytes(); Path("$@").write_text("static const uint8_t probe_data[]={"+",".join(str(x) for x in b)+"};\n")'
test: $(BUILD)/fileprobe_data.h $(BUILD)/probe_data.h
	$(CC) $(WARN) $(I) -O2 $(SRC) tests/main.c -o "$(BUILD)/test-launcher"
	"$(BUILD)/test-launcher"
sanitize: $(BUILD)/fileprobe_data.h $(BUILD)/probe_data.h
	$(CC) $(WARN) $(I) -O1 -g -fno-omit-frame-pointer -fno-pie -no-pie -fsanitize=address,undefined $(SRC) tests/main.c -o "$(BUILD)/san-launcher"
	ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$(BUILD)/san-launcher"
guest: $(BUILD)/fileprobe_data.h $(BUILD)/probe_data.h
	$(CLANG) --target=aarch64-none-elf -c $(M)/fat/tests/arm_start.S -o "$(BUILD)/start.o"
	set -eu; for s in $(SRC) tests/arm.c $(M)/integration/tests/a64_runtime.c; do $(CLANG) --target=aarch64-none-elf $(ARMFLAGS) -c "$$s" -o "$(BUILD)/$$(basename "$$s" .c).guest.o"; done
	$(LD_ARM) --no-undefined -T $(M)/fat/tests/arm_guest.ld --build-id=none "$(BUILD)/start.o" "$(BUILD)"/*.guest.o -o "$(BUILD)/launcher-guest.elf"
	test -z "$$(nm -u "$(BUILD)/launcher-guest.elf")"
	timeout 15 $(QEMU_ARM) -M virt -cpu cortex-a57 -m 128 -nographic -nodefaults -serial none -monitor none -semihosting-config enable=on,target=native -kernel "$(BUILD)/launcher-guest.elf"
