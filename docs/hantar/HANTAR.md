# Submission text: beamgate-qnx

## How to use this file

This is the text for the QNX Global Hackathon form on Devpost, one section per form field, for the
Robotics & Medical category. Copy each field as it is. The description is the part between the two
comment markers in "About the project". Every count in it comes from the committed run records under
`results/`, and `tests/test_hantar.py` recomputes them, so a stale number fails the host tests.

## Project name

beamgate-qnx

## Tagline

A radiotherapy interlock lesson you can run on QNX 8.0: the same keystrokes, two designs, and only one process that may switch the beam on.

## Category

Robotics & Medical. Bonus prize this entry fits: Best Codelab / Tutorial.

## Links

- Repository: https://github.com/aimanmalib/beamgate-qnx
- Tutorial (codelab): https://github.com/aimanmalib/beamgate-qnx/blob/main/docs/tutorial.md
- Runs on QNX 8.0: https://github.com/aimanmalib/beamgate-qnx/blob/main/results/qnx/RUN.md
- Video (YouTube): the link is added here when the video is uploaded.

## About the project

<!-- huraian mula -->
**Educational simulation, not a medical device.** Nothing here is fit for clinical use, and nothing here claims compliance with any standard.

## Inspiration

In the 1980s a radiotherapy machine gave several patients massive overdoses. The investigation by Leveson
and Turner (IEEE Computer, 1993) traced the deaths to software: tasks that shared one setup record without
protection, a setup check that a fast operator edit could slip past, a one-byte counter that wrapped to zero
and skipped a safety check, and no independent hardware interlock to catch any of it.

These lessons are usually taught with slides. I wanted a system you can run, break and fix, on a real
QNX 8.0 target.

## What it does

beamgate-qnx is a small simulator of a radiotherapy machine with two designs that read the same scenario
files. A scenario is a text file of operator keystrokes and injected faults, timed in simulation ticks, with
the expected outcome for each design.

- **The monolith** is one process with one shared setup record and a tick-driven task loop. I wrote it from
  the published report to reproduce two failure classes: an edit that lands after the setup check, and an
  8-bit counter that wraps to zero so the check is skipped.
- **beamgate** is the same machine as separate QNX processes that talk only through messages. The
  simulated hardware is a resource manager, `/dev/beamgate/beam` is a file, and only the interlock process
  may open it for writing.

A physics check in the simulated machine, not the interlock rules, decides whether a beam was unsafe (no
target, wrong position, magnets not settled, moving turntable, or overdose).

On QNX 8.0 I made 152 recorded runs of 76 scenarios. beamgate gave an unsafe beam in 0 of its 76 runs.
The monolith gave an unsafe beam in 20 of 75 (the codelab scenario is not counted here):

| Scenario set | Monolith unsafe | beamgate unsafe |
|---|---|---|
| History, the two failure classes plus two normal treatments | 2 of 4 | 0 of 4 |
| Injected faults: killed, stalled and corrupt processes, a forged beam write, an expired token | 4 of 7 | 0 of 7 |
| AI adversary, seed 1 | 14 of 64 | 0 of 64 |

On the two historical failure classes, beamgate blocks with a named rule: `token-stale` for the edit after
verification, and `hw-moving` for the wrapped counter case. When the console process tries to switch the
beam on by itself, the resource manager refuses the open with `EPERM` and the log records the pid it
refused. Every QNX outcome matches the host run of the same scenario.

The **AI adversary** searches for unsafe beams on its own. A seeded fuzzer writes new operator sequences
and faults, and an optional language-model path proposes scenarios through a schema check and the C parser.
Each one is replayed on both designs. Seed 1 wrote 64 scenarios; the committed corpus comes from the fuzzer.

A **replay dashboard** plays the recorded QNX runs, both designs on one tick axis, in English and Bahasa
Melayu. It is a static page with no network access and no decisions of its own.

## How I built it

C11 for everything that runs on the target. Every safety rule lives once, in `src/core/rules.c`, in
portable C that counts simulation ticks and never reads a wall clock. The QNX processes call it, the host
harness calls it, and the tests call it. Rule limits live in `config/rules.conf` and the restart policy per
role in `config/roles.conf`.

The host gate builds the core with gcc, C11 and warnings as errors, then runs a Python `unittest` suite that
drives C test binaries. Sabotage tests build broken copies (a rule removed, the counter bug fixed, the
heartbeat rule switched off) and check that the scenarios and the adversary notice. GitHub Actions runs the
host gate on every push. No QNX software runs in CI.

Runs on the target use three scripts: `qnx-sync.sh` sends the committed tree with `git archive` over SSH,
`qnx-build.sh` runs `make qnx` with the target's own clang, and `qnx-run.sh` plays scenarios. Each log
starts with the target's `uname -a` and the commit that ran. Host tests replay every recorded scenario and
require the QNX event stream to match.

## QNX connection

beamgate is designed around QNX features, not only compiled for QNX:

- **Resource manager.** `bg-hw` (`src/qnx/bg_hw.c`) registers `/dev/beamgate/status`, `setup` and `beam`
  with `resmgr_attach`. Its `io_open` handler refuses to open `beam` for writing with `EPERM` unless the
  caller is the interlock. When the interlock's connection closes, `close_ocb` drops the beam.
