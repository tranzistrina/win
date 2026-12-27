CC ?= cc
OUT ?= build
WARN := -std=c11 -g -Wall -Wextra -Wpedantic -Werror
SRC := resapi.c ../ne/ne.c ../win16/memory.c ../win16/local.c ../win16/objects.c ../win16/dispatch.c tests/fixture.c
HDR := resapi.h ../ne/ne.h ../win16/win16.h tests/fixture.h
.PHONY: test sanitize
$(OUT):
	mkdir -p "$@"
$(OUT)/test: $(SRC) $(HDR) tests/test_res.c | $(OUT)
	$(CC) $(WARN) -O2 $(SRC) tests/test_res.c -o "$@"
test: $(OUT)/test
	"$<"
$(OUT)/san: $(SRC) $(HDR) tests/test_res.c | $(OUT)
	$(CC) $(WARN) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -fno-pie -no-pie $(SRC) tests/test_res.c -o "$@"
sanitize: $(OUT)/san
	ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 "$<"
