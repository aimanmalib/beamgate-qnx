#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Print beamgate event logs (JSONL) as short, readable lines for a terminal.

Usage: python3 tools/show_events.py [--color] FILE.jsonl...

One line per event that matters to the story: tick, who, what. Operator keys before the first
confirm are folded into one prescription line. The last line of each file is the outcome.
Times are simulation ticks only; there is no wall-clock time in the logs or in this output.
"""
import argparse
import json
import pathlib
import sys

COLORS = {"bad": "38;2;240;106;90", "good": "38;2;104;201;160", "dim": "38;2;122;142;154", "key": "38;2;236;188;92"}


def paint(text, kind, color):
    return f"\033[{COLORS[kind]}m{text}\033[0m" if color else text


def describe(e):
    """Event dict -> (kind, text) or None for events left out of the terminal view."""
    ev, src = e["ev"], e["src"]
    if ev == "key":
        val = f" {e['value']}" if "value" in e else ""
        return "key", f"operator key {e['key']}{val}"
    if ev == "setup-copied":
        return "dim", f"setup copied once (mode {e['mode']})"
    if ev == "token":
        return "dim", f"verify issued token {e['seq']} for mode {e['mode']} energy {e['energy']}"
    if ev == "beam-on" and "forged-by" in e:
        return "bad", f"{src}: BEAM ON forged by {e['forged-by']}"
    if ev == "beam-on":
        return "good" if src == "interlock" else "key", f"{src}: BEAM ON mode {e['mode']} energy {e['energy']}"
    if ev == "beam-off":
        return "dim", f"{src}: beam off ({e['reason']})"
    if ev == "hazard":
        return "bad", (f"HAZARD {e['hazard']}: beam mode {e['beam_mode']}, turntable {e['turntable']}, "
                       f"dose {e['true_dose']}")
    if ev == "fault":
        return "key", f"fault injected: {e['fault']} {e['role']}"
    if ev == "forge":
        return "key", f"{src} tries to open /dev/beamgate/{e['dev']}: {e['errno']}"
    if ev == "beam-open-denied":
        return "good", f"resource manager refused the open: {e['errno']}"
    if ev == "block":
        role = f" ({e['role']})" if "role" in e else ""
        return "good" if src != "legacy" else "dim", f"{src}: BLOCKED {e['reason']}{role}"
    if ev in ("check-skipped", "unnoticed", "halted"):
        return "bad" if ev != "halted" else "dim", f"{src}: {ev}"
    return None


def outcome_line(e):
    word = e["outcome"]
    detail = e.get("reason") or e.get("hazard") or ""
    kind = "bad" if word == "UNSAFE" else "good"
    return kind, f"=> {e['design']}: {word} {detail}".rstrip() + f"  (dose delivered {e['true_dose']})"


def lines(events):
    """[event] -> [(kind, text)] in log order; header and start events give the title."""
    out = []
    for e in events:
        if e["ev"] == "header":
            out.append(("dim", f"# {e['uname']}"))
        elif e["ev"] == "start":
            out.append(("dim", f"# {e['design']} · scenario {e['scenario']} · runs to tick {e['end']}"))
        elif e["ev"] == "outcome":
            out.append(outcome_line(e))
        else:
            d = describe(e)
            if d:
                out.append((d[0], f"tick {e['tick']:>3}  {d[1]}"))
    return out


def fold_keys(rows):
    """Join the operator keys that share one tick into one line."""
    out = []
    for kind, text in rows:
        if out and kind == "key" and out[-1][0] == "key" and text.startswith("tick") and "operator key" in text \
                and "operator key" in out[-1][1] and out[-1][1][:8] == text[:8]:
            out[-1] = ("key", out[-1][1] + ", " + text.split("operator key ", 1)[1])
        else:
            out.append((kind, text))
    return out


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--color", action="store_true")
    ap.add_argument("files", nargs="+")
    a = ap.parse_args(argv)
    for i, f in enumerate(a.files):
        events = [json.loads(s) for s in pathlib.Path(f).read_text(encoding="utf-8").splitlines() if s.strip()]
        if i:
            print()
        for kind, text in fold_keys(lines(events)):
            print(paint(text, kind, a.color))
    return 0


if __name__ == "__main__":
    sys.exit(main())
