#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Write the demo video's subtitles (SubRip) from the captions in the generated video/index.html.

Usage: python3 video/srt.py video/index.html video/demo.srt

Each caption block in index.html carries data-start and data-duration (seconds of film time, set from
the voice's own character timings); this tool only copies them into .srt form.
"""
import html
import re
import sys

CAP = re.compile(r'<div id="cap-[^"]+" class="clip cap" data-start="([\d.]+)" data-duration="([\d.]+)"[^>]*>'
                 r"<span>(.*?)</span></div>")


def stamp(sec):
    ms = int(round(sec * 1000))
    h, ms = divmod(ms, 3600000)
    m, ms = divmod(ms, 60000)
    s, ms = divmod(ms, 1000)
    return f"{h:02d}:{m:02d}:{s:02d},{ms:03d}"


def build(page):
    caps = sorted((float(a), float(b), html.unescape(t)) for a, b, t in CAP.findall(page))
    out = []
    for i, (start, dur, text) in enumerate(caps, 1):
        out.append(f"{i}\n{stamp(start)} --> {stamp(start + dur)}\n{text}\n")
    return "\n".join(out)


def main(argv):
    if len(argv) != 2:
        print(__doc__.strip().splitlines()[2], file=sys.stderr)
        return 2
    with open(argv[0], encoding="utf-8") as f:
        text = build(f.read())
    if not text:
        print("srt.py: no captions found", file=sys.stderr)
        return 1
    with open(argv[1], "w", encoding="utf-8") as f:
        f.write(text)
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
