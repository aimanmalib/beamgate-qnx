#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Records the demo video's terminal take against a real QNX 8.0 target.
#   video/record.sh SSH_CONFIG [OUT_DIR]
# SSH_CONFIG must define the host alias qnx-target. The take runs in a throwaway copy of HEAD
# (a fresh clone), after scripts/qnx-sync.sh + qnx-build.sh have put HEAD on the target.
# Output: OUT_DIR/term.cast (asciinema v2) and OUT_DIR/marks.txt. Needs asciinema.
set -eu
cfg=$(cd "$(dirname "${1:?usage: video/record.sh SSH_CONFIG [OUT_DIR]}")" && pwd)/$(basename "$1")
repo=$(cd "$(dirname "$0")/.." && pwd)
out=${2:-$repo/video/work}
mkdir -p "$out"; out=$(cd "$out" && pwd)
command -v asciinema >/dev/null || { echo "record.sh: asciinema is not on PATH" >&2; exit 2; }

tmpd=$(mktemp -d); trap 'rm -rf "$tmpd"' EXIT
git clone -q --no-local "$repo" "$tmpd/repo"   # a clean copy of HEAD with its real sha
work=$tmpd/repo
rm -f "$out/marks.txt"
cd "$work"
BEAMGATE_SSH_CONFIG="$cfg" BEAMGATE_HOST=qnx-target MARKS="$out/marks.txt" \
  asciinema rec --overwrite -q --cols "${VIDEO_COLS:-100}" --rows "${VIDEO_ROWS:-28}" \
  -c "bash video/play.sh video/steps.txt" "$out/term.cast"
echo "record.sh: $out/term.cast"
