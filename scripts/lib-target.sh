#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Shared settings for the scripts that talk to a QNX 8.0 target over SSH. Sourced, not run.
#   BEAMGATE_HOST        ssh host alias of the target            (default: qnx-target)
#   BEAMGATE_SSH_CONFIG  ssh config file holding that alias       (default: ssh's own default)
#   BEAMGATE_DIR         work folder on the target                (default: beamgate, under the login home)
# A non-interactive SSH command on the QNX quick-start image starts with a short PATH,
# so every remote command sets its own.

BG_HOST=${BEAMGATE_HOST:-qnx-target}
BG_DIR=${BEAMGATE_DIR:-beamgate}
BG_PATH=/usr/bin:/usr/sbin:/bin:/sbin:/proc/boot:/system/bin
BG_SSH=(ssh -o BatchMode=yes)
if [ -n "${BEAMGATE_SSH_CONFIG:-}" ]; then BG_SSH+=(-F "$BEAMGATE_SSH_CONFIG"); fi

# bg_ssh '<shell text>' runs the text on the target inside the work folder.
bg_ssh() { "${BG_SSH[@]}" "$BG_HOST" "PATH=$BG_PATH; export PATH; cd $BG_DIR && $*"; }
# bg_ssh_raw '<shell text>' runs the text from the login home (the work folder may not exist yet).
bg_ssh_raw() { "${BG_SSH[@]}" "$BG_HOST" "PATH=$BG_PATH; export PATH; $*"; }
