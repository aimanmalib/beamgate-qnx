#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Build the static replay site that GitHub Pages serves.

The site is the replay dashboard (ui/) plus the committed files it reads: the run logs and
scenario sources named in ui/runs.json, the report named in ui/settings.json, and the files
ui/*.html point at outside ui/ (the logo). Paths keep their repository layout, so the
dashboard's repo_root ("..") works unchanged. Nothing is built and nothing runs: the site is
a copy of files that are already in the repository.

  python3 tools/pages_site.py --out _site    write the site
  python3 tools/pages_site.py --check        verify every file exists; write nothing
"""
import argparse
import html
import json
import pathlib
import re
import shutil
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
UI = ROOT / "ui"
ALLOWED = {".html", ".js", ".css", ".json", ".jsonl", ".woff2", ".svg", ".png", ".scn", ".txt"}
REF = re.compile(r'(?:src|href)="(\.\./[^"#?]+)"')


class SiteError(Exception):
    """A file the site needs is missing, outside the repository, or of a type the site does not carry."""


def _rel(root, path):
    """Repository-relative POSIX path; refuses anything that leaves the repository."""
    root = root.resolve()
    full = (root / path).resolve()
    try:
        return full.relative_to(root).as_posix()
    except ValueError:
        raise SiteError(f"outside the repository: {path}") from None


def _run_files(index):
    for group in index["groups"]:
        for run in group["runs"]:
            if run.get("source"):
                yield run["source"]
            for design in ("legacy", "beamgate"):
                if run.get(design) and run[design].get("file"):
                    yield run[design]["file"]


def collect(root=ROOT):
    """Every repository-relative file the site carries, sorted."""
    ui = root / "ui"
    settings = json.loads((ui / "settings.json").read_text(encoding="utf-8"))
    index = json.loads((ui / "runs.json").read_text(encoding="utf-8"))
    files = {p.relative_to(root).as_posix() for p in ui.rglob("*") if p.is_file()}
    files.update(_run_files(index))
    files.add(settings["report"])
    for page in ui.glob("*.html"):
        for ref in REF.findall(page.read_text(encoding="utf-8")):
            files.add((pathlib.PurePosixPath("ui") / ref).as_posix())
    out = set()
    for name in files:
        rel = _rel(root, name)
        path = root / rel
        if not path.is_file():
            raise SiteError(f"missing file: {rel}")
        if path.suffix not in ALLOWED:
            raise SiteError(f"file type not carried by the site: {rel}")
        out.add(rel)
    return sorted(out)


def landing(root=ROOT):
    """index.html at the site root: forwards to ui/ and repeats the disclaimer in both languages."""
    strings = json.loads((root / "ui" / "strings.json").read_text(encoding="utf-8"))
    en, bm = strings["en"]["ui"], strings["bm"]["ui"]
    esc = html.escape
    return (
        "<!doctype html>\n"
        "<!-- Static replay of logs already committed in results/. No QNX software runs here. -->\n"
        '<html lang="en">\n<head>\n<meta charset="utf-8">\n'
        '<meta name="viewport" content="width=device-width, initial-scale=1">\n'
        '<meta name="color-scheme" content="dark">\n'
        '<meta http-equiv="refresh" content="0; url=ui/">\n'
        f"<title>{esc(en['doc_title'])}</title>\n"
        f"<meta name=\"description\" content=\"{esc(en['tagline'])} {esc(en['disclaimer'])}\">\n"
        '<link rel="icon" href="docs/media/logo.svg" type="image/svg+xml">\n'
        '<link rel="stylesheet" href="ui/style.css">\n</head>\n<body>\n<main id="main">\n'
        f"<h1><a href=\"ui/\">{esc(en['title'])}</a></h1>\n"
        f"<p class=\"disclaimer\" role=\"note\">{esc(en['disclaimer'])}</p>\n"
        f"<p class=\"disclaimer\" role=\"note\" lang=\"ms\">{esc(bm['disclaimer'])}</p>\n"
        "</main>\n</body>\n</html>\n"
    )


def build(out, root=ROOT):
    """Write the site into out (created or replaced). Returns the list of copied files."""
    files = collect(root)
    out = pathlib.Path(out)
    if out.exists():
        shutil.rmtree(out)
    for rel in files:
        dest = out / rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(root / rel, dest)
    (out / "index.html").write_text(landing(root), encoding="utf-8")
    (out / ".nojekyll").write_text("", encoding="utf-8")
    return files


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    mode = ap.add_mutually_exclusive_group(required=True)
    mode.add_argument("--out", help="directory to write the site into (replaced)")
    mode.add_argument("--check", action="store_true", help="verify the file list only")
    args = ap.parse_args(argv)
    try:
        files = collect() if args.check else build(args.out)
    except (SiteError, KeyError, OSError, ValueError) as exc:
        print(f"pages_site: {exc}", file=sys.stderr)
        return 1
    print(f"pages_site: {len(files)} files {'checked' if args.check else 'written to ' + args.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
