# SPDX-License-Identifier: Apache-2.0
# beamgate-qnx build.
#   make host   portable core + host tests with the host C compiler (Linux, gcc)
#   make check  host build, then run every C test binary
#   make qnx    run ON a QNX 8.0 target: core + QNX process layer with the native clang
#   make clean

HOST_CC  ?= gcc
QNX_CC   ?= clang
CSTD     := -std=c11
WARN     := -Wall -Wextra -Werror -Wpedantic
CPPFLAGS := -Iinclude -D_POSIX_C_SOURCE=200809L
CFLAGS   ?= -O2 -g

CORE_SRC := $(sort $(wildcard src/core/*.c))
QNX_SRC  := $(sort $(wildcard src/qnx/*.c))
TEST_SRC := $(sort $(wildcard tests/c/test_*.c))

HOST_DIR := build/host
QNX_DIR  := build/qnx

HOST_CORE_OBJ := $(CORE_SRC:src/core/%.c=$(HOST_DIR)/core/%.o)
HOST_QNX_OBJ  := $(QNX_SRC:src/qnx/%.c=$(HOST_DIR)/qnx/%.o)
HOST_TESTS    := $(TEST_SRC:tests/c/%.c=$(HOST_DIR)/tests/%)
QNX_CORE_OBJ  := $(CORE_SRC:src/core/%.c=$(QNX_DIR)/core/%.o)
QNX_OBJ       := $(QNX_SRC:src/qnx/%.c=$(QNX_DIR)/qnx/%.o)

.PHONY: all host check qnx clean
all: host

host: $(HOST_DIR)/libbgcore.a $(HOST_QNX_OBJ) $(HOST_TESTS)

$(HOST_DIR)/core/%.o: src/core/%.c $(wildcard include/beamgate/*.h)
	@mkdir -p $(@D)
	$(HOST_CC) $(CSTD) $(WARN) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

# The QNX layer is compiled on the host too: it must reduce to an empty unit there.
$(HOST_DIR)/qnx/%.o: src/qnx/%.c $(wildcard include/beamgate/*.h)
	@mkdir -p $(@D)
	$(HOST_CC) $(CSTD) $(WARN) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(HOST_DIR)/libbgcore.a: $(HOST_CORE_OBJ)
	@mkdir -p $(@D)
	ar rcs $@ $^

$(HOST_DIR)/tests/%: tests/c/%.c tests/c/check.h $(HOST_DIR)/libbgcore.a
	@mkdir -p $(@D)
	$(HOST_CC) $(CSTD) $(WARN) $(CPPFLAGS) $(CFLAGS) $< $(HOST_DIR)/libbgcore.a -o $@

check: host
	@set -e; for t in $(HOST_TESTS); do $$t; done

qnx: $(QNX_DIR)/libbgcore.a $(QNX_OBJ)

$(QNX_DIR)/core/%.o: src/core/%.c $(wildcard include/beamgate/*.h)
	@mkdir -p $(@D)
	$(QNX_CC) $(CSTD) $(WARN) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(QNX_DIR)/qnx/%.o: src/qnx/%.c $(wildcard include/beamgate/*.h)
	@mkdir -p $(@D)
	$(QNX_CC) $(CSTD) $(WARN) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(QNX_DIR)/libbgcore.a: $(QNX_CORE_OBJ)
	@mkdir -p $(@D)
	ar rcs $@ $^

clean:
	rm -rf build
