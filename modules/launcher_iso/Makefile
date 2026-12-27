CC ?= cc
CLANG ?= clang
LD_ARM ?= ld.lld
QEMU_ARM ?= qemu-system-aarch64
PYTHON ?= python3
BUILD ?= build
M ?= ..
I := -I. -I$(M)/iso9660 -I$(M)/launcher/src -I$(M)/app -I$(M)/ne -I$(M)/x86 -I$(M)/win16 -I$(M)/tasking/src -I$(M)/fat/include -I$(M)/integration/tests
WARN := -std=c11 -Wall -Wextra -Wpedantic -Werror
ARMFLAGS = $(WARN) $(I) -O2 -ffreestanding -fno-builtin -mgeneral-regs-only -mstrict-align -fno-stack-protector
SRC := launcher_iso.c tests/probe.c $(M)/iso9660/iso9660.c $(M)/launcher/src/launcher.c $(M)/app/app.c $(M)/ne/ne.c $(M)/x86/x86.c $(M)/win16/memory.c $(M)/win16/local.c $(M)/win16/objects.c $(M)/win16/dispatch.c $(M)/tasking/src/task.c $(M)/fat/src/w31fat.c
.PHONY: test sanitize guest
$(BUILD)/fixture.iso:
	mkdir -p "$(BUILD)/media/APPS"
	$(PYTHON) "$(M)/ne/examples/make_probe.py" "$(BUILD)/media/APPS/PROBE.EXE"
	printf 'not executable' > "$(BUILD)/media/APPS/README.TXT"
	xorriso -as mkisofs -iso-level 1 -o "$@" "$(BUILD)/media"
test: $(BUILD)/fixture.iso
	$(CC) $(WARN) $(I) -O2 $(SRC) tests/host.c -o "$(BUILD)/test"
	"$(BUILD)/test" "$(BUILD)/fixture.iso"
sanitize: $(BUILD)/fixture.iso
	$(CC) $(WARN) $(I) -O1 -g -fno-omit-frame-pointer -fno-pie -no-pie -fsanitize=address,undefined $(SRC) tests/host.c -o "$(BUILD)/san"
	ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$(BUILD)/san" "$(BUILD)/fixture.iso"
guest: $(BUILD)/fixture.iso
	mkdir -p "$(BUILD)/arm"
	$(CLANG) --target=aarch64-none-elf -c $(M)/integration/tests/a64_entry.S -o "$(BUILD)/arm/entry.o"
	set -eu; for s in $(SRC) $(M)/iso9660/tests/virtio_probe.c $(M)/integration/tests/a64_runtime.c; do $(CLANG) --target=aarch64-none-elf $(ARMFLAGS) -c "$$s" -o "$(BUILD)/arm/$$(basename "$$s" .c).o"; done
	$(LD_ARM) --no-undefined -T $(M)/integration/tests/a64_probe.ld --build-id=none "$(BUILD)/arm/"*.o -o "$(BUILD)/launcher-iso.elf"
	test -z "$$(nm -u "$(BUILD)/launcher-iso.elf")"
	timeout 20 $(QEMU_ARM) -M virt -cpu cortex-a57 -m 128M -nodefaults -display none -serial none -monitor none -semihosting-config enable=on,target=native -global virtio-mmio.force-legacy=false -drive "if=none,file=$(BUILD)/fixture.iso,format=raw,readonly=on,id=iso" -device virtio-blk-device,drive=iso -kernel "$(BUILD)/launcher-iso.elf"
