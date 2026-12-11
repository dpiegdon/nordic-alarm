# Host unit tests for src/buttons. Usage: make test
SRC_DIR := ../../../src/buttons
CC ?= gcc
CFLAGS := -std=c11 -Wall -Wextra -Wshadow -Werror -g -O1 \
	-fsanitize=address,undefined -fno-sanitize-recover=all -I$(SRC_DIR)
SRCS := test_buttons.c $(SRC_DIR)/btn_fsm.c $(SRC_DIR)/debounce.c
HDRS := $(SRC_DIR)/btn_fsm.h $(SRC_DIR)/debounce.h

.PHONY: test arm clean

test: test_buttons
	./test_buttons

test_buttons: $(SRCS) $(HDRS)
	$(CC) $(CFLAGS) -o $@ $(SRCS)

# cross-compile check for the target (objects only)
arm:
	arm-none-eabi-gcc -std=c11 -Wall -Wextra -Wshadow -Werror -Os \
		-mcpu=cortex-m4 -mthumb -c $(SRC_DIR)/btn_fsm.c -o btn_fsm.arm.o
	arm-none-eabi-gcc -std=c11 -Wall -Wextra -Wshadow -Werror -Os \
		-mcpu=cortex-m4 -mthumb -c $(SRC_DIR)/debounce.c -o debounce.arm.o
	arm-none-eabi-size btn_fsm.arm.o debounce.arm.o

clean:
	rm -f test_buttons *.o
