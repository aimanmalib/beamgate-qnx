#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Regenerate README terminal images from real runs on this host. No timing figures are kept.
set -euo pipefail
cd "$(dirname "$0")/.."

tmp=$(mktemp); trap 'rm -f "$tmp"' EXIT
make -s host
python3 -m unittest discover -s tests -t . -v 2>&1 \
  | sed -E 's/ \(tests\.[^)]*\)//; s/^(Ran [0-9]+ tests?) in [0-9.]+s$/\1/' >"$tmp"
python3 tools/term_svg.py --title "host tests (Linux, gcc, C11)" \
  --command "python3 -m unittest discover -s tests -t . -v" "$tmp" docs/media/host-gate.svg

build/host/bin/bg-replay --quiet scenarios/history/*.scn >"$tmp" 2>&1
python3 tools/term_svg.py --title "history scenarios on both designs (host)" \
  --command "build/host/bin/bg-replay --quiet scenarios/history/*.scn" "$tmp" docs/media/replay-history.svg
