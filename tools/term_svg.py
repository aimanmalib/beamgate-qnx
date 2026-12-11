#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Render captured terminal text as a self-contained SVG for the README.

Usage: python3 tools/term_svg.py --title "TITLE" --command "CMD" INPUT.txt OUTPUT.svg

The text is real program output captured to a file; this tool only draws it.
No fonts or scripts are fetched; the SVG uses the reader's monospace font.
"""
import argparse
import html
import pathlib

BG = "#0b1620"
BAR = "#12222e"
FG = "#e9eef2"
MUTED = "#8fa3b3"
OK = "#2ec4b6"
BAD = "#e5484d"
LINE_H = 20
CHAR_W = 8.4
PAD = 18


def colour(line: str) -> str:
    low = line.lower()
    if line.startswith("$ "):
        return OK
    if "fail" in low or "error" in low or "unsafe" in low:
        return BAD
    if line.rstrip().endswith("ok") or line.strip() == "OK" or "blocked" in low:
        return OK
    return FG


def render(title: str, command: str, lines: list) -> str:
    body = [f"$ {command}"] + [l.rstrip("\n") for l in lines]
    width = int(max(640, PAD * 2 + CHAR_W * max(len(l) for l in body)))
    height = 40 + PAD + LINE_H * len(body) + PAD
    out = [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" '
        f'viewBox="0 0 {width} {height}" role="img" aria-label="{html.escape(title)}">',
        f'<rect width="{width}" height="{height}" rx="10" fill="{BG}"/>',
        f'<rect width="{width}" height="32" rx="10" fill="{BAR}"/>',
        f'<rect y="22" width="{width}" height="10" fill="{BAR}"/>',
        f'<text x="{PAD}" y="21" fill="{MUTED}" font-family="ui-monospace,Menlo,Consolas,monospace" '
        f'font-size="13">{html.escape(title)}</text>',
    ]
    y = 40 + PAD
    for line in body:
        out.append(
            f'<text x="{PAD}" y="{y}" fill="{colour(line)}" xml:space="preserve" '
            f'font-family="ui-monospace,Menlo,Consolas,monospace" font-size="14">{html.escape(line)}</text>'
        )
        y += LINE_H
    out.append("</svg>")
    return "\n".join(out) + "\n"


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--title", required=True)
    ap.add_argument("--command", required=True)
    ap.add_argument("input")
    ap.add_argument("output")
    a = ap.parse_args()
    lines = pathlib.Path(a.input).read_text(encoding="utf-8").splitlines()
    pathlib.Path(a.output).write_text(render(a.title, a.command, lines), encoding="utf-8")


if __name__ == "__main__":
    main()
