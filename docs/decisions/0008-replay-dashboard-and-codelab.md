# 0008 — Replay dashboard and codelab

Status: accepted (dashboard: `ui/`; codelab: `docs/tutorial.md`)

## Context

The evidence so far is text: JSON lines in `results/qnx/` and tables in `RUN-*.md`. A judge has a few minutes and wants to see both designs take the same keystrokes, side by side, at the tick where they part ways. A learner wants to change a rule and see the result. No QNX software may run in CI or on the host, and no GUI runs on the target, so the dashboard has to replay recorded runs rather than drive live ones.

## Decision

1. **A static page that replays recorded runs.** `ui/` is plain HTML, CSS and JavaScript with no build step, no framework and no network access (a test rejects any `http://` or `https://` in `ui/`). It reads the committed logs from `results/qnx/` through `ui/runs.json`, an index written by `tools/ui_index.py` from those logs only. A test fails when the index is stale. `bash scripts/ui-serve.sh` serves the repository root on `127.0.0.1` because browsers do not let a page read local files over `file://`.
2. **No decisions in the browser.** The C core made every decision during the run. `ui/replay.js` only folds the logged events into a state at a given tick. A test runs it under Node over every committed log and checks that the lamp is red exactly when the logged outcome is `UNSAFE`, and that no blocked or delivered run ends with the beam on.
3. **Words and settings live in files.** Every visible word is in `ui/strings.json`, in English and Bahasa Melayu, with the same keys and placeholders in both (tested). Every value that appears in a log (event, key, role, fault, reason, hazard) must have words in both languages (tested against the logs). Playback speed, default run and role lists are in `ui/settings.json`. The one exception is the message shown when `strings.json` itself cannot load.
4. **Look.** The page follows the palette already used in `docs/media/*.svg`: control-room navy, teal for a beam that was held, red for an unsafe beam, and amber for beam on, the colour of a treatment-room warning lamp. The two lamps are the loudest thing on the page; everything else stays quiet. The hazard span on the tick tape is striped so that it differs from the beam-on span by pattern as well as colour. Type is Atkinson Hyperlegible Next and Mono (SIL Open Font License, bundled in `ui/fonts/` with the licence), chosen for legibility; the monospace face is used only for ticks, process names, the scenario file and the run record. The disclaimer sits under the title in both languages and cannot be dismissed. Dark is chosen for the use scene (a judge watching a recording, a dim control room), not as a default.
5. **Screenshots press the demo path.** `tools/ui_shots.py` serves the repository, then in Chromium (desktop) and WebKit (iPhone 13, and 320 px wide) it clicks Play, steps, switches scenario set, picks a scenario, scrubs with the keyboard, opens the sources, switches language and checks that no page scrolls sideways. It writes a step report and exits 1 if any step fails. It needs Playwright, so it is a tool, not part of the host gate.
6. **The codelab is a tested patch.** `docs/tutorial.md` adds one rule (a prescription dose limit, `rx-limit`) through the normal path: config key, rule in `src/core/rules.c`, reason name, unit tests, scenario. Every code block in it is a unified diff. `tests/test_tutorial.py` copies the repository, applies the blocks in order, runs `make check` and plays the tutorial scenario on both designs; the output lines quoted in the tutorial must be the output the build gives. The test skips itself when a reader has already applied the codelab, so the reader's own gate stays green. The rule is not merged into the main rulebook: the codelab would then have nothing to teach.

## Consequences

- The dashboard needs a local HTTP server; opening `ui/index.html` straight from disk shows an error that names the fix.
- A new event or reason in the core fails `tests/test_ui.py` until it has words in both languages.
- A change to `src/core/rules.c`, `names.c`, `types.h`, the config tests or the rule test fixtures can break the codelab's patch context. `tests/test_tutorial.py` catches it on the next host run.
