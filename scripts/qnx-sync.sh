#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Copy the committed tree (git archive HEAD) to the QNX target work folder. Uncommitted edits are not sent.
set -euo pipefail
cd "$(dirname "$0")/.."
. scripts/lib-target.sh

sha=$(git rev-parse --short=12 HEAD)
bg_ssh_raw "mkdir -p $BG_DIR && cd $BG_DIR && rm -rf src include config scenarios tests Makefile"
git archive --format=tar HEAD Makefile src include config scenarios | bg_ssh "tar -xmf - && echo $sha > .sha"
echo "synced $sha to $BG_HOST:$BG_DIR"
