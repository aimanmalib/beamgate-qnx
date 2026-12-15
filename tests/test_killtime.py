# SPDX-License-Identifier: Apache-2.0
"""The one timing result: my own code, from SIGKILL of the interlock to beam off (decision 0018).

The summary in results/timing/README.md must be what tools/killtime_report.py computes from the raw
log next to it, every run must end with the beam blocked, and the text must say what the number is
not. Ticks-only logs under results/qnx/ keep their own rule in test_qnx_results.py.
"""
import re
import statistics
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TIMING = ROOT / "results/timing"
RUN = re.compile(r"^run=(\d+) kill_to_beam_off_us=(\d+|none) reads=(\d+|none) rc=(\S+) outcome=(\S+) reason=(\S+)")


def runs(text):
    return [RUN.match(x).groups() for x in text.splitlines() if x.startswith("run=")]


class CommittedResult(unittest.TestCase):
    def setUp(self):
        self.log = (TIMING / "kill-interlock.log").read_text(encoding="utf-8")
        self.readme = (TIMING / "README.md").read_text(encoding="utf-8")

    def test_thirty_runs_all_blocked_and_timed(self):
        rs = runs(self.log)
        self.assertEqual([int(r[0]) for r in rs], list(range(1, 31)))
        for r in rs:
            self.assertEqual((r[3], r[4], r[5]), ("0", "BLOCKED", "heartbeat"), r)
            self.assertNotEqual(r[1], "none", r)

    def test_summary_is_computed_from_the_log(self):
        us = sorted(int(r[1]) for r in runs(self.log))
        want = f"min {us[0]} µs · median {int(statistics.median(us))} µs · max {us[-1]} µs"
        self.assertIn(want, self.readme)
        self.assertIn(f"runs: {len(us)} · beam dropped and timed: {len(us)}", self.readme)

    def test_header_names_target_repo_and_probe(self):
        head = [x for x in self.log.splitlines() if x.startswith("#")]
        self.assertRegex(head[0], r"^# target: QNX qnx-target 8\.0\.0 .* x86_64$")
        self.assertRegex(head[1], r"^# repo: [0-9a-f]{12}$")
        if (ROOT / ".git").exists():  # a git archive copy has no history to look in
            sha = subprocess.run(["git", "cat-file", "-e", head[1].split()[-1] + "^{commit}"], cwd=ROOT,
                                 capture_output=True)
            self.assertEqual(sha.returncode, 0, "repo sha in the log is not a commit here")
        self.assertIn("tools/qnx/killtime.c", head[2])

    def test_says_what_the_number_is_not(self):
        self.assertIn("my own code", self.readme)
        self.assertIn("emulated CPU", self.readme)
        self.assertIn("It is not a measurement of QNX", self.readme)
        self.assertNotRegex(self.readme, r"(?i)linux|faster|slower|than ")


class Report(unittest.TestCase):
    def test_report_from_a_frozen_raw_dir(self):
        with tempfile.TemporaryDirectory() as d:
            raw, out = Path(d, "kt"), Path(d, "out")
            raw.mkdir()
            ev = '{"tick":120,"src":"replay","ev":"outcome","outcome":"BLOCKED","reason":"heartbeat"}\n'
            for i, (t, rc) in enumerate([("kill_to_beam_off_us=300 reads=2\n", "0"),
                                         ("kill_to_beam_off_us=900 reads=5\n", "0"),
                                         ("", "2")], start=1):
                (raw / f"{i}.time").write_text(t)
                (raw / f"{i}.rc").write_text(rc + "\n")
                (raw / f"{i}.jsonl").write_text(ev if rc == "0" else "")
            (raw / "3.kerr").write_text("killtime: kill 7: No such process\n")
            p = subprocess.run([sys.executable, str(ROOT / "tools/killtime_report.py"), str(raw), "3",
                                "QNX qnx-target 8.0.0 x86_64", "abc", "def", "s.scn", str(out)],
                               capture_output=True, text=True)
            self.assertEqual(p.returncode, 1, p.stderr)  # one run not timed
            readme = (out / "README.md").read_text(encoding="utf-8")
            self.assertIn("runs: 3 · beam dropped and timed: 2 · run outcome `BLOCKED heartbeat`: 2", readme)
            self.assertIn("min 300 µs · median 600 µs · max 900 µs", readme)
            log = (out / "kill-interlock.log").read_text(encoding="utf-8")
            self.assertIn("run=3 kill_to_beam_off_us=none reads=none rc=2 outcome=none reason=none "
                          "note='killtime: kill 7: No such process'", log)


class ProbeStaysOutOfTheCore(unittest.TestCase):
    def test_clock_only_in_the_probe(self):
        src = (ROOT / "tools/qnx/killtime.c").read_text(encoding="utf-8")
        self.assertIn("CLOCK_MONOTONIC", src)
        for path in sorted((ROOT / "src").rglob("*.[ch]")):
            self.assertNotIn("killtime", path.read_text(encoding="utf-8"), path)


if __name__ == "__main__":
    unittest.main()
