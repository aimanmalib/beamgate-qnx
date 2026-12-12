# 0010 — Audit before the repository opens

Status: accepted

## Context

This repository is private while I build it and opens for judging. Everything in it then becomes public, including every past commit. The QNX licence rules out three kinds of content: QNX software (binaries, images, headers), timing or performance figures from the target, and details of the machines used to build and test. Rewriting history after the fact would change every commit hash already quoted in the results and the ADRs.

## Decision

1. **The whole history is checked, not only HEAD.** Every version of every file and every commit message is checked for:
   - QNX binaries, images or headers. There are none. The target builds the QNX layer from source (`scripts/qnx-build.sh`), and CI builds only the portable core.
   - Timing or performance figures from the target. There are none. Logs and results count simulation ticks, and `results/qnx/*` headers carry `uname -a`, the commit and the scenario name only.
   - Paths, host names or user names from the build machine or the lab. There are none. The SSH example uses the alias `qnx-target`.
2. **The two pacing values in `config/roles.conf` stay.** `tick_period_usec` and `send_timeout_usec` are settings that pace the simulation. They are not measurements, and no safety rule reads them.
3. **One file stops being tracked.** `video/garis.json` holds narration settings for the local video tool. It is now in `.gitignore` and no longer in the tree. Its past versions stay in history: it holds no secret, and rewriting history would break the commit hashes quoted elsewhere.

## Consequences

- Any new file under `results/` must keep ticks only. A timing figure in history cannot be removed later without a rewrite.
- Re-rendering the video needs a local copy of the narration settings.
