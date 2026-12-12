#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Render the 3:2 submission gallery from committed results.

    python3 tools/gallery.py                 render every card to PNG, write cards.json + README.md
    python3 tools/gallery.py --html-only DIR write the card pages to DIR, no browser
    python3 tools/gallery.py --check         exit 1 when cards.json no longer matches the cards

The cards live in docs/gallery/devpost/gallery.json. A terminal card prints lines picked
by pattern from committed files, never typed text; a gap between picked lines is shown as
"…". A figure card draws a committed SVG. A page card is the replay dashboard (ui/) served
on 127.0.0.1 and opened at a run and tick. Only the render path needs Playwright.
"""
import argparse
import base64
import hashlib
import html
import json
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
GALLERY = ROOT / "docs/gallery/devpost"
CONFIG = GALLERY / "gallery.json"
GAP = "…"
TIMING = re.compile(r"[0-9] ?(ms|µs|us|ns)\b|[0-9]+(\.[0-9]+)? ?(seconds|secs)\b|\"(elapsed|duration|wall_?time|latency)\"")
MAX_BYTES = 5 * 1024 * 1024
# Names of the historical product and its maker stay off every card (third-party marks; README only).
FORBID = re.compile(r"therac|aecl|atomic energy of canada", re.I)
KINDS = ("terminal", "figure", "page")
SEPARATOR = re.compile(r"^\|[-:| ]+\|$")


class GalleryError(Exception):
    pass


def load(path=CONFIG):
    return json.loads(pathlib.Path(path).read_text(encoding="utf-8"))


def source_lines(rel):
    path = ROOT / rel
    if not path.is_file():
        raise GalleryError(f"source {rel} does not exist")
    return path.read_text(encoding="utf-8").splitlines()


def pick(rel, patterns, after=None):
    """Lines of `rel` matched by `patterns`, in order, each after the one before.

    Returns a list of lines with GAP where picked lines are not next to each other."""
    lines = source_lines(rel)
    i = 0
    if after:
        hit = [n for n, l in enumerate(lines) if re.search(after, l)]
        if not hit:
            raise GalleryError(f"{rel}: 'after' pattern {after!r} matches no line")
        i = hit[0] + 1
    out, last = [], None
    for pat in patterns:
        rx = re.compile(pat)
        n = next((n for n in range(i, len(lines)) if rx.search(lines[n])), None)
        if n is None:
            raise GalleryError(f"{rel}: pattern {pat!r} matches no line after line {i}")
        if last is not None and n != last + 1:
            out.append(GAP)
        out.append(lines[n])
        last, i = n, n + 1
    return out


def blocks(card):
    """[(log, format, lines)] for a terminal card."""
    return [(b["log"], b.get("format", "text"), pick(b["log"], b["pick"], b.get("after"))) for b in card["blocks"]]


def sources(card):
    """Committed files a card's text and numbers come from."""
    if card["kind"] == "terminal":
        return list(dict.fromkeys(b["log"] for b in card["blocks"]))
    return [card["source"], *card.get("source_also", [])]


def cells(line):
    return [c.strip().strip("`") for c in line.strip().strip("|").split("|")]


def validate(cfg):
    """Every rule that needs no browser. Raises GalleryError with the card id."""
    cards = cfg["cards"]
    if not 6 <= len(cards) <= 8:
        raise GalleryError(f"{len(cards)} cards; the set has 6 to 8")
    forbid = FORBID
    seen = set()
    for c in cards:
        cid = c["id"]
        if cid in seen or not re.fullmatch(r"[1-9]-[a-z0-9-]+", cid):
            raise GalleryError(f"{cid}: id must be unique and look like 1-name")
        seen.add(cid)
        if c["kind"] not in KINDS:
            raise GalleryError(f"{cid}: kind {c['kind']!r} is not one of {KINDS}")
        cap = c["caption"]
        if not 0 < len(cap) <= cfg["caption_max"]:
            raise GalleryError(f"{cid}: caption is {len(cap)} characters; the form keeps {cfg['caption_max']}")
        texts = [c["title"], cap]
        if c["kind"] == "terminal":
            texts += [l for _, _, ls in blocks(c) for l in ls]
        for s in sources(c):
            source_lines(s)
        for t in texts:
            if TIMING.search(t):
                raise GalleryError(f"{cid}: timing figure in {t!r}")
            if forbid.search(t):
                raise GalleryError(f"{cid}: forbidden name in {t!r}")
    return cards


def data_url(rel, mime):
    return f"data:{mime};base64," + base64.b64encode((ROOT / rel).read_bytes()).decode()


def strings(cfg, lang):
    return json.loads((ROOT / cfg["strings"]).read_text(encoding="utf-8"))[lang]["ui"]


