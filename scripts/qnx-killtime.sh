#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Time my own code on the QNX target: from SIGKILL of the interlock process to beam off.
#   scripts/qnx-killtime.sh [RUNS]          (default 30; run scripts/qnx-sync.sh and qnx-build.sh first)
# Builds tools/qnx/killtime.c on the target with its clang, plays scenarios/history/normal-x.scn RUNS
# times and kills the interlock as soon as the beam is on. Writes results/timing/kill-interlock.log
# (raw, one line per run) and results/timing/README.md (summary). The numbers describe beamgate's
# reaction on an emulated CPU. They are not a measurement of QNX and are not compared with any other OS.
# Exit 3 = target identity changed during the run: nothing is written.
set -euo pipefail
cd "$(dirname "$0")/.."
. scripts/lib-target.sh

runs=${1:-30}
scn=scenarios/history/normal-x.scn
sha=$(git rev-parse --short=12 HEAD)
remote_sha=$(bg_ssh 'cat .sha')
[ "$remote_sha" = "$sha" ] || { echo "target has $remote_sha, HEAD is $sha: run scripts/qnx-sync.sh + qnx-build.sh" >&2; exit 2; }
probe_sha=$(git show HEAD:tools/qnx/killtime.c | sha256sum | cut -c1-16)

bg_ssh "mkdir -p tools/qnx && cat > tools/qnx/killtime.c" < <(git show HEAD:tools/qnx/killtime.c)
bg_ssh 'clang -std=c11 -Wall -Wextra -Werror -D_POSIX_C_SOURCE=200809L -O2 tools/qnx/killtime.c -o build/qnx/killtime'

ident() { bg_ssh_raw 'uname -a; pidin info | sed -n "s/.*BootTime:/boot /p"'; }
id0=$(ident)
uname_a=$(head -n 1 <<<"$id0" | awk '{ $2 = "qnx-target"; print }')

tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
bg_ssh "sh -s kt $runs $scn" <scripts/qnx-killtime-target.sh
bg_ssh 'tar -cf - kt && rm -rf kt' | tar -xf - -C "$tmp"
id1=$(ident)
if [ "$id0" != "$id1" ] || [ -e "$tmp/kt/boot-changed" ]; then
  echo "target identity changed during the run: not valid, nothing written" >&2; exit 3
fi
[ ! -e "$tmp/kt/abort" ] || { cat "$tmp/kt/abort" >&2; exit 4; }

mkdir -p results/timing
python3 tools/killtime_report.py "$tmp/kt" "$runs" "$uname_a" "$sha" "$probe_sha" "$scn" results/timing
