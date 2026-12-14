#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Local quality gate: run before every commit. Host only; needs no network and no QNX target.
set -euo pipefail
cd "$(dirname "$0")/.."

for f in scripts/*.sh; do bash -n "$f"; done
make -s host
python3 tools/pages_site.py --check
python3 -m unittest discover -s tests -t . -v 2>&1 | tail -n 5
