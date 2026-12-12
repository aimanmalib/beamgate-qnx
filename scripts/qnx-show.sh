#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Play scenarios on a real QNX 8.0 target and print what happened, without writing results/.
#   scripts/qnx-show.sh [--design beamgate|legacy|both] FILE.scn...   (after qnx-sync.sh + qnx-build.sh)
# Same target-side runner as scripts/qnx-run.sh (it records the pids it starts and kills only
# those), so the demo shows the real run. Exit 3 = the target rebooted during the run.
set -euo pipefail
cd "$(dirname "$0")/.."
. scripts/lib-target.sh

design=both
if [ "${1:-}" = "--design" ]; then design=$2; shift 2; fi
case "$design" in beamgate|legacy|both) ;; *) echo "qnx-show: unknown design $design" >&2; exit 2 ;; esac
[ $# -gt 0 ] || { echo "usage: scripts/qnx-show.sh [--design beamgate|legacy|both] FILE.scn..." >&2; exit 2; }

sha=$(git rev-parse --short=12 HEAD)
[ "$(bg_ssh 'cat .sha')" = "$sha" ] || { echo "target is not at HEAD $sha: run scripts/qnx-sync.sh + qnx-build.sh" >&2; exit 2; }

ident() { bg_ssh_raw 'uname -a; pidin info | sed -n "s/.*BootTime:/boot /p"'; }
id0=$(ident)
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
bg_ssh "sh -s show $*" <scripts/qnx-target-run.sh
bg_ssh 'tar -cf - show && rm -rf show' | tar -xf - -C "$tmp"
if [ "$id0" != "$(ident)" ] || [ -e "$tmp/show/boot-changed" ]; then
  echo "target identity changed during the run: not valid" >&2; exit 3
fi

color=; [ -t 1 ] || [ -n "${BEAMGATE_COLOR:-}" ] && color=--color
head -n 1 <<<"$id0" | awk '{ $2 = "qnx-target"; print "# " $0 }'
files=()
for s in "$@"; do
  n=$(basename "$s" .scn)
  case "$design" in both) files+=("$tmp/show/$n-legacy.jsonl" "$tmp/show/$n-beamgate.jsonl") ;;
                    *) files+=("$tmp/show/$n-$design.jsonl") ;; esac
done
python3 tools/show_events.py $color "${files[@]}"
echo "# processes left after the run and killed by pid: $(grep -c '^left ' "$tmp/show/pids" || true)"
