#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Shorten the idle stretches of an asciinema v2 take and move the marks with them.

Usage: python3 video/trim_cast.py IN.cast MARKS.txt OUT.cast OUT-MARKS.json [--idle S] [--hold S]

Any stretch with no output longer than S seconds (default 1.2) becomes S seconds on screen, so the
video never shows how long the target took. MARKS.txt lines are "NAME SECONDS" from video/play.sh;
OUT-MARKS.json maps every name to its time in the shortened take.
"""
import argparse
import json


def shorten(events, idle):
    """[[t, kind, data]] -> (events with every gap capped at idle, function old time -> new time)."""
    out, cut, prev, gaps = [], 0.0, 0.0, []
    for t, kind, data in events:
        if t - prev > idle:
            gaps.append((prev, t, cut))  # (gap start, gap end, time removed before this gap)
            cut += t - prev - idle
        prev = t
        out.append([round(t - cut, 6), kind, data])

    def moved(t):
        before = 0.0
        for start, end, removed in gaps:
            if t <= start:
                break
            if t < end:  # inside a shortened gap
                return round(start - removed + min(t - start, idle), 3)
            before = removed + (end - start - idle)
        return round(t - before, 3)
    return out, moved


def read_marks(text):
    marks = {}
    for line in text.splitlines():
        if line.strip():
            name, sec = line.split()
            marks[name] = float(sec)
    return marks


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("cast")
    ap.add_argument("marks")
    ap.add_argument("out_cast")
    ap.add_argument("out_marks")
    ap.add_argument("--idle", type=float, default=1.2)
    ap.add_argument("--hold", type=float, default=2.0, help="seconds the last screen stays up (renderers stop at the last event)")
    a = ap.parse_args(argv)
    with open(a.cast, encoding="utf-8") as f:
        head, *rows = f.read().splitlines()
    events, moved = shorten([json.loads(r) for r in rows if r.strip()], a.idle)
    if events and a.hold > 0:
        events.append([round(events[-1][0] + a.hold, 6), "o", "\u200b"])  # zero-width: keeps the last frame on screen
    with open(a.out_cast, "w", encoding="utf-8") as f:
        f.write(head + "\n" + "".join(json.dumps(e) + "\n" for e in events))
    with open(a.marks, encoding="utf-8") as f:
        marks = {k: moved(v) for k, v in read_marks(f.read()).items()}
    marks["_end"] = events[-1][0] if events else 0.0
    with open(a.out_marks, "w", encoding="utf-8") as f:
        json.dump(marks, f, indent=1)
        f.write("\n")
    print(json.dumps(marks))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
