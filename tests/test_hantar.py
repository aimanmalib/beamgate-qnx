# SPDX-License-Identifier: Apache-2.0
"""The submission text in docs/hantar/ must agree with the committed QNX run records.

Every count in HANTAR.md is recomputed here from results/qnx/RUN-<tag>.md, so a new run that changes
an outcome turns this test red until the text is updated. The text must also carry the disclaimer,
name the category, link only to files that exist, and name no historical product or maker.
"""
import re
import unittest

from tests.test_history import ROOT

HANTAR = ROOT / "docs/hantar/HANTAR.md"
YOUTUBE = ROOT / "docs/hantar/youtube-description.txt"
RUNS = ROOT / "results/qnx"
ROW = re.compile(r"^\| `(?P<scn>[^`]+)` \| (?P<design>legacy|beamgate) \| (?P<outcome>[A-Z]+)\b")
REPO_LINK = re.compile(r"https://github\.com/aimanmalib/beamgate-qnx/blob/main/([^\s)]+)")
SETS = ("history", "faults", "adversary")


def rows(tag):
    out = []
    for line in (RUNS / f"RUN-{tag}.md").read_text(encoding="utf-8").splitlines():
        m = ROW.match(line)
        if m:
            out.append((m["scn"], m["design"], m["outcome"]))
    return out


def unsafe(tag, design):
    return sum(1 for _, d, o in rows(tag) if d == design and o == "UNSAFE")


def scenarios(tag):
    return len({s for s, _, _ in rows(tag)})


def description(text):
    start, end = text.index("<!-- huraian mula -->"), text.index("<!-- huraian akhir -->")
    return text[start:end]


class HantarCounts(unittest.TestCase):
    def setUp(self):
        self.text = HANTAR.read_text(encoding="utf-8")
        self.desc = description(self.text)

    def test_table_rows_match_run_records(self):
        for tag in SETS:
            n = scenarios(tag)
            self.assertGreater(n, 0, tag)
            line = next((l for l in self.desc.splitlines() if l.startswith("|") and f"of {n} |" in l), None)
            self.assertIsNotNone(line, f"no table row for {tag} ({n} scenarios)")
            cells = [c.strip() for c in line.strip("|").split("|")]
            self.assertEqual(cells[1], f"{unsafe(tag, 'legacy')} of {n}", tag)
            self.assertEqual(cells[2], f"{unsafe(tag, 'beamgate')} of {n}", tag)

    def test_totals_match_run_records(self):
        tags = SETS + ("tutorial",)
        runs = sum(len(rows(t)) for t in tags)
        scns = sum(scenarios(t) for t in tags)
        bg_runs = sum(1 for t in tags for _, d, _ in rows(t) if d == "beamgate")
        bg_unsafe = sum(unsafe(t, "beamgate") for t in tags)
        legacy_unsafe = sum(unsafe(t, "legacy") for t in SETS)
        legacy_runs = sum(1 for t in SETS for _, d, _ in rows(t) if d == "legacy")
        self.assertIn(f"I made {runs} recorded runs of {scns} scenarios", self.desc)
        self.assertIn(f"unsafe beam in {bg_unsafe} of its {bg_runs} runs", self.desc)
        self.assertIn(f"unsafe beam in {legacy_unsafe} of {legacy_runs}", self.desc)
        self.assertIn(f"{runs} recorded runs on the target", self.desc)
        self.assertEqual(bg_unsafe, 0)

    def test_misses_are_named_reasons_recorded_in_a_decision(self):
        # "Every QNX outcome matches the host run": a missed expect line may only differ in the
        # named reason of a BLOCKED beamgate run, and that scenario must be explained in ADR 0007.
        adr = (ROOT / "docs/decisions/0007-ai-adversary.md").read_text(encoding="utf-8")
        for tag in SETS + ("tutorial",):
            for line in (RUNS / f"RUN-{tag}.md").read_text(encoding="utf-8").splitlines():
                if ROW.match(line) and "expect met |" not in line:
                    m = ROW.match(line)
                    self.assertEqual((m["design"], m["outcome"]), ("beamgate", "BLOCKED"), line)
                    self.assertIn(m["scn"].rsplit("/", 1)[-1].removesuffix(".scn"), adr, line)


class HantarRules(unittest.TestCase):
    def setUp(self):
        self.text = HANTAR.read_text(encoding="utf-8")
        self.yt = YOUTUBE.read_text(encoding="utf-8")

    def test_disclaimer_and_category(self):
        for body in (description(self.text), self.yt):
            self.assertIn("Educational simulation, not a medical device.", body)
        self.assertIn("Robotics & Medical", self.text)
        self.assertIn("Robotics & Medical", self.yt)

    def test_no_historical_product_or_maker(self):
        for body in (self.text, self.yt):
            self.assertIsNone(re.search(r"therac|aecl|atomic energy of canada", body, re.I))

    def test_no_timing_figures(self):
        for body in (self.text, self.yt):
            self.assertIsNone(re.search(r"\b\d+(\.\d+)?\s*(ms|µs|us|ns|milliseconds?|microseconds?)\b", body))

    def test_repo_links_exist(self):
        links = REPO_LINK.findall(self.text + self.yt)
        self.assertGreater(len(links), 0)
        for path in links:
            self.assertTrue((ROOT / path).exists(), path)

    def test_named_files_exist(self):
        for path in set(re.findall(r"\b((?:src|config|docs|tests|scripts)/[\w./-]+\.(?:c|h|conf|md|py|sh))\b", self.text)):
            self.assertTrue((ROOT / path).exists(), path)
        for name in re.findall(r"`((?:qnx-(?:sync|build|run))\.sh)`", self.text):
            self.assertTrue((ROOT / "scripts" / name).exists(), name)


if __name__ == "__main__":
    unittest.main()


VIDEO = re.compile(r"https://(?:youtu\.be/|www\.youtube\.com/watch\?v=)[A-Za-z0-9_-]{11}\b")


class VideoLink(unittest.TestCase):
    """README and HANTAR.md point at one demo video, the same link in both."""

    def test_one_video_link_shared_by_readme_and_hantar(self):
        readme = set(VIDEO.findall((ROOT / "README.md").read_text(encoding="utf-8")))
        hantar = set(VIDEO.findall(HANTAR.read_text(encoding="utf-8")))
        self.assertEqual(len(readme), 1, readme)
        self.assertEqual(readme, hantar)

    def test_no_video_placeholder_left(self):
        self.assertNotIn("link is added here", HANTAR.read_text(encoding="utf-8"))
