# SPDX-License-Identifier: Apache-2.0
"""Replay dashboard (ui/): text in both languages, index in step with results, no network, lamp logic."""
import json
import pathlib
import re
import shutil
import subprocess
import sys
import unittest

ROOT = pathlib.Path(__file__).resolve().parent.parent
UI = ROOT / "ui"
STRINGS = json.loads((UI / "strings.json").read_text(encoding="utf-8"))
SETTINGS = json.loads((UI / "settings.json").read_text(encoding="utf-8"))
INDEX = json.loads((UI / "runs.json").read_text(encoding="utf-8"))
LOGS = sorted((ROOT / "results" / "qnx").glob("*.jsonl"))
SKIP_EV = {"header", "start"}


def log_values():
    """Every value from the run logs that the dashboard has to put into words."""
    seen = {k: set() for k in ("ev", "key", "role", "fault", "reason", "hazard")}
    for path in LOGS:
        for line in path.read_text(encoding="utf-8").splitlines():
            ev = json.loads(line)
            if ev["ev"] not in SKIP_EV:
                seen["ev"].add(ev["ev"])
            for k in ("key", "role", "fault", "reason", "hazard"):
                if k in ev:
                    seen[k].add(ev[k])
            if ev["ev"] == "forge":
                seen["role"].add(ev["src"])
            if "forged-by" in ev:
                seen["ev"].add(ev["ev"] + "-forged")
                seen["role"].add(ev["forged-by"])
            if ev["ev"] == "key" and "value" in ev:
                seen["ev"].add("key_value")
    return seen


class StringsTest(unittest.TestCase):
    def test_both_languages_have_the_same_keys(self):
        for lang in SETTINGS["langs"]:
            self.assertIn(lang, STRINGS)
        en = STRINGS["en"]
        for section, table in en.items():
            for lang in SETTINGS["langs"]:
                self.assertEqual(set(table), set(STRINGS[lang][section]), f"{lang}.{section}")
                for key, text in STRINGS[lang][section].items():
                    self.assertTrue(text.strip(), f"{lang}.{section}.{key} is empty")
                    self.assertEqual(sorted(re.findall(r"\{(\w+)\}", text)),
                                     sorted(re.findall(r"\{(\w+)\}", table[key])),
                                     f"{lang}.{section}.{key} placeholders differ from en")

    def test_every_log_value_has_words(self):
        en = STRINGS["en"]
        for section, values in log_values().items():
            for v in values:
                self.assertIn(v, en[section], f"{section} '{v}' from results/qnx has no text in ui/strings.json")

    def test_every_marked_element_has_text(self):
        html = (UI / "index.html").read_text(encoding="utf-8")
        keys = re.findall(r'data-t(?:-label)?="([a-z]+)\.([^"]+)"', html)
        self.assertGreater(len(keys), 20)
        for section, key in keys:
            self.assertIn(key, STRINGS["en"][section], f"index.html uses missing {section}.{key}")
        js = (UI / "app.js").read_text(encoding="utf-8") + (UI / "view.js").read_text(encoding="utf-8")
        for key in re.findall(r'\bT\("([a-z_]+)"', js):
            self.assertIn(key, STRINGS["en"]["ui"], f"script uses missing ui.{key}")
        for prefix in ("lamp", "outcome", "proc", "group", "group_note", "lane", "lane_note"):
            self.assertTrue(any(k.startswith(prefix + ".") for k in STRINGS["en"]["ui"]), prefix)

    def test_disclaimer_is_on_the_page_in_both_languages(self):
        html = (UI / "index.html").read_text(encoding="utf-8")
        self.assertIn('class="disclaimer"', html)
        self.assertIn("not a medical device", STRINGS["en"]["ui"]["disclaimer"])
        self.assertIn("bukan peranti perubatan", STRINGS["bm"]["ui"]["disclaimer"])


class FilesTest(unittest.TestCase):
    def test_index_is_current(self):
        rc = subprocess.run([sys.executable, str(ROOT / "tools" / "ui_index.py"), "--check"]).returncode
        self.assertEqual(rc, 0, "run python3 tools/ui_index.py")

    def test_index_points_at_files_that_exist(self):
        groups = {g["id"]: g for g in INDEX["groups"]}
        self.assertEqual(set(groups), {"history", "faults", "adversary"})
        for g in INDEX["groups"]:
            for r in g["runs"]:
                self.assertTrue((ROOT / r["source"]).is_file(), r["source"])
                for d in ("legacy", "beamgate"):
                    self.assertTrue((ROOT / r[d]["file"]).is_file(), r[d]["file"])
        group, scenario = SETTINGS["default_run"].split("/")
        self.assertIn(scenario, [r["scenario"] for r in groups[group]["runs"]])
        self.assertTrue((ROOT / SETTINGS["report"]).is_file())

    def test_no_network_and_no_product_names(self):
        for path in sorted(UI.iterdir()):
            if path.suffix not in (".html", ".js", ".css", ".json"):
                continue
            text = path.read_text(encoding="utf-8")
            for pattern, what in ((r"https?://", "reaches the network"),
                                  (r"(?i)therac|aecl", "names a real product"),
                                  (r"[0-9] ?(ms|µs|us|ns)\b", "carries a timing figure")):
                hit = re.search(pattern, text)
                self.assertIsNone(hit, f"{path.name} {what}: {hit and hit.group(0)}")

    def test_fonts_are_local_and_licensed(self):
        css = (UI / "style.css").read_text(encoding="utf-8")
        for url in re.findall(r'url\("([^"]+)"\)', css):
            self.assertTrue((UI / url).is_file(), url)
        self.assertIn("SIL Open Font License", (UI / "fonts" / "OFL.txt").read_text(encoding="utf-8"))


@unittest.skipUnless(shutil.which("node"), "node is not installed")
class LampTest(unittest.TestCase):
    """replay.js reads the logs the same way the C core judged them: at the last tick the lamp
    is red exactly when the run's outcome is UNSAFE, and a BLOCKED beamgate run never shows beam on."""

    def test_lamp_matches_outcome_for_every_run(self):
        script = r"""
const R = require(process.argv[1]); const fs = require('fs');
const out = [];
for (const f of process.argv.slice(2)) {
  const {events} = R.parse(fs.readFileSync(f, 'utf8'));
  const o = events.find(e => e.ev === 'outcome');
  const s = R.stateAt(events, o.tick, ['console']);
  out.push([f, o.outcome, s.lamp, s.outcome ? s.outcome.outcome : null]);
}
console.log(JSON.stringify(out));
"""
        res = subprocess.run(["node", "-e", script, str(UI / "replay.js"), *map(str, LOGS)],
                             capture_output=True, text=True, check=True)
        rows = json.loads(res.stdout)
        self.assertEqual(len(rows), len(LOGS))
        for f, outcome, lamp, seen in rows:
            self.assertEqual(seen, outcome, f)
            self.assertEqual(lamp == "unsafe", outcome == "UNSAFE", f"{f}: lamp {lamp} for {outcome}")
            if outcome != "UNSAFE":
                self.assertNotEqual(lamp, "on", f"{f}: beam still on at the end")


if __name__ == "__main__":
    unittest.main()
