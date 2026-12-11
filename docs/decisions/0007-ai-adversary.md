# 0007 — The AI adversary

Status: accepted (host report: `results/adversary/REPORT.md`; QNX run: `results/qnx/RUN-adversary.md`)

## Context

Hand-written scenarios only test the failures I thought of. An adversary should search for unsafe beams on its own, on both designs, with a judge that does not share the interlock's assumptions. Judges must be able to repeat the search without a network or an account.

## Decision

1. **The judge is physics, not the rules.** A scenario counts as unsafe when the physics check in the simulated machine (`src/core/model.c`) flags the beam: no target, wrong position, magnets not settled, moving turntable, or overdose. The adversary never reads `src/core/rules.c`.
2. **Seeded fuzzer by default.** `tools/adversary.py fuzz --seed N --count K` builds random treatments: a prescription, a confirm (mostly early, sometimes late enough for a cyclic counter to wrap), a beam press, and up to three disturbances around them: edits, repeated confirm or beam presses, stop, and faults (`kill`, `stall`, `corrupt`, `forge`) on any role. Python `random.Random(seed)`, standard library only. The same seed gives the same files, byte for byte.
3. **Optional language-model path.** `tools/adversary.py llm` asks any OpenAI-style chat completions endpoint for scenarios, configured only from `BEAMGATE_LLM_URL`, `BEAMGATE_LLM_MODEL` and `BEAMGATE_LLM_KEY`. The model only proposes. Each proposal goes through `tools/adversary_scn.py` (a schema that mirrors the C grammar, with corpus limits: 64 steps, tick 2000) and then the C parser; anything else is dropped and counted. The model's one-line idea is kept as a comment after unsafe characters are removed. The file names a hash of the prompt, not the model. Without the variables the command prints how to set them and exits 0. The committed corpus is the fuzzer's only; the model path is tested against a local fake endpoint.
4. **The corpus is a regression suite.** Every generated scenario is replayed on both designs when it is written, and the observed outcomes become its `expect` lines. `scenarios/generated/fuzz/` holds `fuzz --seed 1 --count 64`; a test regenerates it and must get the same bytes.
5. **One report, counts only.** `tools/adversary.py report` replays the corpus and writes `results/adversary/REPORT.md` and `report.json`: scenarios, outcomes per design, hazards on the monolith, what beamgate did with those same scenarios, and the shortest unsafe example per design. No times. Exit 1 if beamgate is ever unsafe.
6. **Sabotage proves the search can see.** A test switches the heartbeat rule off in a copy of the core and replays the corpus with that build. The report must then show at least one unsafe beam on beamgate.

## Consequences

- With seed 1 and 64 scenarios: the monolith gives an unsafe beam in 14, beamgate in 0 (`results/adversary/REPORT.md`). In 2 of those 14, beamgate delivered the prescribed dose safely; in the other 12 it blocked with a named reason.
- The same 64 scenarios ran on QNX 8.0 (`scripts/qnx-run.sh --tag adversary`): beamgate as six processes, the monolith as `bg-replay` built on the target. Same outcomes as the host: monolith unsafe in 14, beamgate in 0, no processes left behind. One reason differs. In `fz1-037` dose channel B is killed during the beam. On QNX `bg-launch` tells the interlock at once, so it blocks on `heartbeat` for `dose-b`. The host build first sees the two dose channels disagree and blocks on `dose-disagree`. Both block the beam. `tests/test_qnx_adversary.py` allows exactly this difference (a killed role, `heartbeat`, beamgate only) and lists the scenarios where it happens.
- A core change that alters an outcome turns `tests/test_adversary.py` red until the corpus and report are regenerated, and the change is visible in the diff of the `expect` lines.
- The fuzzer only knows the scenario grammar. Bugs outside that grammar (for example, timing inside a QNX process) are not searched.
