<p align="center"><img src="docs/media/logo.svg" width="112" height="112" alt="beamgate logo"></p>

<h1 align="center">beamgate-qnx</h1>

<p align="center"><img src="https://img.shields.io/badge/licence-Apache--2.0-0b1620" alt="Licence: Apache-2.0"> <img src="https://img.shields.io/badge/language-C11-0b1620" alt="Language: C11"> <img src="https://img.shields.io/badge/target-QNX%208.0-2ec4b6" alt="Target: QNX 8.0"></p>

<p align="center"><b>A radiotherapy interlock lesson you can run: the same keystrokes, two designs</b> · <i>pelajaran interlock radioterapi yang boleh dijalankan, atas QNX 8.0</i><br>
▶︎ <a href="https://youtu.be/lpn6esb0QEg"><b>Demo video, 135 s</b></a> · <a href="docs/deck.pdf">Slides (PDF)</a> · <a href="https://aimanmalib.github.io/beamgate-qnx/">Replay demo</a> · <a href="#results">Results</a> · <a href="#build-and-run-it">Build and run</a> · <a href="#qnx-connection">QNX connection</a> · <a href="docs/tutorial.md">Codelab</a> · <a href="#bahasa-melayu">Bahasa Melayu</a><br>
Built in Malaysia by <a href="https://aimanmalib.com">Aiman Malib</a> · <a href="https://sasateguh.com">Sasa Teguh</a> for the QNX Global Hackathon 2026</p>

**Educational simulation, not a medical device.** One set of scenarios, 2 designs on the same QNX 8.0 target, and exactly 1 process that may switch the beam on.

<p align="center"><img src="docs/media/designs.svg" width="860" alt="Left: the monolith, one process where every task shares one setup record. Right: beamgate, separate QNX processes where only the interlock may switch the beam on."></p>

## Judges in 2 minutes

