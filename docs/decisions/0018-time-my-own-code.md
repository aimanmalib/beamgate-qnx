# 0018: Time one path of my own code on the target

Status: accepted (`tools/qnx/killtime.c`, `scripts/qnx-killtime.sh`, `tools/killtime_report.py`, `results/timing/`, `tests/test_killtime.py`)

Menindih: 0001 point 5 and the "timing measurements" line of its scope, for this one result only.

## Context

Decision 0001 kept every timing figure out, because the QNX licence does not allow publishing evaluations of QNX itself. The organiser's forum topic 45882 draws the line more exactly: entries must not publish evaluations of QNX's own software, and an entry may time its own code. A judge asked for one number that shows how fast beamgate reacts when a role dies.

## Decision

1. **One path, my code.** `tools/qnx/killtime.c` waits until `/dev/beamgate/status` reads `beam=on`, sends `SIGKILL` to the interlock process, and reads the status file until it says `beam=off`. The span is beamgate's own reaction (the interlock's beam connection closes, the close handler in `bg-hw` drops the beam) plus the probe's own reads.
2. **Outside the core.** The probe is a separate program under `tools/qnx/`. `src/core/` and `src/qnx/` still read no wall clock, and the logs under `results/qnx/` still count ticks only (`tests/test_build.py`, `tests/test_qnx_layer.py`, `tests/test_qnx_results.py` are unchanged).
3. **Plain wording.** `results/timing/README.md` says the number is for my own code on an emulated CPU, that it is not a measurement of QNX, and that it is not compared with any other system. No Linux figure is taken. The slides, gallery, video and form text stay without timing figures.
4. **Computed, not typed.** `tools/killtime_report.py` writes the summary from the raw log; `tests/test_killtime.py` recomputes it and needs 30 of 30 runs blocked and timed.
5. **What happened on the target.** The first batch of 30 (commit `04f20b7`) timed 29: in one run the probe's `kill` failed and the probe's error text was not kept. I made the report keep the probe's error per run and ran 30 again from `ca0ec7b`; that batch is the committed one, 30 of 30.

## Undo

Delete `results/timing/`, the probe, its two scripts and `tests/test_killtime.py`, and restore the README section "Why no timing numbers".
