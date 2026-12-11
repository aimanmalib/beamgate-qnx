#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Runs ON the QNX target, from the beamgate work folder (sent by scripts/qnx-run.sh; QNX sh, no bash).
#   sh qnx-target-run.sh OUT_DIR FILE.scn...
# For every scenario: the beamgate process design (bg-launch, the only command run with sudo -n)
# and the monolith (bg-replay --design legacy, unprivileged). It records the pid of every launch
# and, at the end, kills only bg-* processes that were not there before it started.
# Writes OUT_DIR/<name>-<design>.{jsonl,err,rc}, OUT_DIR/pids, OUT_DIR/boot-changed if the target rebooted.
set -u
out=$1; shift
mkdir -p "$out" && rm -f "$out"/*

boot() { pidin info 2>/dev/null | sed -n 's/.*BootTime:\(.*\)$/\1/p'; }
bgpids() { pidin -f an 2>/dev/null | awk '$2 ~ /build\/qnx\/bg-/ {print $1}'; }

boot0=$(boot)
pre=" $(bgpids | tr '\n' ' ') "
for s in "$@"; do
  n=$(basename "$s" .scn)
  nice sudo -n build/qnx/bg-launch -c config "$s" >"$out/$n-beamgate.jsonl" 2>"$out/$n-beamgate.err" &
  lp=$!
  echo "$lp $n beamgate" >>"$out/pids"
  wait "$lp"; echo $? >"$out/$n-beamgate.rc"
  nice build/qnx/bin/bg-replay --design legacy --config config "$s" \
    >"$out/$n-legacy.jsonl" 2>"$out/$n-legacy.err"
  echo $? >"$out/$n-legacy.rc"
done
for p in $(bgpids); do
  case "$pre" in *" $p "*) ;; *) echo "left $p" >>"$out/pids"; kill "$p" 2>/dev/null ;; esac
done
[ "$(boot)" = "$boot0" ] || echo changed >"$out/boot-changed"
exit 0
