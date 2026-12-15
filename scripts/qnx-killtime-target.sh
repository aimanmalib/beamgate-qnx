#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Runs ON the QNX target, from the beamgate work folder (sent by scripts/qnx-killtime.sh; QNX sh, no bash).
#   sh qnx-killtime-target.sh OUT_DIR RUNS FILE.scn
# Each run: bg-launch plays FILE.scn (a normal treatment), build/qnx/killtime waits for beam=on,
# kills the interlock process and times the beam drop. Writes OUT_DIR/<i>.{jsonl,err,kerr,time,rc},
# OUT_DIR/pids and OUT_DIR/boot-changed if the target rebooted.
set -u
out=$1; runs=$2; scn=$3
mkdir -p "$out" && rm -f "$out"/*

boot() { pidin info 2>/dev/null | sed -n 's/.*BootTime:\(.*\)$/\1/p'; }
bgpids() { pidin -f an 2>/dev/null | awk '$2 ~ /build\/qnx\/bg-/ {print $1}'; }
ilpid() { pidin -f an 2>/dev/null | awk '$2 ~ /build\/qnx\/bg-interlock/ {print $1}'; }

boot0=$(boot)
pre=" $(bgpids | tr '\n' ' ') "
[ -z "$(ilpid)" ] || { echo "an interlock is already running" >"$out/abort"; exit 0; }
i=1
while [ "$i" -le "$runs" ]; do
  nice sudo -n build/qnx/bg-launch -c config "$scn" >"$out/$i.jsonl" 2>"$out/$i.err" &
  lp=$!
  echo "$lp $i launch" >>"$out/pids"
  ip=""; k=0
  while [ -z "$ip" ] && [ "$k" -lt 500 ]; do ip=$(ilpid); k=$((k + 1)); done
  if [ -n "$ip" ]; then
    echo "interlock $ip" >>"$out/pids"
    build/qnx/killtime "$ip" >"$out/$i.time" 2>"$out/$i.kerr"; echo $? >"$out/$i.rc"
  else
    echo "no interlock" >"$out/$i.kerr"; echo 9 >"$out/$i.rc"
  fi
  wait "$lp"
  i=$((i + 1))
done
for p in $(bgpids); do
  case "$pre" in *" $p "*) ;; *) echo "left $p" >>"$out/pids"; kill "$p" 2>/dev/null ;; esac
done
[ "$(boot)" = "$boot0" ] || echo changed >"$out/boot-changed"
exit 0
