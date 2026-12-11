# Host-side tests for the UI rendering library (src/ui).
#
#   make test     build with ASan/UBSan and run all tests (non-zero exit on failure)
#   make images   render every screen to out/*.pbm and out/*.png (4x upscaled)
#   make venv     optional: create .venv with the zxing-cpp QR decoder (needs network);
#                 when present, `make test` also decodes the rendered QR codes for real
#   make arm      compile the library for Cortex-M4 and print object sizes
#   make clean

ROOT     := ../../..
UI       := $(ROOT)/src/ui
QR       := $(ROOT)/src/third_party/qrcodegen
BUILD    := build
OUT      := out

ifeq ($(origin CC),default)
CC       := gcc
endif
WARN     := -Wall -Wextra -Wshadow -Werror
CFLAGS   := -std=c11 $(WARN) -O1 -g -fno-omit-frame-pointer \
	    -fsanitize=address,undefined -fno-sanitize-recover=all \
	    -I$(UI) -I$(QR)
LDFLAGS  := -fsanitize=address,undefined

LIB_SRC  := $(UI)/fb.c $(UI)/text.c $(UI)/font_small.c $(UI)/seg7.c \
	    $(UI)/ui_qr.c $(UI)/ui.c
QR_SRC   := $(QR)/qrcodegen.c

PYTHON   := $(if $(wildcard .venv/bin/python),.venv/bin/python,python3)

ARM_CC     := arm-none-eabi-gcc
ARM_SIZE   := arm-none-eabi-size
ARM_CFLAGS := -std=c11 -Wall -Wextra -Wshadow -Werror -Os -mcpu=cortex-m4 -mthumb \
	      -mfloat-abi=soft -ffunction-sections -fdata-sections

.PHONY: all test images venv arm clean

all: test

$(BUILD):
	mkdir -p $@

$(OUT):
	mkdir -p $@

# upstream code: see src/third_party/qrcodegen/README.md for -Wno-type-limits
$(BUILD)/qrcodegen.o: $(QR_SRC) | $(BUILD)
	$(CC) $(CFLAGS) -Wno-type-limits -c -o $@ $<

$(BUILD)/test_ui: test_ui.c test_util.h $(LIB_SRC) $(wildcard $(UI)/*.h) $(BUILD)/qrcodegen.o | $(BUILD)
	$(CC) $(CFLAGS) -o $@ test_ui.c $(LIB_SRC) $(LDFLAGS) $(BUILD)/qrcodegen.o

$(BUILD)/dump_screens: dump_screens.c test_util.h $(LIB_SRC) $(wildcard $(UI)/*.h) $(BUILD)/qrcodegen.o | $(BUILD)
	$(CC) $(CFLAGS) -o $@ dump_screens.c $(LIB_SRC) $(LDFLAGS) $(BUILD)/qrcodegen.o

test: $(BUILD)/test_ui $(BUILD)/dump_screens | $(OUT)
	./$(BUILD)/test_ui
	./$(BUILD)/dump_screens $(OUT) > /dev/null
	$(PYTHON) tools/decode_qr.py $(OUT)

images: $(BUILD)/dump_screens | $(OUT)
	./$(BUILD)/dump_screens $(OUT)
	python3 tools/pbm2png.py 4 $(OUT)/*.pbm

venv:
	python3 -m venv .venv
	.venv/bin/pip install zxing-cpp

arm: | $(BUILD)
	mkdir -p $(BUILD)/arm
	for f in $(LIB_SRC); do \
		$(ARM_CC) $(ARM_CFLAGS) -I$(UI) -c $$f -o $(BUILD)/arm/$$(basename $$f .c).o || exit 1; \
	done
	$(ARM_CC) $(ARM_CFLAGS) -Wno-type-limits -c $(QR_SRC) -o $(BUILD)/arm/qrcodegen.o
	$(ARM_SIZE) -t $(BUILD)/arm/*.o

clean:
	rm -rf $(BUILD) $(OUT)
