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
- Video (YouTube): https://youtu.be/lpn6esb0QEg
- Replay demo (static, hosted): https://aimanmalib.github.io/beamgate-qnx/
- Slides (PDF): https://github.com/aimanmalib/beamgate-qnx/blob/main/docs/deck.pdf

## About the project

<!-- huraian mula -->
**Educational simulation, not a medical device.** Nothing here is fit for clinical use, and nothing here claims compliance with any standard.

## Inspiration

Between June 1985 and January 1987 the Therac-25, a computer-controlled radiotherapy machine, massively overdosed six people. Leveson and Turner's investigation (IEEE Computer, 1993) traced the accidents to software: tasks that shared one setup record without protection, a setup check that a fast operator edit could slip past, a one-byte counter that wrapped to zero and skipped a safety check, and no independent hardware interlock to catch any of it.

These lessons are usually taught with slides. I wanted a system you can run, break and fix, on a real
QNX 8.0 target.

## What it does

beamgate-qnx simulates a radiotherapy machine in two designs that read the same scenario files: operator
keystrokes and faults, timed in simulation ticks.

- **The monolith** is one process with one shared setup record. I wrote it from the published report to
  reproduce two failure classes: an edit that lands after the setup check, and an 8-bit counter that wraps
  to zero so the check is skipped.
- **beamgate** is the same machine as separate QNX processes that talk only through messages. The
  simulated hardware is a resource manager, and only the interlock may open `/dev/beamgate/beam` for writing.

A physics check, not the interlock rules, decides whether a beam was unsafe.

On QNX 8.0 I made 152 recorded runs of 76 scenarios. beamgate gave an unsafe beam in 0 of its 76 runs.
The monolith gave an unsafe beam in 20 of 75 (the codelab scenario is not counted here):

| Scenario set | Monolith unsafe | beamgate unsafe |
|---|---|---|
| History, the two failure classes plus two normal treatments | 2 of 4 | 0 of 4 |
| Injected faults: killed, stalled and corrupt processes, a forged beam write, an expired token | 4 of 7 | 0 of 7 |
| Seeded adversary, seed 1 | 14 of 64 | 0 of 64 |

beamgate blocks the two historical failure classes with named rules, `token-stale` and `hw-moving`. When
the console tries to switch the beam on by itself, the resource manager refuses the open with `EPERM`.
151 of the 152 QNX runs met their expected outcome. The one miss, `fz1-037`, blocked the beam on a
missed heartbeat, which is the safe side (`results/qnx/RUN.md`).

The **seeded adversary** is a fuzzer that writes new operator sequences and faults and replays each on
both designs. A **replay dashboard** plays the recorded QNX runs in English and Bahasa Melayu.

## How I built it

C11 for everything on the target. Every safety rule lives once, in `src/core/rules.c`, and counts
simulation ticks, never a wall clock. Rule limits live in `config/rules.conf`.

Sabotage tests build broken copies (a rule removed, the counter bug fixed) and check that the scenarios
and the adversary notice. GitHub Actions runs the host gate on every push, and host tests require each
recorded QNX event stream to match.

## QNX connection

- **Resource manager.** `bg-hw` registers `/dev/beamgate/*` with `resmgr_attach`; its `io_open` handler
  refuses a write open of `beam` unless the caller is the interlock.
- **Message passing.** Roles find each other with `name_attach` and talk with `MsgSend` and `MsgReply`.
- **Process abilities.** `bg-launch` uses `procmgr_ability` to keep only what the roles need, then drops root.
- **Supervision.** A dead role counts as beam off at once. A `timer_create` pulse paces the ticks.

## Challenges I ran into

- Making two transports agree. The host runs every role in one process; QNX runs six. I moved the role
  logic into shared state machines, so both produce the same event stream where no process dies.
- QNX asks entries not to publish evaluations of QNX's own software (forum topic 45882). Every figure here is for beamgate's own code.

## Accomplishments that I'm proud of

One rulebook, with no rule written twice, and an honest monolith: the tables report what happened.

## What I learned

Separation alone is not safety. What helped most was a narrow rule for who may switch the beam on,
enforced by the OS at `open`, judged by a physics check.

## What's next

Message loss and reordering for the adversary, an aarch64 target, and a classroom worksheet.

## Limitations

A teaching simulator with no real hardware or dose physics. It does not prove a system safe. QNX results come from one target, the
QNX 8.0 quick-start image for x86_64 in QEMU.

## How it meets the judging criteria

**Technological Implementation.** Six QNX processes with a resource manager, message passing, process
abilities and supervision, built natively on QNX 8.0. 152 recorded runs on the target, each checked by
host tests against the host build.

**Design.** Plain-text scenarios with expected outcomes, one rulebook, values in config files, and a
bilingual replay dashboard that works on a phone.

**Potential Impact.** A runnable lesson in safety-critical software design for students and engineers:
the classic failure classes, reproduced, and a design that refuses them on a real-time OS.

**Innovation & AI Creativity.** A seeded adversary that hunts for unsafe beams on both designs, judged by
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
