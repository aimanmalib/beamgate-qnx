#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Serve the repository root on this machine only, so the replay dashboard can read results/.
# Open http://127.0.0.1:${PORT:-8000}/ui/ in a browser. Ctrl+C stops it.
set -euo pipefail
cd "$(dirname "$0")/.."
port="${PORT:-8000}"
echo "beamgate replay: http://127.0.0.1:${port}/ui/"
exec python3 -m http.server "$port" --bind 127.0.0.1
