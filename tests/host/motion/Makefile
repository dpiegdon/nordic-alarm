# Host tests for the motion/tap detector (src/motion).
#
#   make test    build with ASan/UBSan and run (non-zero exit on failure)
#   make clean

ROOT   := ../../..
CC     ?= gcc
CFLAGS := -std=c11 -Wall -Wextra -Wshadow -Werror -O1 -g -fsanitize=address,undefined \
	  -fno-sanitize-recover=all -I$(ROOT)/src/motion

.PHONY: test clean

test: test_motion
	./test_motion

test_motion: test_motion.c $(ROOT)/src/motion/motion_detect.c $(ROOT)/src/motion/motion_detect.h
	$(CC) $(CFLAGS) -o $@ test_motion.c $(ROOT)/src/motion/motion_detect.c -lm

clean:
	rm -f test_motion
