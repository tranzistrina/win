CC ?= cc
PYTHON ?= python3
DESK ?= ../m3-baseline/inh-Desk-M2.3-arm64
M := $(DESK)/modules
B := build
UUID := 39332438-2dc0-4e49-8727-df53123eabc1
WARN := -std=c11 -Wall -Wextra -Wpedantic -Werror
SRC := persist.c tests/fat_transaction.c $(M)/fat/w31fat.c $(M)/fat/ram_device.c $(M)/app/app.c $(M)/ne/ne.c $(M)/x86/x86.c $(M)/win16/memory.c $(M)/win16/local.c $(M)/win16/objects.c $(M)/win16/dispatch.c $(M)/tasking/task.c $(M)/fileapi/w16file.c
I := -I. -Itests -I$(B) -I$(M)/fat -I$(M)/app -I$(M)/ne -I$(M)/x86 -I$(M)/win16 -I$(M)/tasking -I$(M)/fileapi
.PHONY: test sanitize guest
$(B):
	mkdir -p "$@"
$(B)/base.img: make_disk.py | $(B)
	$(PYTHON) "$<" "$@" --uuid "$(UUID)"
$(B)/fileprobe_data.h: $(DESK)/tools/make_fileprobe.py | $(B)
	$(PYTHON) "$<" "$(B)/FILEPROB.EXE" "$@"
$(B)/test: $(B)/fileprobe_data.h $(SRC) tests/test.c persist.h tests/common.h | $(B)
	$(CC) $(WARN) $(I) -O2 $(SRC) tests/test.c -o "$@"
$(B)/test-san: $(B)/fileprobe_data.h $(SRC) tests/test.c persist.h tests/common.h | $(B)
	$(CC) $(WARN) $(I) -O1 -g -fno-omit-frame-pointer -fno-pie -no-pie -fsanitize=address,undefined -fno-sanitize-recover=all $(SRC) tests/test.c -o "$@"
test: $(B)/base.img $(B)/test
	$(B)/test $(B)/base.img
sanitize: $(B)/base.img $(B)/test-san
	ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 $(B)/test-san $(B)/base.img
guest: $(B)/base.img $(B)/fileprobe_data.h
	sh tests/guest.sh "$(DESK)"
