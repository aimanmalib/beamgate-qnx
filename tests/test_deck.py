# SPDX-License-Identifier: Apache-2.0
"""The slide deck (docs/deck.pdf) matches its build record, and its words follow the repository's rules.

The deck is printed by a separate deck tool from deck/kandungan.json. These checks read only committed files."""
import hashlib
import json
import pathlib
import re
import unittest

ROOT = pathlib.Path(__file__).resolve().parent.parent
DECK = ROOT / "deck"
PDF = ROOT / "docs" / "deck.pdf"
NUMBER = re.compile(r"\d[\d,]*(?:\.\d+)?")
PAGE_COUNTER = re.compile(r"\b\d{2} / \d{2}\b")
MAX_SLIDES = 12


def numbers(text):
    return {n.rstrip(",") for n in NUMBER.findall(PAGE_COUNTER.sub(" ", text))}


class DeckTest(unittest.TestCase):
    def setUp(self):
        self.record = json.loads((DECK / "JANA.json").read_text())
        self.content = json.loads((DECK / "kandungan.json").read_text())
        self.meta = json.loads((DECK / "meta.json").read_text())
        self.slide_text = " ".join(m["text"] for m in self.meta)

    def test_pdf_matches_build_record(self):
        self.assertEqual(self.record["pdf"], "docs/deck.pdf")
        self.assertEqual(hashlib.sha256(PDF.read_bytes()).hexdigest(), self.record["sha256_pdf"])
        source = (ROOT / self.record["kandungan"]["fail"]).read_bytes()
        self.assertEqual(hashlib.sha256(source).hexdigest(), self.record["kandungan"]["sha256"],
                         "deck/kandungan.json changed after the PDF was printed: print the deck again")

    def test_slide_count(self):
        self.assertEqual(self.record["slaid"], len(self.content["slaid"]))
        self.assertLessEqual(len(self.content["slaid"]), MAX_SLIDES)
        self.assertEqual(len(self.meta), len(self.content["slaid"]))

    def test_every_number_comes_from_a_source_file(self):
        sources = self.content["sumber"]
        self.assertEqual(sources, self.record["sumber"])
        allowed = numbers("\n".join((ROOT / s).read_text() for s in sources))
        missing = sorted(numbers(self.slide_text) - allowed)
        self.assertEqual(missing, [], "numbers on slides that no source file contains")

    def test_disclaimer_on_first_and_last_slide(self):
        first, last = self.meta[0]["text"], self.meta[-1]["text"]
        self.assertIn("Educational simulation, not a medical device.", first)
        self.assertIn("not a medical device", last)

    def test_no_historical_product_or_maker(self):
        # Decision 0013: the historical case is named in README.md and the submission text only, never on slides.
        for path in [DECK / "kandungan.json", DECK / "meta.json", DECK / "index.html"]:
            self.assertIsNone(re.search(r"therac|aecl|atomic energy of canada", path.read_text(), re.I), path.name)

    def test_no_timing_figures(self):
        self.assertIsNone(re.search(r"\d\s*(?:ms|µs|us|ns|seconds?|microseconds?|milliseconds?)\b", self.slide_text))
        self.assertIsNone(re.search(r"latency|jitter|faster than", self.slide_text, re.I))

    def test_theme_uses_dashboard_tokens(self):
        theme = (DECK / "tema.css").read_text()
        style = (ROOT / "ui" / "style.css").read_text()
        for token in re.findall(r"#[0-9a-f]{6}", theme):
            self.assertIn(token, style, "deck colours come from the dashboard palette")
        self.assertIn("../ui/fonts/atkinson-hyperlegible-next-latin.woff2", theme)


if __name__ == "__main__":
    unittest.main()