CSS = """
@font-face { font-family: "Sans"; font-weight: 200 800; src: url("{sans}") format("woff2"); }
@font-face { font-family: "Mono"; font-weight: 200 800; src: url("{mono}") format("woff2"); }
:root { --ink-0:#0b1620; --ink-1:#12222e; --ink-2:#1a2f3e; --line:#2a3d4c; --text:#e9eef2; --mute:#9db0bf;
  --safe:#2ec4b6; --safe-ink:#6fe0d4; --unsafe:#e5484d; --unsafe-ink:#ff9a9d; --beam:#f2b33d; }
* { box-sizing: border-box; margin: 0; }
html, body { width: {w}px; height: {h}px; overflow: hidden; background: var(--ink-0); color: var(--text); }
body { font: 400 26px/1.4 "Sans", sans-serif; font-variant-numeric: tabular-nums; padding: 52px 56px 0;
  display: grid; grid-template-rows: auto auto 1fr auto; }
h1 { font-size: 54px; font-weight: 750; letter-spacing: -0.02em; line-height: 1.1; text-wrap: balance; }
.cap { color: var(--mute); max-width: 62ch; margin-top: 14px; }
.stage { position: relative; margin-top: 34px; min-height: 0; overflow: hidden; border: 1px solid var(--line); border-radius: 10px;
  background: var(--ink-1); }
.term { padding: 26px 30px; font: 400 {px}px/1.5 "Mono", monospace; display: flex; flex-direction: column; gap: 22px; }
.blk { min-width: 0; }
.src { color: var(--mute); font-size: 0.78em; margin-bottom: 6px; }
.ln { white-space: pre-wrap; overflow-wrap: anywhere; }
.k { white-space: pre; }
.gap { color: var(--mute); }
table { border-collapse: collapse; }
th { text-align: left; color: var(--mute); font-weight: 400; font-size: 0.82em; padding: 0 32px 6px 0;
  border-bottom: 1px solid var(--line); }
td { padding: 1px 32px 1px 0; white-space: nowrap; }
tr.pair td { border-top: 1px solid var(--ink-2); }
.u { color: var(--unsafe-ink); font-weight: 700; }
.s { color: var(--safe-ink); font-weight: 700; }
.fig { position: absolute; inset: 0; display: grid; place-items: center; padding: 18px; }
.fig svg { width: 100%; height: 100%; }
.fig svg text { font-family: "Sans", sans-serif !important; }
.fig svg .mono, .fig svg text.mono { font-family: "Mono", monospace !important; }
.shot { position: absolute; inset: 0; width: 100%; height: 100%; object-fit: contain; }
.ph { display: grid; place-items: center; height: 100%; color: var(--mute); font: 400 22px/1.5 "Mono", monospace; }
footer { display: flex; justify-content: space-between; align-items: center; gap: 32px; height: 84px;
  font-size: 21px; color: var(--mute); }
footer code { font: 400 19px "Mono", monospace; }
.note { display: flex; gap: 10px; align-items: center; color: var(--beam); font-weight: 650; white-space: nowrap; }
"""
ICON = ('<svg aria-hidden="true" viewBox="0 0 16 16" width="22" height="22"><circle cx="8" cy="8" r="6.5" fill="none" '
        'stroke="currentColor" stroke-width="1.5"/><path d="M8 4.5v4.5M8 11v.5" stroke="currentColor" '
        'stroke-width="1.6" stroke-linecap="round"/></svg>')


def marked(text, cfg):
    out = html.escape(text)
    for cls, words in (("u", cfg["mark"]["unsafe"]), ("s", cfg["mark"]["safe"])):
        for w in sorted(words, key=len, reverse=True):
            out = re.sub(rf"(?<![\w-]){re.escape(html.escape(w))}(?![\w-])", f'<b class="{cls}">\\g<0></b>', out)
    return out


def breakable(marked_html):
    """Long JSON lines wrap after a comma only, never inside a word such as beam-open-denied."""
    if "," not in marked_html:
        return marked_html
    return '<span class="k">' + marked_html.replace(",", ',</span><wbr><span class="k">') + "</span>"


def table_html(lines, cfg):
    head, rows = cells(lines[0]), [l for l in lines[1:] if not SEPARATOR.match(l)]
    out = ["<table><thead><tr>" + "".join(f"<th>{html.escape(h)}</th>" for h in head) + "</tr></thead><tbody>"]
    prev = None
    for l in rows:
        if l == GAP:
            out.append(f'<tr><td class="gap" colspan="{len(head)}">{GAP}</td></tr>')
            continue
        cs = cells(l)
        pair = ' class="pair"' if prev is not None and cs[0] != prev else ""
        prev = cs[0]
        out.append(f"<tr{pair}>" + "".join(f"<td>{marked(x, cfg)}</td>" for x in cs) + "</tr>")
    return "".join(out) + "</tbody></table>"


