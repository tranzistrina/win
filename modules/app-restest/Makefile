CC ?= cc
OUT ?= build
M := ..
INC := -I$(OUT) -I$(M)/app -I$(M)/resapi -I$(M)/ne -I$(M)/x86 -I$(M)/win16 -I$(M)/tasking/src
SRC := tests/test_app_res.c $(M)/app/app.c $(M)/resapi/resapi.c $(M)/ne/ne.c $(M)/x86/x86.c $(M)/win16/memory.c $(M)/win16/local.c $(M)/win16/objects.c $(M)/win16/dispatch.c $(M)/tasking/src/task.c
WARN := -std=c11 -g -Wall -Wextra -Wpedantic -Werror
.PHONY: test sanitize
$(OUT)/fixtures.h: tests/gen.py
	python3 tests/gen.py "$(OUT)"
$(OUT)/test: $(SRC) $(OUT)/fixtures.h
	$(CC) $(WARN) -O2 $(INC) $(SRC) -o "$@"
test: $(OUT)/test
	"$<"
$(OUT)/san: $(SRC) $(OUT)/fixtures.h
	$(CC) $(WARN) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -fno-pie -no-pie $(INC) $(SRC) -o "$@"
sanitize: $(OUT)/san
	ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 "$<"