- **1.** Read the picture above. The left design is one program with shared state. The right design splits the same machine into separate QNX processes.
- **2.** Both designs get the same operator scenarios. A scenario is a text file of keystrokes and injected faults, timed in simulation ticks.
- **3.** Open the hosted [replay dashboard](https://aimanmalib.github.io/beamgate-qnx/), or run it locally with `bash scripts/ui-serve.sh` and the address it prints. Press Play on `edit-race`. At tick 20 the monolith's lamp turns red and beamgate's turns teal, with the rule that fired.
- **4.** Read the [results](#results). Every count there comes from a log in `results/` that starts with the QNX target's `uname -a` and the commit that ran.
- **5.** Run `bash scripts/gerbang-ujian.sh` on any Linux machine to build the portable core and run the host tests.

## Why

Between June 1985 and January 1987 the Therac-25, a computer-controlled radiotherapy machine, massively overdosed six people. Leveson and Turner's investigation (IEEE Computer, 1993) traced the accidents to software: tasks that shared one setup record without protection, a setup check that a fast operator edit could slip past, a one-byte counter that wrapped to zero and skipped a safety check, and no independent hardware interlock to catch any of it.

These lessons are taught with slides. I wanted a system you can run, break and fix. beamgate-qnx rebuilds the failure classes in a small, honest simulator and then shows a different design refusing them, using the tools QNX gives every developer: separate address spaces, message passing, resource managers and process abilities.

## How it works

- **Scenarios.** Plain text files: at tick N, press a key; at tick M, kill or stall a process, corrupt a value, or have a process try to switch the beam on by itself; then state the expected outcome (`BLOCKED`, `UNSAFE` or `DELIVERED`).
- **The monolith.** One process with one shared setup record and a tick-driven task loop. I wrote it from the published report to reproduce two bug classes: an operator edit that lands after the setup check, and an 8-bit counter that wraps to zero so the check is skipped.
- **beamgate.** The same machine as separate QNX processes. `bg-console` takes operator input. `bg-verify` compares the prescription with what the simulated hardware reports and issues a numbered setup token that expires after a set number of ticks. `bg-dose` runs twice, as two independent dose channels. `bg-interlock` is the only process allowed to open `/dev/beamgate/beam` for writing, and it does so only with a valid token, fresh heartbeats from every role and both dose channels in range. `bg-hw` is the resource manager that simulates the hardware. `bg-launch` starts everything, locks process abilities and treats any dead child as beam off.
- **One rulebook.** Every safety rule lives once, in `src/core/`, in portable C. The QNX processes call it. The host tests call it. Nothing is duplicated.
- **Seeded adversary.** A seeded fuzzer, with an optional language-model path, writes new operator sequences that try to cause an unsafe beam. Every generated scenario is replayed on both designs.

## See it run

▶︎ [Watch the demo video](https://youtu.be/lpn6esb0QEg) (135 s): recorded runs on QNX 8.0, both designs, the same keystrokes.

The same four scenarios on both designs, played by `bg-replay` on the host. This image is a real run, regenerated by `scripts/media.sh`.

<p align="center"><img src="docs/media/replay-history.svg" width="640" alt="bg-replay output: the monolith is UNSAFE on edit-race and counter-rollover, beamgate BLOCKED with token-stale and hw-moving, both DELIVERED on the normal treatments"></p>

The host gate builds the portable core with gcc in C11 with warnings as errors, then runs the unit tests. This image is a real run, regenerated by `scripts/media.sh`.

<p align="center"><img src="docs/media/host-gate.svg" width="640" alt="Terminal output of the host unit tests, every test reported ok"></p>

## Replay dashboard

The dashboard replays the recorded QNX runs, both designs on one tick axis. Pick a scenario set (history, faults, adversary), press Play or drag along the tape, and watch each design's beam lamp, prescription, setup token, processes and event log. The scenario file and the run record (target `uname -a`, commit, command) are one click away. Every word is in English and Bahasa Melayu.

<p align="center"><img src="docs/media/ui-desktop.png" width="860" alt="Replay dashboard at the end of the edit-race scenario: the monolith lamp reads Unsafe beam, X-ray beam with no target in place; the beamgate lamp reads Beam held, the setup changed after it was verified"></p>

```sh
bash scripts/ui-serve.sh       # serves this folder on 127.0.0.1:8000; open http://127.0.0.1:8000/ui/
```

A hosted copy of this static page replays the same committed logs: https://aimanmalib.github.io/beamgate-qnx/ (no QNX software runs on the server).

It is a static page with no build step and no network access. It makes no decisions: the C core decided everything during the run, and the page only replays the events. `tools/ui_shots.py` drives it in Chromium and in WebKit at iPhone 13 and 320 px widths, pressing through the demo path; the screenshots here come from it. `docs/decisions/0008-replay-dashboard-and-codelab.md` records the design.

<p align="center"><img src="docs/media/ui-iphone.png" width="300" alt="Replay dashboard on a phone, forge-beam fault scenario"></p>

## Results

All counts below are scenario outcomes, read from the committed logs. The one timing result has its own section, [Timing my own code](#timing-my-own-code).

| Scenario set | Runs on QNX 8.0 | Monolith unsafe | beamgate unsafe | Record |
|---|---|---|---|---|
| History (`scenarios/history/`, 4 scenarios) | 8 | 2 of 4 | 0 | [`RUN-history.md`](results/qnx/RUN-history.md) |
| Injected faults (`scenarios/faults/`, 7 scenarios) | 14 | 4 of 7 | 0 | [`RUN-faults.md`](results/qnx/RUN-faults.md) |
| Seeded adversary, seed 1 (`scenarios/generated/fuzz/`, 64 scenarios) | 128 | 14 of 64 | 0 | [`RUN-adversary.md`](results/qnx/RUN-adversary.md), [`REPORT.md`](results/adversary/REPORT.md) |

On the two historical failure classes, beamgate blocks with `token-stale` (the edit after verification) and `hw-moving` (the wrapped counter case). In the forged beam write, the resource manager refuses the open with `EPERM`. 151 of the 152 QNX runs met their expected outcome. The one miss, `fz1-037`, blocked the beam on a missed heartbeat, which is the safe side (`results/qnx/RUN.md`, `docs/decisions/0007-ai-adversary.md`).

## Build and run it

On a Linux host with gcc, GNU make and Python 3:

```sh
make host                      # portable core with gcc, C11, warnings as errors
bash scripts/gerbang-ujian.sh  # host quality gate (unit tests)
build/host/bin/bg-replay --quiet scenarios/history/*.scn
```

`bg-replay` plays each scenario on both designs and prints one line per design, for example `edit-race legacy UNSAFE no-target expect met` and `edit-race beamgate BLOCKED token-stale expect met`. Drop `--quiet` to get every event as a JSON line, counted in simulation ticks.

On a QNX 8.0 target with the native toolchain. I used the QNX 8.0 quick-start target (x86_64, running in QEMU) from QNX SDP 8.0, which ships QNX clang 22.1.8 for `x86_64-pc-qnx` and GNU make:

```sh
make qnx                       # core, bg-replay and the six processes in build/qnx/
sudo -n build/qnx/bg-launch scenarios/history/edit-race.scn
```

From a Linux machine that reaches the target over SSH (host alias `qnx-target`, or set `BEAMGATE_HOST` and `BEAMGATE_SSH_CONFIG`):

```sh
scripts/qnx-sync.sh            # send the committed tree (git archive HEAD) to ~/beamgate on the target
scripts/qnx-build.sh           # make qnx, natively on the target
scripts/qnx-run.sh scenarios/history/*.scn   # both designs on QNX; logs land in results/qnx/
scripts/qnx-run.sh --tag faults scenarios/faults/*.scn   # the injected faults
```

The QNX process layer in `src/qnx/` is wrapped in `#if defined(__QNX__)`, so a host build compiles it to an empty unit. The host gate still compiles every file of it with `-fsyntax-only` against a small declaration shim in `tests/qnx_shim/`. That catches my own C mistakes. Agreement with the real QNX API is checked only by the native build on the target.

## QNX connection

beamgate is designed around QNX features, not just compiled for QNX. Each role is its own process:

| Process | File | QNX mechanism |
|---|---|---|
| `bg-hw` | `src/qnx/bg_hw.c` | Resource manager (`resmgr_attach`) for `/dev/beamgate/status`, `setup` and `beam`. Its `io_open` handler refuses to open `beam` for writing with `EPERM` unless the caller is the interlock process. When the interlock's connection closes, `close_ocb` drops the beam. |
| `bg-interlock` | `src/qnx/bg_interlock.c` | The only writer of `/dev/beamgate/beam`. Takes heartbeats, prescription and beam requests as messages on a `name_attach` channel. |
| `bg-verify` | `src/qnx/bg_verify.c` | Reads the machine through `devctl` and issues setup tokens. |
| `bg-console` | `src/qnx/bg_console.c` | Plays the scenario's keystrokes and sends them with `MsgSend`. |
| `bg-dose` | `src/qnx/bg_dose.c` | One process per dose channel. |
| `bg-launch` | `src/qnx/bg_launch.c`, `src/qnx/launch_run.c` | Started with `sudo`. It allows only the `pathspace` ability to non-root processes with `procmgr_ability`, locks it, drops to the calling user and starts the roles. A `timer_create` pulse paces the simulation ticks. Each tick it walks the roles with synchronous messages, and `TimerTimeout` bounds every send. It reports a dead role to the interlock and follows the restart policy in `config/roles.conf`. |

The role logic is shared with the host harness (`src/core/roles.c`), so a QNX run and a host run make the same decisions through the same rules in `src/core/rules.c`. `docs/decisions/0004-qnx-process-layer.md` records the process map, the message order and why `sudo` is needed. The target is QNX 8.0 on x86_64 in QEMU, built natively with clang. The four history scenarios have run on the target, each on both designs: [`results/qnx/RUN-history.md`](results/qnx/RUN-history.md) lists the 8 runs, and each `results/qnx/history-*.jsonl` file starts with the target's `uname -a` and the repo commit. On QNX the six processes produce the same event stream, line for line, as the host harness, and the monolith built on QNX matches the monolith built on Linux. `tests/test_qnx_results.py` checks this on every host test run. `docs/decisions/0005-runs-on-the-target.md` records how runs are made.

The seven fault scenarios in `scenarios/faults/` have also run on the target, on both designs ([`results/qnx/RUN-faults.md`](results/qnx/RUN-faults.md), 14 runs). On QNX the faults are real: `SIGKILL` on the console, verify or interlock process, a dose process that stops counting, a dose process whose self-check fails, and a console process that opens `/dev/beamgate/beam` for writing. The resource manager refused that open with `EPERM` (`results/qnx/faults-forge-beam-beamgate.jsonl` records the pid it refused). beamgate stopped or refused the beam in all 7. The monolith gave an unsafe beam in 4 of them. Where no process dies, the QNX event stream equals the host stream line for line. `tests/test_qnx_faults.py` checks these logs. `docs/decisions/0006-fault-injection.md` records the fault model.

## Status

What exists today:

- Build skeleton: `Makefile` with `host`, `check` and `qnx` targets, Apache-2.0 licence, host-only CI.
- Safety core in `src/core/`, built and tested on the host:
  - `model.c`: the simulated machine (turntable, bending magnets, beam electronics, two dose channels) and a physics check that flags a hazardous beam whatever the software believed.
  - `rules.c`: every interlock rule, in one file (readback equals prescription, numbered setup token that expires and never wraps, fresh heartbeats, no latched fault, two dose channels that agree).
  - `scenario.c`: the `.scn` scenario format, with errors that name the line.
  - `events.c`: one JSON line per event, in simulation ticks.
- Rule limits in `config/rules.conf` and machine values in `config/model.conf`; the code reads them.
- The monolith in `src/legacy/legacy.c`: one process, one shared data-entry record, one task loop. It reproduces the edit race and the one-byte counter that wraps to zero.
- The beamgate roles as small state machines in `src/core/roles.c`. On the host, `src/sim/harness.c` runs them in one process. Every decision goes through `src/core/rules.c`.
- The QNX process layer in `src/qnx/` (see QNX connection), with supervision values in `config/roles.conf`.
- `bg-replay` and four scenarios in `scenarios/history/`: `edit-race`, `counter-rollover`, and two normal treatments. On the host, the monolith gives an unsafe beam on the first two and beamgate blocks both with a named rule; both deliver the normal treatments.
- Sabotage tests: the host gate builds a broken copy (rules removed, or the counter bug fixed) and checks that the scenarios notice.
- Runs on a real QNX 8.0 target (x86_64, QEMU): the four history scenarios on both designs, with the same outcomes as on the host (`results/qnx/RUN-history.md`). `scripts/qnx-sync.sh`, `qnx-build.sh` and `qnx-run.sh` make the runs.
- Seven fault scenarios in `scenarios/faults/`, run on the host and on QNX (`results/qnx/RUN-faults.md`): beamgate blocks all 7 with a named reason, the monolith gives an unsafe beam in 4.
- The seeded adversary in `tools/adversary.py`: a seeded fuzzer (and an optional language-model path) writes scenarios, replays them on both designs and reports what the physics check saw (`results/adversary/REPORT.md`). Seed 1, 64 scenarios: the monolith is unsafe in 14, beamgate in 0, on the host and on QNX 8.0 (`results/qnx/RUN-adversary.md`). A sabotage test turns the heartbeat rule off and the same corpus finds an unsafe beam.
- Decision records in [`docs/decisions/`](docs/decisions/).

- The replay dashboard in `ui/` (see [Replay dashboard](#replay-dashboard)).
- A codelab, [`docs/tutorial.md`](docs/tutorial.md), that adds a new interlock rule and a scenario that proves it. The host gate applies its patch to a copy of the repository and checks that it builds and the rule fires.

## Codelab

[`docs/tutorial.md`](docs/tutorial.md) walks through adding one interlock rule: a prescription may not ask for more dose than a configured limit. You put the limit in `config/rules.conf`, write the rule once in `src/core/rules.c`, let the tests show you the two places you forgot, write a scenario where the operator types 900 by mistake, and run it on both designs on the host and on QNX. You write no QNX-specific code, because the QNX processes call the same rulebook. I ran the finished codelab on the QNX 8.0 target: beamgate blocks the dose of 900 with `rx-limit` and the monolith delivers it ([`results/qnx/RUN-tutorial.md`](results/qnx/RUN-tutorial.md)).

## Timing my own code

QNX asks entries not to publish evaluations of QNX's own software (forum topic 45882). Every figure here is for beamgate's own code. The scenario logs count simulation ticks instead of time. What they show is behaviour: which design gives an unsafe beam, which one refuses it, and the rule that fired.

One path of my own code is timed. `scripts/qnx-killtime.sh` builds a small probe (`tools/qnx/killtime.c`) on the target, starts a normal X-ray treatment, waits until the beam is on, and kills the interlock process with `SIGKILL`. The interlock's beam connection closes and `bg-hw` drops the beam. I ran it 30 times on the QNX 8.0 target: the beam went off in all 30, and every run ended `BLOCKED heartbeat`. From the kill to the status file reading `beam=off`: median 636 µs, min 340 µs, max 1108 µs ([`results/timing/README.md`](results/timing/README.md)). These numbers are for my own code, on an emulated CPU. They are not a measurement of QNX and are not compared with any other system (`docs/decisions/0018-time-my-own-code.md`).

## Tests

`bash scripts/gerbang-ujian.sh` checks every shell script with `bash -n`, builds the core with `make host`, then runs the Python `unittest` suite in `tests/`. The suite drives the C test binaries in `tests/c/` and checks house rules on every source file. It also applies the codelab's patch to a copy of the repository and builds it (`tests/test_tutorial.py`), checks that the dashboard has words in both languages for every value in the logs, and runs the dashboard's replay logic over every QNX log under Node when Node is installed (`tests/test_ui.py`). CI runs the same script on every push.

## Design rules

- C11 for target code. `src/core/` is portable C, counts simulation ticks and never reads a wall clock.
- Values that change (restart policy, rule limits, UI text) live in `config/` and `ui/strings.json`, not in code.
- QNX asks entries not to publish evaluations of QNX's own software (forum topic 45882). Every figure here is for beamgate's own code. Results are counts of scenario outcomes in simulation ticks, plus one timed path of my own code.

## Limits

- Nothing here is fit for clinical use, and nothing here claims compliance with any standard.
- This is a teaching simulator. There is no real hardware, no real dose physics and no clinical meaning in any number it prints.
- It shows that a design refuses specific failure classes in specific scenarios. It does not prove a system safe.
- QNX results come from one QEMU target. CI runs host tests only, because no QNX software runs in CI.
- One timing figure only, for my own code on an emulated CPU ([Timing my own code](#timing-my-own-code)). No figure for QNX itself, and no comparison with another OS.

## Bahasa Melayu

beamgate-qnx ialah simulator pendidikan interlock mesin radioterapi atas QNX 8.0, bukan peranti perubatan. Ia menjalankan senario operator yang sama pada dua reka bentuk: satu program dengan keadaan dikongsi, dan proses QNX berasingan yang hanya membenarkan pancaran melalui interlock. Bina di Linux dengan `make host`, uji dengan `bash scripts/gerbang-ujian.sh`.

Papan pemuka main semula (`bash scripts/ui-serve.sh`, kemudian buka alamat yang dicetak) memaparkan larian QNX yang dirakam dalam bahasa Inggeris dan Bahasa Melayu: pilih butang bahasa di penjuru atas.

## Reference

N. G. Leveson and C. S. Turner, "An Investigation of the Therac-25 Accidents", *IEEE Computer*, 26(7), 1993. Cited as background only. No code in this repository comes from any other simulator.

## Work with Sasa Teguh

I built this project. I run [Sasa Teguh](https://sasateguh.com), a studio in Malaysia that builds websites found on Google and in AI answers, and sets up systems like this one for businesses.

[Book a call](https://sasateguh.com/book) · hello@sasateguh.com · [More from Sasa Teguh](https://github.com/sasateguh)

## License

Apache-2.0. See [LICENSE](LICENSE) and [NOTICE](NOTICE).
