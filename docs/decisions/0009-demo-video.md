# 0009 — Demo video from one real QNX take

Status: accepted (`video/`)

## Context

The submission needs a video under three minutes. Judges should see the claim proven on QNX 8.0, not described: the same keystrokes on both designs, a killed process, a refused write to the beam device, and what the AI adversary found. The licence does not allow timing figures from the target in public material, and the video must not name the historical machine or its maker.

## Decision

1. **The terminal footage is one real take.** `video/record.sh` clones HEAD, and `video/play.sh` types and runs every line of `video/steps.txt` against a QNX 8.0 target. The take plays scenarios with `scripts/qnx-show.sh`: the same target-side runner as `scripts/qnx-run.sh` (it records the pids it starts and kills only those), but it prints the events with `tools/show_events.py` instead of writing `results/`. The committed results stay the evidence; the video shows the same scenarios running again.
2. **No time on screen.** Logs and printed lines are in simulation ticks. `video/trim_cast.py` shortens every pause in the take to the same short gap, so the video does not show how long the target took. It holds the last screen for a moment because the renderer stops at the last event.
3. **Numbers come from results.** The counts on screen and in the narration (`video/filem.json`, `video/skrip.json`) are checked against `results/qnx/RUN-adversary.md` by `tests/test_video.py`, including which of the generated scenarios were unsafe on the monolith.
4. **Look.** The video uses the dashboard's palette and fonts (decision 0008). One moment carries the idea: an amber beam runs through the monolith lane and turns red, while beamgate's teal gate stops it. The disclaimer stays in the top corner of every frame and is read aloud in the first line. Captions are generated from the narration's own timings; `video/srt.py` writes them to `video/demo.srt`.
5. **What is not committed.** The take, the stills cut from it, the rendered HTML and the MP4 are build outputs (`.gitignore`). `video/JANA.json` records the hash of the final file.

## Consequences

- Re-recording needs a QNX target with the work folder at HEAD (`scripts/qnx-sync.sh`, `scripts/qnx-build.sh`) and asciinema; cut points in `video/filem.json` come from `video/work/marks.json` after trimming.
- If a scenario's outcome changes, the unit tests turn red until the narration and the counts are updated.