def stage_html(card, cfg, shot=None):
    kind = card["kind"]
    if kind == "terminal":
        parts = []
        for log, fmt, lines in blocks(card):
            body = table_html(lines, cfg) if fmt == "table" else "".join(
                f'<div class="ln gap">{GAP}</div>' if l == GAP else f'<div class="ln">{breakable(marked(l, cfg))}</div>'
                for l in lines)
            parts.append(f'<section class="blk"><div class="src">{html.escape(log)}</div>{body}</section>')
        return f'<div class="term">{"".join(parts)}</div>'
    if kind == "figure":
        svg = (ROOT / card["figure"]).read_text(encoding="utf-8")
        return f'<div class="fig">{svg}</div>'
    if shot is None:
        return f'<div class="ph">ui/#{html.escape(card["hash"])} ({html.escape(card["lang"])})</div>'
    return f'<img class="shot" alt="" src="data:image/png;base64,{base64.b64encode(shot).decode()}">'


def card_html(card, cfg, shot=None):
    w, h = cfg["size"]
    css = CSS
    for k, v in {"{sans}": data_url(cfg["fonts"]["sans"], "font/woff2"), "{mono}": data_url(cfg["fonts"]["mono"], "font/woff2"),
                 "{w}": str(w), "{h}": str(h), "{px}": str(card.get("term_px", cfg["term_px"]))}.items():
        css = css.replace(k, v)
    ui = strings(cfg, "en")  # judges read English: every footer carries the English disclaimer, whatever the card language
    lang = "ms" if card.get("lang") == "bm" else "en"
    src = f"<code>{html.escape(sources(card)[0])}</code>"
    return (f'<!doctype html><html lang="{lang}"><head><meta charset="utf-8"><title>{html.escape(card["title"])}</title>'
            f"<style>{css}</style></head><body>"
            f'<h1>{html.escape(card["title"])}</h1><p class="cap">{html.escape(card["caption"])}</p>'
            f'<main class="stage">{stage_html(card, cfg, shot)}</main>'
            f'<footer><span>{html.escape(cfg["brand"])} · {src}</span>'
            f'<span class="note">{ICON}{html.escape(ui["disclaimer"])}</span></footer></body></html>')


def digest(card, cfg):
    return hashlib.sha256(card_html(card, cfg).encode()).hexdigest()


def readme(cfg):
    out = ["# Submission gallery (3:2)", "",
           "Generated by `tools/gallery.py` from `gallery.json`. Do not edit by hand.", "",
           f"Each image is {cfg['size'][0]} x {cfg['size'][1]} PNG. The first one is the thumbnail. "
           "Every line on a terminal card is a line of the committed file named above it.", "",
           "| Image | Caption | Source |", "|---|---|---|"]
    for c in cfg["cards"]:
        src = ", ".join(f"`{s}`" for s in sources(c))
        out.append(f"| `{c['id']}.png` | {c['caption']} | {src} |")
    return "\n".join(out) + "\n"


def write_meta(cfg):
    (GALLERY / "cards.json").write_text(json.dumps(
        {"_note": "sha256 of each card page; tools/gallery.py --check compares", "cards": {c["id"]: digest(c, cfg) for c in cfg["cards"]}},
        indent=1) + "\n", encoding="utf-8")
    (GALLERY / "README.md").write_text(readme(cfg), encoding="utf-8")


def check(cfg):
    validate(cfg)
    have = json.loads((GALLERY / "cards.json").read_text(encoding="utf-8"))["cards"]
    want = {c["id"]: digest(c, cfg) for c in cfg["cards"]}
    stale = sorted(k for k in set(have) | set(want) if have.get(k) != want.get(k))
    if (GALLERY / "README.md").read_text(encoding="utf-8") != readme(cfg):
        stale.append("README.md")
    for c in cfg["cards"]:
        png = GALLERY / f"{c['id']}.png"
        if not png.is_file() or png_size(png.read_bytes()[:24]) != tuple(cfg["size"]):
            stale.append(png.name)
    return stale


def png_size(data):
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise GalleryError("not a PNG")
    return int.from_bytes(data[16:20], "big"), int.from_bytes(data[20:24], "big")


