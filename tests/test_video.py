# SPDX-License-Identifier: Apache-2.0
"""The demo video's terminal take: event printer, take trimming, and the steps it plays.

The take itself is recorded against a real QNX target (video/record.sh); these tests keep the
pieces honest on the host: every scenario the steps play exists, every printed outcome is the one
in the committed QNX log, and trimming never moves a mark past the output that follows it.
"""
import contextlib
import importlib.util
import io
import re
import unittest

from tests.test_history import ROOT

QNX = ROOT / "results/qnx"
STEPS = ROOT / "video/steps.txt"


def load(path, name):
    spec = importlib.util.spec_from_file_location(name, ROOT / path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


show = load("tools/show_events.py", "show_events")
trim = load("video/trim_cast.py", "trim_cast")


def printed(*files):
    buf = io.StringIO()
    with contextlib.redirect_stdout(buf):
        show.main([str(QNX / f) for f in files])
    return buf.getvalue()


class ShowEvents(unittest.TestCase):
    def test_edit_race_outcomes_match_the_qnx_logs(self):
        out = printed("history-edit-race-legacy.jsonl", "history-edit-race-beamgate.jsonl")
        self.assertIn("=> legacy: UNSAFE no-target  (dose delivered 400)", out)
        self.assertIn("=> beamgate: BLOCKED token-stale  (dose delivered 0)", out)
        self.assertIn("tick   0  operator key mode X, energy 25, dose 200", out)

    def test_forged_beam_open_is_shown_as_refused(self):
        out = printed("faults-forge-beam-beamgate.jsonl")
        self.assertIn("console tries to open /dev/beamgate/beam: EPERM", out)
        self.assertIn("resource manager refused the open: EPERM", out)

    def test_every_logged_event_kind_has_a_line_or_is_left_out_on_purpose(self):
        left_out = set()
        for f in QNX.glob("*.jsonl"):
            for e in (__import__("json").loads(s) for s in f.read_text(encoding="utf-8").splitlines()):
                if e["ev"] not in ("header", "start", "outcome") and show.describe(e) is None:
                    left_out.add(e["ev"])
        self.assertEqual(left_out, set())

    def test_color_is_off_unless_asked(self):
        self.assertNotIn("\033[", printed("faults-console-killed-beamgate.jsonl"))


class TrimCast(unittest.TestCase):
    EVENTS = [[0.5, "o", "a"], [1.0, "o", "b"], [6.0, "o", "c"], [6.5, "o", "d"], [20.0, "o", "e"]]

    def test_gaps_are_capped(self):
        out, _ = trim.shorten(self.EVENTS, 1.0)
        self.assertEqual([e[0] for e in out], [0.5, 1.0, 2.0, 2.5, 3.5])
        self.assertEqual([e[2] for e in out], ["a", "b", "c", "d", "e"])

    def test_marks_move_with_the_output(self):
        _, moved = trim.shorten(self.EVENTS, 1.0)
        self.assertEqual([moved(t) for t in (0.7, 3.0, 6.0, 6.2, 10.0, 20.0)], [0.7, 2.0, 2.0, 2.2, 3.5, 3.5])

    def test_marks_file(self):
        self.assertEqual(trim.read_marks("race 1.5\nkill 30.25\n"), {"race": 1.5, "kill": 30.25})


    def test_last_screen_is_held(self):
        import json  # noqa: PLC0415
        import tempfile  # noqa: PLC0415
        with tempfile.TemporaryDirectory() as d:
            cast, marks = f"{d}/in.cast", f"{d}/m.txt"
            with open(cast, "w", encoding="utf-8") as f:
                f.write('{"version": 2}\n[0.5, "o", "a"]\n[9.0, "o", "0\\r\\n"]\n')
            with open(marks, "w", encoding="utf-8") as f:
                f.write("end 9.5\n")
            with contextlib.redirect_stdout(io.StringIO()):
                trim.main([cast, marks, f"{d}/out.cast", f"{d}/out.json", "--idle", "1", "--hold", "2"])
            rows = [json.loads(r) for r in open(f"{d}/out.cast", encoding="utf-8").read().splitlines()[1:]]
        self.assertEqual([r[0] for r in rows], [0.5, 1.5, 3.5])  # the final output stays on screen 2 s


class Film(unittest.TestCase):
    """video/filem.json and video/skrip.json say what results/qnx/RUN-adversary.md says."""

    def setUp(self):
        import json  # noqa: PLC0415
        self.film = json.loads((ROOT / "video/filem.json").read_text(encoding="utf-8"))
        self.script = json.loads((ROOT / "video/skrip.json").read_text(encoding="utf-8"))
        rows = re.findall(r"^\| `scenarios/generated/fuzz/fz1-(\d+)\.scn` \| (legacy|beamgate) \| ([A-Z]+)",
                          (QNX / "RUN-adversary.md").read_text(encoding="utf-8"), re.M)
        self.n = len({r[0] for r in rows})
        self.bad = {d: sorted(int(r[0]) for r in rows if r[1] == d and r[2] == "UNSAFE") for d in ("legacy", "beamgate")}

    def test_counts_on_screen_match_the_qnx_run(self):
        t = self.film["teks"]
        self.assertEqual(int(t["korpus"]), self.n)
        self.assertEqual(int(t["rosak_monolith"]), len(self.bad["legacy"]))
        self.assertEqual(int(t["rosak_beamgate"]), len(self.bad["beamgate"]))
        self.assertEqual([int(x) for x in t["rosak_senarai"].split(",")], self.bad["legacy"])

    def test_counts_spoken_match_the_qnx_run(self):
        line = next(b["sari"] for b in self.script["baris"] if b["id"] == "angka")
        self.assertIn(f"Of {self.n} generated scenarios", line)
        self.assertIn(f"{len(self.bad['legacy'])} are unsafe on the monolith", line)
        self.assertEqual(len(self.bad["beamgate"]), 0)
        self.assertIn("None are unsafe on beamgate", line)

    def test_every_voice_line_is_placed_once_in_order(self):
        ids = [b["id"] for b in self.script["baris"]]
        placed = [v["id"] for v in self.film["suara"]]
        self.assertEqual(placed, ids)
        starts = [v["mula"] for v in self.film["suara"]]
        self.assertEqual(starts, sorted(starts))
        self.assertLess(self.film["tempoh"], 180)

    def test_terminal_cuts_stay_inside_the_take(self):
        t = self.film["teks"]
        for i in range(1, 5):
            self.assertGreaterEqual(float(t[f"t{i}_m"]), 0)
            self.assertGreater(float(t[f"t{i}_d"]), 0)
        starts = [float(t[f"t{i}_m"]) for i in range(1, 5)]
        self.assertEqual(starts, sorted(starts))

    def test_video_text_carries_the_disclaimer_and_no_ai_voice_label(self):
        t = self.film["teks"]
        self.assertIn("Not a medical device", t["penafian"])
        self.assertIn("not a medical device", self.script["baris"][0]["sari"])
        tmpl = (ROOT / "video/index.tmpl").read_text(encoding="utf-8")
        self.assertIn("{{penafian}}", tmpl)
        self.assertNotIn("label_ai", tmpl)


class Subtitles(unittest.TestCase):
    def test_srt_from_captions(self):
        srt = load("video/srt.py", "srt")
        page = ('<div id="cap-a-0" class="clip cap" data-start="0.75" data-duration="1.26" data-track-index="30">'
                '<span>Same keystrokes.</span></div>'
                '<div id="cap-b-0" class="clip cap" data-start="61.5" data-duration="2.0" data-track-index="30">'
                '<span>A &amp; B</span></div>')
        self.assertEqual(srt.build(page), "1\n00:00:00,750 --> 00:00:02,010\nSame keystrokes.\n\n"
                                          "2\n00:01:01,500 --> 00:01:03,500\nA & B\n")
        self.assertEqual(srt.stamp(3725.5), "01:02:05,500")

    def test_committed_srt_has_the_disclaimer(self):
        text = (ROOT / "video/demo.srt").read_text(encoding="utf-8")
        self.assertIn("medical device", text)
        self.assertGreater(text.count("-->"), 20)


class Steps(unittest.TestCase):
    def test_every_played_scenario_exists_and_marks_are_unique(self):
        text = STEPS.read_text(encoding="utf-8")
        scns = re.findall(r"scenarios/\S+\.scn", text)
        self.assertGreaterEqual(len(scns), 4)
        for s in scns:
            self.assertTrue((ROOT / s).is_file(), s)
        marks = re.findall(r"^@mark (\S+)$", text, re.M)
        self.assertEqual(len(marks), len(set(marks)))
        self.assertIn("race", marks)

    def test_scripts_the_steps_run_directly_are_executable_in_git(self):
        import subprocess  # noqa: PLC0415
        text = STEPS.read_text(encoding="utf-8")
        for script in sorted(set(re.findall(r"^(scripts/\S+\.sh)", text, re.M))):
            mode = subprocess.run(["git", "-C", str(ROOT), "ls-files", "-s", script], capture_output=True, text=True).stdout
            if mode:  # not tracked yet (e.g. a fresh export): the file mode on disk decides
                self.assertTrue(mode.startswith("100755"), script)
            self.assertTrue((ROOT / script).stat().st_mode & 0o111, script)

    def test_steps_name_no_lab_host(self):
        text = STEPS.read_text(encoding="utf-8")
        self.assertNotRegex(text, r"ssh\s+-F|@\w+\.\w+|makmal")


if __name__ == "__main__":
    unittest.main()
