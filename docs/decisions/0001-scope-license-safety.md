# 0001 — Scope, license, language and safety wording

Status: accepted

## Context

beamgate-qnx is a teaching simulator. It shows how process isolation, message passing and a resource manager on QNX 8.0 block a class of software failures that once harmed radiotherapy patients. It must be easy to build, honest about what it is, and safe to publish.

## Decision

1. **Scope.** Two designs run the same scenarios on the same QNX target: a single-process monolith with shared state, and beamgate (separate processes, `/dev/beamgate` resource manager, heartbeats). A seeded fuzzer, with an optional language-model path, generates new scenarios. Out of scope: real hardware, a GUI on the target, timing measurements, custom boot images, clinical claims.
2. **License.** Apache-2.0 for all code and text. Every new source file starts with `SPDX-License-Identifier: Apache-2.0`. No code is copied from other simulators; the 1993 Leveson & Turner report is cited as background.
3. **Language.** C11. `src/core/` is portable POSIX C, built and unit-tested on a Linux host with gcc (`make host`). `src/qnx/` is wrapped in `#if defined(__QNX__)` and built only on a QNX target with the native clang (`make qnx`). Safety rules exist once, in `src/core/`. Each file stays at or under 400 lines.
4. **Time.** The core counts simulation ticks. It never reads a wall clock. Logs and results carry ticks, scenario names, the target's `uname -a` and the repository commit, and nothing else about time.
5. **No timing numbers.** The QNX license terms do not allow publishing benchmark or evaluation results of QNX itself. The repository therefore publishes no latency, jitter or duration figures and no Linux-versus-QNX comparison. Counts of scenario outcomes (blocked, unsafe, delivered) for our own application are allowed and are the evidence.
6. **Safety wording.** "Educational simulation — not a medical device" appears in the README, the UI, the video and the submission text. No claims of clinical safety, standard compliance or production readiness. Historical product and manufacturer names do not appear in the UI, video or screenshots; the README cites the report title only.
7. **CI.** GitHub Actions runs host tests only. No QNX software, headers or images are installed in CI or any cloud service.

8. **README media.** Images in `docs/media/` are either hand-drawn SVG diagrams of the two designs or real terminal output drawn by `tools/term_svg.py` (regenerate with `scripts/media.sh`). Generated images keep no timing figures. They are replaced by target runs and dashboard captures as those land.

## Consequences

- Host CI can verify the core logic on every push; target behaviour is shown by committed, script-generated logs from a QNX 8.0 target.
- Rule changes are made and tested once, on the host, before they reach the target.

## Rollback

Revert the commit. Nothing is deployed.
