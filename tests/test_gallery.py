# SPDX-License-Identifier: Apache-2.0
"""The 3:2 submission gallery: every card is built from committed files. No browser needed."""
import copy
import importlib.util
import io
import json
import pathlib
import re
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout

ROOT = pathlib.Path(__file__).resolve().parent.parent
spec = importlib.util.spec_from_file_location("gallery", ROOT / "tools" / "gallery.py")
gallery = importlib.util.module_from_spec(spec)
spec.loader.exec_module(gallery)

NUMBER = re.compile(r"\d+(?:\.\d+)?")


def quiet(fn, *args):
    with redirect_stdout(io.StringIO()), redirect_stderr(io.StringIO()):
        return fn(*args)


class GallerySet(unittest.TestCase):
    def setUp(self):
        self.cfg = gallery.load()
        self.cards = self.cfg["cards"]

    def test_valid_and_size(self):
        gallery.validate(self.cfg)
        self.assertTrue(6 <= len(self.cards) <= 8)
        self.assertEqual(self.cfg["size"], [1500, 1000])
        self.assertLessEqual(self.cfg["caption_max"], 119)

    def test_terminal_lines_are_lines_of_their_source(self):
        n = 0
        for c in self.cards:
            if c["kind"] != "terminal":
                continue
            for log, _, lines in gallery.blocks(c):
                have = set((ROOT / log).read_text(encoding="utf-8").splitlines())
                for l in lines:
                    if l != gallery.GAP:
                        self.assertIn(l, have, f"{c['id']}: {l!r} is not a line of {log}")
                        n += 1
        self.assertGreater(n, 20)

    def test_caption_numbers_come_from_sources(self):
        for c in self.cards:
            text = "\n".join((ROOT / s).read_text(encoding="utf-8") for s in gallery.sources(c))
            for num in NUMBER.findall(c["caption"]):
                self.assertIn(num, text, f"{c['id']}: {num} is not in {gallery.sources(c)}")

    def test_no_timing_or_historical_names(self):
        forbid = re.compile(r"therac|aecl|atomic energy of canada", re.I)
        for c in self.cards:
            texts = [c["title"], c["caption"]]
            if c["kind"] == "terminal":
                texts += [l for _, _, ls in gallery.blocks(c) for l in ls]
            for t in texts:
                self.assertIsNone(gallery.TIMING.search(t), f"{c['id']}: {t!r}")
                self.assertIsNone(forbid.search(t), f"{c['id']}: {t!r}")

    def test_png_files_match_cards(self):
        pngs = sorted(p.name for p in gallery.GALLERY.glob("*.png"))
        self.assertEqual(pngs, sorted(f"{c['id']}.png" for c in self.cards))
        for name in pngs:
            data = (gallery.GALLERY / name).read_bytes()
            self.assertEqual(gallery.png_size(data), (1500, 1000), name)
            self.assertLessEqual(len(data), gallery.MAX_BYTES, name)

    def test_page_cards_name_a_recorded_run(self):
        runs = json.loads((ROOT / "ui/runs.json").read_text(encoding="utf-8"))
        ends = {(g["id"], r["scenario"]): r["end"] for g in runs["groups"] for r in g["runs"]}
        langs = set(json.loads((ROOT / "ui/strings.json").read_text(encoding="utf-8"))) - {"_note"}
        pages = [c for c in self.cards if c["kind"] == "page"]
        self.assertTrue(pages)
        for c in pages:
            m = re.fullmatch(r"([a-z]+)/([a-z0-9-]+)@(\d+)", c["hash"])
            self.assertIsNotNone(m, c["id"])
            key = (m[1], m[2])
            self.assertIn(key, ends, c["id"])
            self.assertTrue(0 < int(m[3]) <= ends[key], c["id"])
            self.assertIn(c["lang"], langs)
            self.assertIn(m[2], c["source"], c["id"])

    def test_first_card_is_the_dashboard(self):
        self.assertEqual(self.cards[0]["kind"], "page")

    def test_check_is_current(self):
        self.assertEqual(gallery.check(self.cfg), [])
        self.assertEqual(quiet(gallery.main, ["--check"]), 0)

    def test_check_wants_every_png(self):
        with tempfile.TemporaryDirectory() as d:
            for f in gallery.GALLERY.iterdir():
                if f.name != self.cards[-1]["id"] + ".png":
                    (pathlib.Path(d) / f.name).write_bytes(f.read_bytes())
            real, gallery.GALLERY = gallery.GALLERY, pathlib.Path(d)
            try:
                self.assertIn(self.cards[-1]["id"] + ".png", gallery.check(self.cfg))
            finally:
                gallery.GALLERY = real


class CardPages(unittest.TestCase):
    def test_html_only_is_self_contained_with_disclaimer(self):
        cfg = gallery.load()
        ui = json.loads((ROOT / "ui/strings.json").read_text(encoding="utf-8"))
        with tempfile.TemporaryDirectory() as d:
            self.assertEqual(quiet(gallery.main, ["--html-only", d]), 0)
            files = sorted(pathlib.Path(d).glob("*.html"))
            self.assertEqual([f.stem for f in files], sorted(c["id"] for c in cfg["cards"]))
            for c in cfg["cards"]:
                page = (pathlib.Path(d) / f"{c['id']}.html").read_text(encoding="utf-8")
                self.assertIn("not a medical device", page, c["id"])
                self.assertIn(ui["en"]["ui"]["disclaimer"], page, c["id"])
                self.assertIsNone(re.search(r"(src|href)=\"https?:|url\(\"?https?:|@import", page), c["id"])

    def test_json_lines_wrap_only_after_a_comma(self):
        out = gallery.breakable('{"ev":"<b class="s">beam-open-denied</b>","n":1}')
        self.assertNotIn("<wbr>beam", out)
        self.assertEqual(out.count("<wbr>"), 1)


class Refusals(unittest.TestCase):
    """The tool fails, by name, instead of drawing something untrue."""

    def setUp(self):
        self.cfg = copy.deepcopy(gallery.load())

    def refused(self, needle):
        with self.assertRaises(gallery.GalleryError) as e:
            gallery.validate(self.cfg)
        self.assertIn(needle, str(e.exception))

    def terminal(self):
        return next(c for c in self.cfg["cards"] if c["kind"] == "terminal")

    def test_pattern_without_a_match(self):
        self.terminal()["blocks"][0]["pick"] = ["^no such line in any log$"]
        self.refused("matches no line")

    def test_caption_too_long(self):
        self.cfg["cards"][1]["caption"] = "x" * 120
        self.refused("caption is 120 characters")

    def test_timing_in_caption(self):
        self.cfg["cards"][1]["caption"] = "It answered in 3 seconds."
        self.refused("timing figure")

    def test_historical_name(self):
        self.cfg["cards"][1]["title"] = "Like the AECL machine"
        self.refused("forbidden name")

    def test_card_count(self):
        self.cfg["cards"] = self.cfg["cards"][:5]
        self.refused("5 cards")

    def test_picked_lines_keep_order_and_mark_gaps(self):
        lines = gallery.pick("results/qnx/RUN-history.md", ["^- target: ", "^- processes left"])
        self.assertEqual(len(lines), 3)
        self.assertEqual(lines[1], gallery.GAP)


if __name__ == "__main__":
    unittest.main()
