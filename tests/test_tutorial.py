# SPDX-License-Identifier: Apache-2.0
"""docs/tutorial.md is a real patch: copy the repo, apply every diff block in order, build, run
every C test and play the tutorial scenario. If the codelab drifts from the code, this fails."""
import json
import os
import pathlib
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parent.parent
TUTORIAL = ROOT / "docs" / "tutorial.md"
SKIP = shutil.ignore_patterns(".git", "build", "out", "__pycache__", "video", "results", "node_modules")


def diff_blocks():
    return re.findall(r"```diff\n(.*?)```", TUTORIAL.read_text(encoding="utf-8"), re.S)


def clean_env():
    # Hooks export GIT_DIR and friends; nothing here may touch the real repository.
    return {k: v for k, v in os.environ.items() if not k.startswith("GIT_")}


@unittest.skipUnless(shutil.which("patch") and shutil.which("make") and shutil.which("gcc"),
                     "needs patch, make and gcc")
class TutorialTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.mkdtemp(prefix="bg-tutorial-")
        cls.tree = pathlib.Path(cls.tmp) / "repo"
        shutil.copytree(ROOT, cls.tree, ignore=SKIP)

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp, ignore_errors=True)

    def run_in_tree(self, *cmd, stdin=None):
        return subprocess.run(cmd, cwd=self.tree, input=stdin, capture_output=True, text=True,
                              env=clean_env(), timeout=600)

    def test_patch_builds_and_the_rule_fires(self):
        if (ROOT / "scenarios" / "tutorial").exists():
            self.skipTest("the codelab is already applied to this tree, so the reader's gate stays green")
        blocks = diff_blocks()
        self.assertGreaterEqual(len(blocks), 10)
        for i, block in enumerate(blocks, 1):
            res = self.run_in_tree("patch", "-p1", "--forward", "--no-backup-if-mismatch", stdin=block)
            self.assertEqual(res.returncode, 0, f"diff block {i}: {res.stdout[-400:]}")

        res = self.run_in_tree("make", "-s", "check")
        self.assertEqual(res.returncode, 0, (res.stdout + res.stderr)[-1500:])
        self.assertNotIn("FAIL", res.stdout)

        # bg-replay --quiet prints its summary lines on stderr.
        res = self.run_in_tree("build/host/bin/bg-replay", "--quiet", "scenarios/tutorial/dose-limit.scn")
        self.assertEqual(res.returncode, 0, res.stdout + res.stderr)
        self.assertEqual(res.stderr.splitlines(), [
            "dose-limit legacy DELIVERED expect met",
            "dose-limit beamgate BLOCKED rx-limit expect met",
        ])
        # The output quoted in the tutorial is the output the build gives.
        for line in res.stderr.splitlines():
            self.assertIn(line, TUTORIAL.read_text(encoding="utf-8"))

        # The history scenarios still behave as before with the new rule in place.
        hist = sorted(str(p.relative_to(self.tree)) for p in (self.tree / "scenarios" / "history").glob("*.scn"))
        res = self.run_in_tree("build/host/bin/bg-replay", "--quiet", *hist)
        self.assertEqual(res.returncode, 0, res.stderr)
        self.assertEqual(len(res.stderr.splitlines()), 2 * len(hist))
        self.assertNotIn("missed", res.stderr)

    def test_the_qnx_run_quoted_in_the_tutorial(self):
        logs = {}
        for design in ("beamgate", "legacy"):
            path = ROOT / "results" / "qnx" / f"tutorial-dose-limit-{design}.jsonl"
            events = [json.loads(line) for line in path.read_text(encoding="utf-8").splitlines()]
            self.assertEqual(events[0]["ev"], "header")
            self.assertRegex(events[0]["uname"], r"^QNX qnx-target 8\.0\.0 ")
            logs[design] = events
        out = {d: next(e for e in evs if e["ev"] == "outcome") for d, evs in logs.items()}
        self.assertEqual((out["beamgate"]["outcome"], out["beamgate"]["reason"]), ("BLOCKED", "rx-limit"))
        self.assertEqual(out["legacy"]["outcome"], "DELIVERED")
        self.assertTrue(all(o["expect"] == "met" for o in out.values()))
        block = next(e for e in logs["beamgate"] if e["ev"] == "block")
        self.assertEqual((block["tick"], block["src"]), (12, "interlock"))
        self.assertNotIn("beam-on", [e["ev"] for e in logs["beamgate"]])
        self.assertIn("At tick 12", TUTORIAL.read_text(encoding="utf-8"))

    def test_the_dashboard_has_words_for_the_new_reason(self):
        strings = json.loads((ROOT / "ui" / "strings.json").read_text(encoding="utf-8"))
        for lang in ("en", "bm"):
            self.assertIn("rx-limit", strings[lang]["reason"])


if __name__ == "__main__":
    unittest.main()
