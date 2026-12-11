#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Build natively on the QNX target with its own clang: core, bg-replay and the six processes.
set -euo pipefail
cd "$(dirname "$0")/.."
. scripts/lib-target.sh

bg_ssh "nice make -s qnx 2>&1 | tail -n 60; ls build/qnx/bg-* build/qnx/bin/bg-replay"
