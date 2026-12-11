# 0005 — Runs on the QNX target

Status: accepted

## Context

ADR 0004 left one open question: does the process layer build and run on a real QNX 8.0 target, and does it reach the same outcomes as the host harness? The target is shared with other work, so a run must be short, leave nothing behind, and never touch the system image.

## Decision

1. **Three scripts, one SSH alias.** `scripts/qnx-sync.sh` sends `git archive HEAD` (only committed files) to `~/beamgate` on the target. `scripts/qnx-build.sh` runs `make qnx` there with the target's own clang. `scripts/qnx-run.sh` plays scenarios. The host alias defaults to `qnx-target`; `BEAMGATE_HOST`, `BEAMGATE_SSH_CONFIG` and `BEAMGATE_DIR` override it. A non-interactive SSH session on the quick-start image has a short `PATH`, so every remote command sets its own (`scripts/lib-target.sh`).
2. **What a run does.** `scripts/qnx-target-run.sh` runs on the target under the image's `sh`. For each scenario it starts `bg-launch` with `sudo -n` (the only privileged command) and then the monolith with `bg-replay --design legacy`, unprivileged. It records each launch pid. At the end it lists `bg-*` processes from `build/qnx/` and kills, by pid, only those that were not there before the run. The count of such leftovers goes into the report; it is 0 when `bg-launch` cleaned up after itself.
3. **A run is valid only on one boot.** The script compares the target's `uname -a` and boot identity before and after. If they differ, it writes nothing and exits 3. The boot identity is compared, never stored.
4. **What is recorded.** `results/qnx/<tag>-<scenario>-<design>.jsonl`: a header event (`uname -a` with the host name replaced by `qnx-target`, repo commit, scenario, design, command), then the program's own JSON lines. `results/qnx/RUN-<tag>.md` is the table of outcomes, and `RUN.md` joins every tag. No wall-clock time, no durations, no lab host names. The files are generated and never edited by hand.
5. **Host tests hold the target to the host.** `tests/test_qnx_results.py` replays each recorded scenario on the host and requires the QNX stream to be identical, apart from the `"host":"qnx"` mark on the start event. A change to the core that alters any event turns the test red until the scenarios are run on the target again. That is deliberate: the claim "same decisions on QNX" must stay true for the committed code.

## Consequences

- The first native build compiled without changes to `src/qnx/`. All 8 history runs met their expectations, and the event streams matched the host line for line.
- Runs need SSH access to a QNX 8.0 target with passwordless `sudo` for `bg-launch`. CI cannot make them; it only checks the recorded logs.
- Fault injection (ADR 0004 point 5) uses the same scripts with another `--tag`.
