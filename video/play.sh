#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Plays a steps file (video/steps.txt) for the demo's terminal take: types each command after a
# prompt and really runs it. "@mark NAME" appends "NAME SECONDS" (time since the start of the take)
# to $MARKS so the video cuts on real points of the take, not on guesses.
set -u
steps=${1:?usage: video/play.sh STEPS}
type_s=${VIDEO_TYPE_S:-0.02}
marks=${MARKS:-/dev/null}
t0=$(date +%s%N)

since() { echo $(( ($(date +%s%N) - t0) / 1000000 )) | awk '{ printf "%.3f", $1 / 1000 }'; }
prompt() { printf '\033[38;2;236;188;92mbeamgate-qnx\033[0m $ '; }

while IFS= read -r line || [ -n "$line" ]; do
  case "$line" in
    ''|'#'*) continue ;;
    '@pause '*) sleep "${line#@pause }" ;;
    '@mark '*) echo "${line#@mark } $(since)" >>"$marks" ;;
    '@note '*) printf '\033[38;2;122;142;154m# %s\033[0m\n' "${line#@note }"; sleep 1.2 ;;
    *)
      prompt; sleep 0.3
      for ((i = 0; i < ${#line}; i++)); do printf '%s' "${line:i:1}"; sleep "$type_s"; done
      printf '\n'
      BEAMGATE_COLOR=1 bash -c "$line" 2>&1 </dev/null
      printf '\n'; sleep 1 ;;
  esac
done <"$steps"