OVERFLOW_JS = """() => { const bad = [];
  const d = document.documentElement; if (d.scrollWidth > d.clientWidth || d.scrollHeight > d.clientHeight) bad.push('page');
  for (const e of document.querySelectorAll('.stage, .term, .blk, .cap, h1, footer span'))
    if (e.scrollWidth > e.clientWidth + 1) bad.push(e.className || e.tagName);
  const s = document.querySelector('.stage'), t = s && s.firstElementChild;
  if (t && t.getBoundingClientRect().bottom > s.getBoundingClientRect().bottom + 1) bad.push('stage content');
  return bad; }"""


def ui_shot(browser, base, card, cfg):
    """PNG bytes of the dashboard at card['hash'], clipped to the union of card['clip'] boxes."""
    vw, vh = cfg["page_viewport"]
    ctx = browser.new_context(viewport={"width": vw, "height": vh}, device_scale_factor=2)
    ctx.add_init_script(f"try {{ localStorage.setItem('beamgate.lang', {json.dumps(card['lang'])}); }} catch (e) {{}}")
    page = ctx.new_page()
    errors = []
    page.on("pageerror", lambda e: errors.append(str(e)))
    page.goto(f"{base}#{card['hash']}")
    page.wait_for_selector(".lane[data-design=beamgate] .verdict [class]")
    page.wait_for_function("document.fonts.status === 'loaded'")
    if card.get("hide"):
        page.add_style_tag(content=",".join(card["hide"]) + "{display:none !important}")
    tick = card["hash"].rsplit("@", 1)[1]
    if not page.evaluate(f"location.hash.endsWith('@{tick}')"):
        raise GalleryError(f"{card['id']}: the dashboard did not open at tick {tick}")
    boxes = [b for sel in card["clip"] for b in (h.bounding_box() for h in page.query_selector_all(sel)) if b]
    if not boxes:
        raise GalleryError(f"{card['id']}: clip selectors {card['clip']} match nothing")
    x0, y0 = min(b["x"] for b in boxes), min(b["y"] for b in boxes)
    x1, y1 = max(b["x"] + b["width"] for b in boxes), max(b["y"] + b["height"] for b in boxes)
    pad = 16
    clip = {"x": max(0, x0 - pad), "y": max(0, y0 - pad), "width": x1 - x0 + 2 * pad, "height": y1 - y0 + 2 * pad}
    data = page.screenshot(clip=clip, full_page=True)
    ctx.close()
    if errors:
        raise GalleryError(f"{card['id']}: page errors {errors[:2]}")
    return data


def render(cfg):
    from playwright.sync_api import sync_playwright  # render path only
    sys.path.insert(0, str(ROOT / "tools"))
    from ui_shots import serve  # same local server the dashboard tests use

    validate(cfg)
    w, h = cfg["size"]
    httpd, base = serve()
    try:
        with sync_playwright() as p:
            browser = p.chromium.launch()
            page = browser.new_page(viewport={"width": w, "height": h})
            for card in cfg["cards"]:
                shot = ui_shot(browser, base, card, cfg) if card["kind"] == "page" else None
                page.set_content(card_html(card, cfg, shot), wait_until="load")
                page.wait_for_function("document.fonts.status === 'loaded'")
                bad = page.evaluate(OVERFLOW_JS)
                if bad:
                    raise GalleryError(f"{card['id']}: content overflows {bad}")
                out = GALLERY / f"{card['id']}.png"
                data = page.screenshot(type="png")
                if png_size(data) != (w, h) or len(data) > MAX_BYTES:
                    raise GalleryError(f"{card['id']}: PNG is {png_size(data)}, {len(data)} bytes")
                out.write_bytes(data)
                print(f"{out.relative_to(ROOT)} {len(data)} bytes")
            browser.close()
    finally:
        httpd.shutdown()
    keep = {f"{c['id']}.png" for c in cfg["cards"]}
    for old in GALLERY.glob("*.png"):
        if old.name not in keep:
            old.unlink()
    write_meta(cfg)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--html-only", metavar="DIR", type=pathlib.Path, help="write card pages to DIR; no browser")
    ap.add_argument("--check", action="store_true", help="exit 1 when cards.json or README.md is stale")
    a = ap.parse_args(argv)
    cfg = load()
    try:
        if a.check:
            stale = check(cfg)
            if stale:
                print("stale, run python3 tools/gallery.py:", " ".join(stale))
                return 1
            print(f"gallery up to date: {len(cfg['cards'])} cards")
            return 0
        if a.html_only:
            validate(cfg)
            a.html_only.mkdir(parents=True, exist_ok=True)
            for c in cfg["cards"]:
                (a.html_only / f"{c['id']}.html").write_text(card_html(c, cfg), encoding="utf-8")
            print(f"{len(cfg['cards'])} card pages in {a.html_only}")
            return 0
        render(cfg)
        return 0
    except GalleryError as e:
        print(f"gallery: {e}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
