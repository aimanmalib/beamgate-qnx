# 0003 — The monolith, the host harness and bg-replay

Status: accepted

## Context

The lesson needs both designs to face the same keystrokes on the same simulated machine, with the same physics deciding what really happened. The QNX processes come later; the host tests must already show the difference.

## Decision

1. **One player, two designs.** `src/sim/sim.c` owns the tick loop, the simulated machine and the physics oracle. Each tick it applies injected faults, then operator keys, then the design's own tasks, then `bg_hw_step`. A design is four callbacks (`init`, `fault`, `key`, `tick`) and keeps its state in the player. The player makes no safety decision.
2. **The monolith (`src/legacy/legacy.c`)** is one process with one shared data-entry record and a cooperative task loop, one pass per tick. I wrote it from the Leveson and Turner report; no code from any other simulator. It reproduces two bug classes:
   - *Edit race.* The treatment task copies the prescription once, when data entry is confirmed. The keyboard handler keeps editing the shared record and moves the turntable after a mode edit. The setup test compares the turntable with the shared record and the magnets with the private copy, so after an X-to-E edit both comparisons pass and the beam fires X-ray current at the electron position.
   - *Counter rollover.* A one-byte pass counter goes up every pass. The setup test runs only when it is not zero, so on every 256th pass a beam request is not checked at all.

   The monolith never calls the rules in `src/core/rules.c`; a test fails if it does.
3. **The beamgate host harness (`src/sim/harness.c`)** runs every role in one process. Each role keeps only its own state and talks through copies, as it will through messages on QNX: the console sends every edit to the interlock and asks verify for a token on confirm; verify issues a token once the readback matches the confirmed prescription; the interlock decides with `bg_rules_permit` at beam-on and `bg_rules_continue` every tick after. The machine positions itself to the console's prescription once data entry is confirmed, in both designs.
4. **Faults in the harness.** `kill` stops a role, including its heartbeat. `stall` hangs a role (no heartbeat, no work), except a dose channel, which goes silent: it stops counting but keeps beating, so only the two-channel comparison can catch it. `corrupt` latches a fault that the role's own self-check reports. A dead interlock or dead hardware drops the beam at once; the hardware also drops the beam when the interlock's heartbeat goes stale (`bg_rule_heartbeats`, same rule). In the monolith a dead or hung role stops the whole process, so a running beam keeps running.
5. **Outcome of a run.** `UNSAFE <hazard>` if the oracle latched a hazard, else `DELIVERED` if the treatment reached its dose, else `BLOCKED <reason>` with the last refusal or stop reason. Two outcome-only reasons were added to the reason names: `operator-stop` and `incomplete` (the scenario ended first). They are not interlock rules.
6. **`bg-replay`** (`src/tools/bg_replay.c`, built to `build/host/bin/bg-replay`) plays scenario files on one or both designs, writes JSONL events to stdout and one summary line per design to stderr, and exits 0 only when every `expect` is met (1 = missed, 2 = usage, scenario or config error). It is portable C, so the same source builds on the QNX target with `make qnx`.
7. **History scenarios** in `scenarios/history/`: `edit-race`, `counter-rollover`, and two controls, `normal-x` and `normal-e`, which both designs must deliver.
8. **Sabotage tests.** The host tests build a modified copy and check that the scenarios notice: without the token rule at beam-on and during the beam, `edit-race` delivers an unverified prescription; without the readback and token rules, `counter-rollover` becomes unsafe on beamgate; without the counter skip, the monolith blocks `counter-rollover`. Removing only the token check at beam-on is still caught during the beam, one tick later, which the tests also record.

## Consequences

- The QNX process layer replaces the harness's struct copies with messages but keeps the same order of decisions and the same rule calls.
- Scenario expectations are the lesson. Changing a rule or a config value that flips an expectation fails the host gate.

## Rollback

Revert the commit. Nothing in `src/core/` depends on `src/sim/`, `src/legacy/` or `src/tools/`; only the two outcome-only reason names were added to the core.
