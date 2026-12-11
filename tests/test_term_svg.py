# SPDX-License-Identifier: Apache-2.0
"""tools/term_svg.py draws captured text faithfully and escapes it."""
import importlib.util
import pathlib
import unittest
import xml.dom.minidom

ROOT = pathlib.Path(__file__).resolve().parent.parent
spec = importlib.util.spec_from_file_location("term_svg", ROOT / "tools/term_svg.py")
term_svg = importlib.util.module_from_spec(spec)
spec.loader.exec_module(term_svg)


class TermSvg(unittest.TestCase):
    def test_output_is_well_formed_and_escaped(self):
        svg = term_svg.render("t <&>", "echo", ["a < b & c", "OK"])
        doc = xml.dom.minidom.parseString(svg)
        texts = [n.firstChild.data for n in doc.getElementsByTagName("text") if n.firstChild]
        self.assertEqual(texts, ["t <&>", "$ echo", "a < b & c", "OK"])

    def test_colours_follow_outcome_words(self):
        self.assertEqual(term_svg.colour("test_x ... ok"), term_svg.OK)
        self.assertEqual(term_svg.colour("FAIL: test_y"), term_svg.BAD)
        self.assertEqual(term_svg.colour("plain"), term_svg.FG)

    def test_committed_media_are_well_formed(self):
        for path in sorted((ROOT / "docs/media").glob("*.svg")):
            xml.dom.minidom.parse(str(path))


if __name__ == "__main__":
    unittest.main()