- **Message passing.** The roles find each other with `name_attach` and `name_open` and talk with
  `MsgSend` and `MsgReply`. `TimerTimeout` bounds every send.
- **Process abilities.** `bg-launch` (`src/qnx/bg_launch.c`) starts as root, allows only the `pathspace`
  ability to non-root processes with `procmgr_ability`, denies the others it does not need, locks them and
  drops to the calling user before it starts any role.
- **Supervision.** A dead role is reported to the interlock at once and counts as beam off. A
  `timer_create` pulse paces the ticks.
- **Real faults.** On QNX a killed process gets a real `SIGKILL`, and the forged beam write is a real
  `open` that the resource manager refuses.

## Challenges I ran into

- Making two transports agree. The host harness runs every role in one process; on QNX they are six
  processes. I moved the role logic into shared state machines (`src/core/roles.c`) and walk the roles in a
  fixed order each tick, so both produce the same event stream line for line where no process dies.
- A dead process is noticed sooner on QNX, because `bg-launch` tells the interlock at once instead of
  waiting for a stale heartbeat. In one adversary scenario this changes the named reason while the outcome
  stays the same. I recorded it rather than hide it (`docs/decisions/0007-ai-adversary.md`).
- The QNX licence does not allow publishing benchmark results, so every log counts simulation ticks and the
  repository publishes no timing figures.
- The target is shared, so every run records the pids it starts, kills only those, and checks that the
  target did not reboot mid-run.

## Accomplishments that I'm proud of

- One rulebook. No safety rule is written twice.
- The monolith is honest. It is not unsafe in every scenario: when the verify process dies, the whole
  program stops with it, so no beam is given, by accident. The tables report what happened.
- A codelab that adds a real interlock rule, tested by the host gate and run on QNX 8.0.

## What I learned

Separation alone does not make a design safe. What helped most was a narrow rule for who may switch the
beam on, enforced by the operating system at `open`, plus a judge (the physics check) that does not share
the interlock's assumptions.

## What's next

More fault types for the adversary (message loss and reordering), an aarch64 target, and a classroom
worksheet that pairs each failure class with the scenario that shows it.

## Limitations

- A teaching simulator. There is no real hardware, no real dose physics and no clinical meaning in any
  number it prints. It shows that one design refuses specific failure classes in specific scenarios; it
  does not prove a system safe.
- QNX results come from one target: the QNX 8.0 quick-start target image for x86_64 in QEMU.
- The fuzzer only knows the scenario grammar. Bugs outside it are not searched.
- No timing, latency or jitter figures, by design.

## How it meets the judging criteria

**Technological Implementation.** Six QNX processes with a resource manager, message passing, process
abilities and supervision, built natively on QNX 8.0. 152 recorded runs on the target, each checked by
host tests against the host build.

**Design.** Plain-text scenarios with expected outcomes, one rulebook, values in config files, and a
bilingual replay dashboard that works on a phone.

**Potential Impact.** A runnable lesson in safety-critical software design for students and engineers:
the classic failure classes, reproduced, and a design that refuses them on a real-time OS.

**Innovation & AI Creativity.** An AI adversary that hunts for unsafe beams on both designs, judged by
physics rather than by the rules it tries to break, with a sabotage test that proves the search can see.
<!-- huraian akhir -->

## Built with

c, qnx, qnx-sdp-8.0, qemu, clang, gcc, make, python, javascript, html, css, github-actions

## Codelab URL (form field)

https://github.com/aimanmalib/beamgate-qnx/blob/main/docs/tutorial.md

## Build and run (form field: QNX version, target, toolchain)

```text
QNX SDP 8.0. Target: the QNX quick-start target image (QSTI) for x86_64, running in QEMU. Toolchain: the
target's native clang 22.1.8 (x86_64-pc-qnx) and GNU make; nothing is cross-compiled. Host: gcc, GNU make
and Python 3. Steps: git clone https://github.com/aimanmalib/beamgate-qnx, then make host and
bash scripts/gerbang-ujian.sh on Linux. On the target: make qnx, then
sudo -n build/qnx/bg-launch scenarios/history/edit-race.scn. From Linux over SSH: scripts/qnx-sync.sh,
scripts/qnx-build.sh, scripts/qnx-run.sh scenarios/history/*.scn. The README section "Build and run it"
lists every command.
```

## How it meets the main technology requirement (form field, with files)

```text
It runs on QNX SDP 8.0 (QSTI x86_64 in QEMU), built on the target with its native clang. QNX-specific
files: src/qnx/bg_hw.c (resource manager, io_open refuses beam writes with EPERM), src/qnx/bg_launch.c and
src/qnx/launch_run.c (procmgr_ability, timer_create pulse, supervision), src/qnx/bgq_ipc.c (name_attach,
name_open, MsgSend, MsgReply). Real QNX results are in results/qnx/, each log starting with
"QNX qnx-target 8.0.0".
```

## Questions on the form that only I answer

- Financial or Preferential Support from the sponsor: my own answer, in my own words.
- The survey questions and eligibility checkboxes: my own answers.
- Submit: I press it myself.
