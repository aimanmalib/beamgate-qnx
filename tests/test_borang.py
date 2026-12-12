# SPDX-License-Identifier: Apache-2.0
"""docs/hantar/BORANG.md lists the gallery exactly as docs/gallery/devpost/gallery.json defines it."""
import json
import re
import unittest

from tests.test_history import ROOT

BORANG = ROOT / "docs/hantar/BORANG.md"
HANTAR = ROOT / "docs/hantar/HANTAR.md"
GALLERY = ROOT / "docs/gallery/devpost"
ROW = re.compile(r"^\| (?P<img>[\w.-]+\.png) \| (?P<cap>.+) \|$")


class Borang(unittest.TestCase):
    def setUp(self):
        self.text = BORANG.read_text(encoding="utf-8")
        self.cfg = json.loads((GALLERY / "gallery.json").read_text(encoding="utf-8"))
        self.rows = [(m["img"], m["cap"]) for m in map(ROW.match, self.text.splitlines()) if m]

    def test_gallery_rows_equal_config_in_order(self):
        want = [(f"{c['id']}.png", c["caption"]) for c in self.cfg["cards"]]
        self.assertEqual(self.rows, want)

    def test_every_png_listed_once_and_exists(self):
        names = [img for img, _ in self.rows]
        self.assertEqual(len(names), len(set(names)))
        self.assertEqual(sorted(names), sorted(p.name for p in GALLERY.glob("*.png")))
        self.assertIn(f"The {len(names)} PNG files in `docs/gallery/devpost/`", self.text)

    def test_thumbnail_is_first_card(self):
        first = self.cfg["cards"][0]["id"]
        self.assertIn(f"| Thumbnail | image file | `docs/gallery/devpost/{first}.png` |", self.text)

    def test_caption_limit(self):
        limit = self.cfg["caption_max"]
        self.assertLessEqual(limit, 119)
        for img, cap in self.rows:
            self.assertLessEqual(len(cap), limit, img)

    def test_hantar_sections_exist(self):
        hantar = HANTAR.read_text(encoding="utf-8")
        for name in re.findall(r'`HANTAR\.md`, section "([^"]+)"', self.text):
            self.assertIn(f"\n## {name}\n", hantar, name)
        self.assertIn("<!-- huraian mula -->", hantar)

    def test_no_historical_name_or_timing_figure(self):
        self.assertIsNone(re.search(r"therac|aecl|atomic energy of canada", self.text, re.I))
        self.assertIsNone(re.search(r"\b\d+(\.\d+)?\s*(ms|µs|us|ns|milliseconds?|microseconds?)\b", self.text))


if __name__ == "__main__":
    unittest.main()
