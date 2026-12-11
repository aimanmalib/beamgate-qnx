# SPDX-License-Identifier: Apache-2.0
# beamgate-qnx build.
#   make host   portable core, scenario player (bin/bg-replay) + host tests with the host C compiler
#   make check  host build, then run every C test binary
#   make qnx    run ON a QNX 8.0 target: core, bin/bg-replay and the QNX processes
#               build/qnx/bg-{launch,hw,interlock,verify,console,dose} with the native clang
#   make clean

HOST_CC  ?= gcc
QNX_CC   ?= clang
CSTD     := -std=c11
WARN     := -Wall -Wextra -Werror -Wpedantic
CPPFLAGS := -Iinclude -D_POSIX_C_SOURCE=200809L
CFLAGS   ?= -O2 -g

CORE_SRC := $(sort $(wildcard src/core/*.c))
SIM_SRC  := $(sort $(wildcard src/sim/*.c src/legacy/*.c))
QNX_SRC  := $(sort $(wildcard src/qnx/*.c))
TOOL_SRC := $(sort $(wildcard src/tools/*.c))
TEST_SRC := $(sort $(wildcard tests/c/test_*.c))

HOST_DIR := build/host
QNX_DIR  := build/qnx

HOST_CORE_OBJ := $(CORE_SRC:src/core/%.c=$(HOST_DIR)/core/%.o)
HOST_SIM_OBJ  := $(SIM_SRC:src/%.c=$(HOST_DIR)/%.o)
HOST_QNX_OBJ  := $(QNX_SRC:src/qnx/%.c=$(HOST_DIR)/qnx/%.o)
# src/tools/bg_replay.c -> bin/bg-replay
TOOL_NAMES    := $(subst _,-,$(TOOL_SRC:src/tools/%.c=%))
HOST_TOOLS    := $(TOOL_NAMES:%=$(HOST_DIR)/bin/%)
QNX_TOOLS     := $(TOOL_NAMES:%=$(QNX_DIR)/bin/%)
HOST_TESTS    := $(TEST_SRC:tests/c/%.c=$(HOST_DIR)/tests/%)
QNX_CORE_OBJ  := $(CORE_SRC:src/core/%.c=$(QNX_DIR)/core/%.o)
QNX_SIM_OBJ   := $(SIM_SRC:src/%.c=$(QNX_DIR)/%.o)
# src/qnx/bg_<name>.c is a process (build/qnx/bg-<name>); every other file there is shared.
QNX_MAIN      := $(filter src/qnx/bg_%.c,$(QNX_SRC))
QNX_LIB_OBJ   := $(patsubst src/qnx/%.c,$(QNX_DIR)/qnx/%.o,$(filter-out $(QNX_MAIN),$(QNX_SRC)))
QNX_PROCS     := $(QNX_MAIN:src/qnx/bg_%.c=$(QNX_DIR)/bg-%)

.PHONY: all host check qnx clean
all: host

host: $(HOST_DIR)/libbgcore.a $(HOST_QNX_OBJ) $(HOST_TESTS) $(HOST_TOOLS)

$(HOST_DIR)/core/%.o: src/core/%.c $(wildcard include/beamgate/*.h)
	@mkdir -p $(@D)
	$(HOST_CC) $(CSTD) $(WARN) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

# The QNX layer is compiled on the host too: it must reduce to an empty unit there.
$(HOST_DIR)/qnx/%.o: src/qnx/%.c $(wildcard include/beamgate/*.h src/qnx/*.h)
	@mkdir -p $(@D)
	$(HOST_CC) $(CSTD) $(WARN) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(HOST_DIR)/libbgcore.a: $(HOST_CORE_OBJ)
	@mkdir -p $(@D)
	ar rcs $@ $^

# Scenario player: both designs (src/legacy, src/sim) on top of the core. Portable.
$(HOST_DIR)/%.o: src/%.c $(wildcard include/beamgate/*.h)
	@mkdir -p $(@D)
	$(HOST_CC) $(CSTD) $(WARN) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(HOST_DIR)/libbgsim.a: $(HOST_SIM_OBJ)
	@mkdir -p $(@D)
	ar rcs $@ $^

$(HOST_DIR)/bin/%: $(HOST_DIR)/libbgsim.a $(HOST_DIR)/libbgcore.a $(TOOL_SRC)
	@mkdir -p $(@D)
	$(HOST_CC) $(CSTD) $(WARN) $(CPPFLAGS) $(CFLAGS) src/tools/$(subst -,_,$*).c $(HOST_DIR)/libbgsim.a $(HOST_DIR)/libbgcore.a -o $@

$(HOST_DIR)/tests/%: tests/c/%.c tests/c/check.h $(HOST_DIR)/libbgcore.a
	@mkdir -p $(@D)
	$(HOST_CC) $(CSTD) $(WARN) $(CPPFLAGS) $(CFLAGS) $< $(HOST_DIR)/libbgcore.a -o $@

check: host
	@set -e; for t in $(HOST_TESTS); do $$t; done

qnx: $(QNX_DIR)/libbgcore.a $(QNX_TOOLS) $(QNX_PROCS)

$(QNX_DIR)/core/%.o: src/core/%.c $(wildcard include/beamgate/*.h)
	@mkdir -p $(@D)
	$(QNX_CC) $(CSTD) $(WARN) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

# The process layer uses QNX extensions (message passing, resource managers):
# _QNX_SOURCE makes them visible next to the strict POSIX level of the core.
$(QNX_DIR)/qnx/%.o: src/qnx/%.c $(wildcard include/beamgate/*.h src/qnx/*.h)
	@mkdir -p $(@D)
	$(QNX_CC) $(CSTD) $(WARN) $(CPPFLAGS) -D_QNX_SOURCE $(CFLAGS) -c $< -o $@

$(QNX_DIR)/libbgqnx.a: $(QNX_LIB_OBJ)
	@mkdir -p $(@D)
	ar rcs $@ $^

$(QNX_DIR)/bg-%: $(QNX_DIR)/qnx/bg_%.o $(QNX_DIR)/libbgqnx.a $(QNX_DIR)/libbgsim.a $(QNX_DIR)/libbgcore.a
	$(QNX_CC) $(CFLAGS) $^ -o $@

$(QNX_DIR)/libbgcore.a: $(QNX_CORE_OBJ)
	@mkdir -p $(@D)
	ar rcs $@ $^

$(QNX_DIR)/%.o: src/%.c $(wildcard include/beamgate/*.h)
	@mkdir -p $(@D)
	$(QNX_CC) $(CSTD) $(WARN) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(QNX_DIR)/libbgsim.a: $(QNX_SIM_OBJ)
	@mkdir -p $(@D)
	ar rcs $@ $^

$(QNX_DIR)/bin/%: $(QNX_DIR)/libbgsim.a $(QNX_DIR)/libbgcore.a $(TOOL_SRC)
	@mkdir -p $(@D)
	$(QNX_CC) $(CSTD) $(WARN) $(CPPFLAGS) $(CFLAGS) src/tools/$(subst -,_,$*).c $(QNX_DIR)/libbgsim.a $(QNX_DIR)/libbgcore.a -o $@

clean:
	rm -rf build
