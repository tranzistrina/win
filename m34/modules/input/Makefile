CC ?= cc
CFLAGS ?= -O2 -std=c17 -Wall -Wextra -Wpedantic -Werror
WIN ?= ../window
BUILD ?= .build
SRC = hid.c hid_win16.c hid_wm.c usb_boot.c $(WIN)/wm.c $(WIN)/raster.c tests/test_hid.c
.PHONY: test sanitize
test:
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -I. -I$(WIN) $(SRC) -o $(BUILD)/test_hid
	$(BUILD)/test_hid
sanitize:
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -I. -I$(WIN) $(SRC) -o $(BUILD)/test_hid_san
	$(BUILD)/test_hid_san
.PHONY: controller controller-sanitize
controller:
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -I. hid.c usb_boot.c xhci_boot.c tests/test_xh.c -o $(BUILD)/test_xh
	$(BUILD)/test_xh
controller-sanitize:
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -I. hid.c usb_boot.c xhci_boot.c tests/test_xh.c -o $(BUILD)/test_xh_san
	$(BUILD)/test_xh_san
