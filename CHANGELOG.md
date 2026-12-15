# Changelog

All notable changes, newest first. Counts come from `results/`.

## 1.0.2

- One timing result for my own code: kill the interlock with `SIGKILL` while the beam is on and time the beam drop. 30 runs on the QNX 8.0 target, all 30 blocked, median 636 µs (min 340, max 1108), on an emulated CPU. `scripts/qnx-killtime.sh`, `tools/qnx/killtime.c`, `results/timing/`, `tests/test_killtime.py`; not a measurement of QNX (decision 0018).

## 1.0.1

- The README's first lines link the slides, the hosted replay demo and the 135 s demo video; the submission text and form sheet list the hosted replay demo and the slides.
- Slides: `docs/deck.pdf`, ten slides printed from `deck/kandungan.json` in the dashboard's colours. Every number on a slide comes from the README or the adversary report, and `tests/test_deck.py` checks it (decision 0017).
- `tools/pages_site.py` copies the dashboard and the committed logs, scenarios and report it reads into a static site; `.github/workflows/pages.yml` publishes it to GitHub Pages when started by hand. No QNX software runs there (decision 0014).
- The licence line now quotes the organiser's forum topic 45882: QNX asks entries not to publish evaluations of QNX's own software, and every figure here is for beamgate's own code. No timing figures are added (decision 0015).
- The run claim now states the count from `results/qnx/RUN.md`: 151 of the 152 QNX runs met their expected outcome, and the one miss, `fz1-037`, blocked the beam on a missed heartbeat.
- "AI adversary" is now "seeded adversary" in the README, the submission text, the form sheet, the tutorial, the dashboard note and gallery card 6: the recorded corpus comes from a seeded generator, and the optional language-model path was not used for it.
- Gallery card 5 caption drops the errno name and reads "The resource manager refuses the open; true dose 0." The card itself still shows the logged refusal.
- The README and the submission text name the historical case in one sourced paragraph (decision 0013); the maker is named nowhere, and the video, slides, dashboard and gallery stay without it.

## 1.0.0

The QNX Global Hackathon 2026 submission.

- Submission description shortened from 1383 to 849 words (decision 0012); disclaimer, credit, counts and judging criteria unchanged.
- Demo video linked from the README and the submission text: https://youtu.be/lpn6esb0QEg
- Submission gallery (decision 0011): eight 3:2 cards built from committed results by `tools/gallery.py`; `docs/hantar/BORANG.md` lists them with their captions.
- Pre-release audit (decision 0010): whole history checked for QNX files, timing figures and machine paths; the video tool's narration settings are no longer tracked.
- Replay dashboard in `ui/`: both designs on one tick axis, beam lamps, processes, event log, scenario file and run record; English and Bahasa Melayu.
- Codelab `docs/tutorial.md`: add a prescription dose limit rule and prove it with a scenario. The host gate applies and builds it.
- AI adversary: seeded fuzzer and optional language-model path. Seed 1, 64 scenarios: monolith unsafe in 14, beamgate in 0, on the host and on QNX 8.0.
- Seven fault scenarios on QNX 8.0: beamgate blocks all 7; the forged beam open gets `EPERM`.
- First runs on QNX 8.0: four history scenarios on both designs, same outcomes as the host.
- QNX process layer: resource manager, message passing, abilities, supervision.
- The monolith and the two historical failure classes; `bg-replay`.
- Safety core in portable C11 with host tests.
