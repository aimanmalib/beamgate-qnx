# SPDX-License-Identifier: Apache-2.0
"""The submission text in docs/hantar/ must agree with the committed QNX run records.

Every count in HANTAR.md is recomputed here from results/qnx/RUN-<tag>.md, so a new run that changes
an outcome turns this test red until the text is updated. The text must also carry the disclaimer,
name the category, link only to files that exist, and name the historical case only in its one
sourced paragraph (decision 0013); the maker is named nowhere.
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
README = ROOT / "README.md"
# The one paragraph that names the historical case (decision 0013), verbatim in README.md and HANTAR.md.
HISTORY = (
    "Between June 1985 and January 1987 the Therac-25, a computer-controlled radiotherapy machine, "
    "massively overdosed six people. Leveson and Turner's investigation (IEEE Computer, 1993) traced the "
    "accidents to software: tasks that shared one setup record without protection, a setup check that a "
    "fast operator edit could slip past, a one-byte counter that wrapped to zero and skipped a safety "
    "check, and no independent hardware interlock to catch any of it."
)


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
        # A missed expect line may only differ in the named reason of a BLOCKED beamgate run (the safe
        # side), and that scenario must be explained in ADR 0007.
        adr = (ROOT / "docs/decisions/0007-ai-adversary.md").read_text(encoding="utf-8")
        for tag in SETS + ("tutorial",):
            for line in (RUNS / f"RUN-{tag}.md").read_text(encoding="utf-8").splitlines():
                if ROW.match(line) and "expect met |" not in line:
                    m = ROW.match(line)
                    self.assertEqual((m["design"], m["outcome"]), ("beamgate", "BLOCKED"), line)
                    self.assertIn(m["scn"].rsplit("/", 1)[-1].removesuffix(".scn"), adr, line)

    def test_run_claim_counts_the_combined_record(self):
        # The text states how many QNX runs met their expectation, counted from results/qnx/RUN.md,
        # and names every miss in the same sentence. "outcome matches" overclaimed it.
        lines = [l for l in (RUNS / "RUN.md").read_text(encoding="utf-8").splitlines() if ROW.match(l)]
        met = sum(1 for l in lines if "expect met |" in l)
        missed = [ROW.match(l)["scn"].rsplit("/", 1)[-1].removesuffix(".scn") for l in lines if "expect met |" not in l]
        claim = f"{met} of the {len(lines)} QNX runs met their expected outcome."
        readme = " ".join(README.read_text(encoding="utf-8").split())
        for name, body in (("HANTAR", " ".join(self.desc.split())), ("README", readme)):
            self.assertIn(claim, body, name)
            sentence = body.split(claim, 1)[1].split(". ", 1)[0]
            for scn in missed:
                self.assertIn(f"`{scn}`", sentence, name)
        for name, body in (("HANTAR", HANTAR.read_text(encoding="utf-8")), ("README", readme)):
            self.assertNotIn("outcome matches", " ".join(body.split()), name)

    def test_adversary_is_called_seeded_not_ai(self):
        # The recorded corpus comes from a seeded generator; the optional model path never produced it.
        # The video and its description mirror the uploaded cut and are left as they are.
        public = ("docs/hantar/HANTAR.md", "README.md", "docs/hantar/BORANG.md", "docs/tutorial.md",
                  "docs/gallery/devpost/gallery.json", "docs/gallery/devpost/README.md", "ui/strings.json")
        for rel in public:
            body = " ".join((ROOT / rel).read_text(encoding="utf-8").split()).lower()
            self.assertNotIn("ai adversary", body, rel)
            self.assertNotIn("penyerang ai", body, rel)


    def test_licence_line_quotes_forum_45882(self):
        # The organiser forbids evaluations of QNX's own software only; the figures here are for our own code.
        line = ("QNX asks entries not to publish evaluations of QNX's own software (forum topic 45882). "
                "Every figure here is for beamgate's own code.")
        hantar = HANTAR.read_text(encoding="utf-8")
        challenges = hantar[hantar.index("## Challenges I ran into"):]
        challenges = challenges[:challenges.index("\n## ", 1)]
        self.assertIn(line, " ".join(challenges.split()))
        readme = " ".join(README.read_text(encoding="utf-8").split())
        self.assertGreaterEqual(readme.count(line), 2)
        for body in (hantar, readme):
            self.assertNotIn("benchmark", body.lower())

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
        # The case is named once, in the first Inspiration paragraph, as a sourced historical reference
        # (decision 0013). The maker is named nowhere, and the video description names neither.
        self.assertIsNone(re.search(r"therac|aecl|atomic energy of canada", self.yt, re.I))
        self.assertIsNone(re.search(r"aecl|atomic energy of canada", self.text, re.I))
        first = self.text.split("## Inspiration\n\n", 1)[1].split("\n\n", 1)[0]
        self.assertEqual(first, HISTORY)
        self.assertIsNone(re.search(r"therac", self.text.replace(HISTORY, ""), re.I))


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


class ReadmeHistory(unittest.TestCase):
    def setUp(self):
        self.text = README.read_text(encoding="utf-8")

    def test_first_prose_paragraph_is_the_historical_case(self):
        # Headings, HTML, lists, tables and the bold disclaimer line are not prose. The paragraph sits below the
        # first screen, which keeps to short sentences (decision 0013).
        skip = ("<", "#", "**Educational", "!", "|", "-", "```")
        prose = [p.strip() for p in re.split(r"\n\s*\n", self.text) if p.strip() and not p.lstrip().startswith(skip)]
        self.assertEqual(prose[0], HISTORY)
        self.assertIn("## Why\n\n" + HISTORY + "\n", self.text)
        self.assertNotIn("In the 1980s a radiotherapy machine", self.text)

    def test_no_maker_named(self):
        self.assertIsNone(re.search(r"aecl|atomic energy of canada", self.text, re.I))


class HeroLinks(unittest.TestCase):
    """The first lines of the README reach the video, the slides and the hosted replay."""

    PAGES = "https://aimanmalib.github.io/beamgate-qnx/"

    def test_readme_hero_links_video_slides_and_replay(self):
        top = "\n".join((ROOT / "README.md").read_text(encoding="utf-8").splitlines()[:25])
        self.assertRegex(top, r"youtu\.be/[A-Za-z0-9_-]{11}")
        self.assertRegex(top, r"\b\d+ s\b")
        self.assertIn('href="docs/deck.pdf"', top)
        self.assertIn(self.PAGES, top)
        self.assertTrue((ROOT / "docs" / "deck.pdf").is_file())

    def test_hantar_links_list_replay_and_slides(self):
        links = HANTAR.read_text(encoding="utf-8").split("## Links", 1)[1].split("\n## ", 1)[0]
        self.assertIn(self.PAGES, links)
        self.assertIn("/blob/main/docs/deck.pdf", links)
        borang = (ROOT / "docs" / "hantar" / "BORANG.md").read_text(encoding="utf-8")
        row = next(line for line in borang.splitlines() if "Try it out" in line)
        self.assertIn(self.PAGES, row)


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
