# dsp56800ex-sogi: SOGI with per-sample coefficient update in Q31, C and
# 56800EX assembly (see README.md).
#   make host-test    accuracy against double precision (gcc, any PC)
#   make              build/board_test.bin for the MC56F83000-EVK
#   make board-test   run it on the board: C vs asm bit for bit, board vs
#                     host checksum, cycles per sample
# The board build needs a built dsp56800ex-open-toolchain next to this
# directory (or TOOLCHAIN=...).

TOOLCHAIN ?= ../dsp56800ex-open-toolchain
LLVM    ?= $(firstword $(wildcard $(abspath $(TOOLCHAIN)/bin)) $(abspath $(TOOLCHAIN)/../llvm-build/bin))
PYTHON  ?= python3
HOSTCC  ?= gcc
CC      := $(LLVM)/clang --target=dsc -O2 -g -ffreestanding -fno-builtin -I$(TOOLCHAIN)/include -Isrc
AS      := $(PYTHON) $(TOOLCHAIN)/tools/dsc-as

all: build/board_test.bin

build/%.s: src/%.c src/sogi.h src/sogi_float.h | build
	$(CC) -S $< -o $@

build/board_test.s: test/board_test.c src/sogi.h src/sogi_float.h | build
	$(CC) -S $< -o $@

RUNTIME := $(addprefix $(TOOLCHAIN)/runtime/,$(shell $(MAKE) -s -C $(TOOLCHAIN)/runtime list))

$(RUNTIME):
	$(MAKE) -C $(TOOLCHAIN)/runtime

build/board_test.bin: build/board_test.s build/sogi.s build/sogi_float.s build/board.s src/sogi_dsc.asm $(RUNTIME) | build
	$(AS) -o $@ -l build/board_test.lst $(TOOLCHAIN)/runtime/crt0.asm build/board_test.s \
	    build/sogi.s build/sogi_float.s src/sogi_dsc.asm build/board.s $(addprefix -L ,$(RUNTIME))

build/host_test: test/host_test.c src/sogi.c src/sogi.h src/sogi_float.c src/sogi_float.h | build
	$(HOSTCC) -std=c11 -O2 -Wall -Wextra -ffp-contract=off -Isrc test/host_test.c src/sogi.c src/sogi_float.c -lm -o $@

build/board_test_host: test/board_test.c src/sogi.c src/sogi_float.c src/sogi.h src/sogi_float.h | build
	$(HOSTCC) -std=c11 -O2 -Wall -Wextra -ffp-contract=off -DHOST -Isrc test/board_test.c src/sogi.c src/sogi_float.c -o $@

host-test: build/host_test build/board_test_host
	build/host_test
	build/board_test_host

board-test: build/board_test.bin build/board_test_host
	$(PYTHON) tools/board_run.py $(TOOLCHAIN) build/board_test.bin build/board_test.lst \
	    $$(build/board_test_host | sed -n 's/^checksum //p') \
	    $$(build/board_test_host | sed -n 's/^float checksum //p')

build:
	mkdir -p $@

clean:
	rm -rf build

.PHONY: all host-test board-test clean
