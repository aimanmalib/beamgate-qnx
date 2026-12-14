# SPDX-License-Identifier: Apache-2.0
"""Hosted replay (tools/pages_site.py + pages workflow): static copies of committed files only."""
import json
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parent.parent
TOOL = ROOT / "tools" / "pages_site.py"
WORKFLOW = ROOT / ".github" / "workflows" / "pages.yml"
ALLOWED = {".html", ".js", ".css", ".json", ".jsonl", ".woff2", ".svg", ".png", ".scn", ".txt"}
LIMIT = 5 * 1024 * 1024
UI_FILES = ("index.html", "app.js", "replay.js", "view.js", "text.js", "style.css",
            "runs.json", "settings.json", "strings.json")


def run_tool(*args, cwd=ROOT):
    return subprocess.run([sys.executable, str(TOOL), *args], cwd=cwd,
                          capture_output=True, text=True, check=False)


def copy_repo_part(dest):
    """The parts of the repository the site reads, copied so a test can break one."""
    for part in ("ui", "results", "scenarios", "docs/media", "tools"):
        shutil.copytree(ROOT / part, dest / part, ignore=shutil.ignore_patterns("__pycache__"))


class SiteBuild(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.site = pathlib.Path(cls.tmp.name) / "_site"
        cls.res = run_tool("--out", str(cls.site))

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def test_build_ok(self):
        self.assertEqual(self.res.returncode, 0, self.res.stderr)

    def test_landing_and_dashboard(self):
        landing = (self.site / "index.html").read_text(encoding="utf-8")
        self.assertIn('content="0; url=ui/"', landing)
        self.assertIn("not a medical device", landing)
        self.assertIn("No QNX software runs here", landing)
        for name in UI_FILES:
            self.assertTrue((self.site / "ui" / name).is_file(), name)

    def test_every_index_reference_present(self):
        settings = json.loads((ROOT / "ui" / "settings.json").read_text(encoding="utf-8"))
        index = json.loads((ROOT / "ui" / "runs.json").read_text(encoding="utf-8"))
        self.assertEqual(settings["repo_root"], "..")
        wanted = {settings["report"]}
        for group in index["groups"]:
            for run in group["runs"]:
                wanted.add(run["source"])
                wanted.update(run[d]["file"] for d in ("legacy", "beamgate"))
        for rel in wanted:
            self.assertTrue((self.site / rel).is_file(), rel)
        for ref in re.findall(r'(?:src|href)="\.\./([^"]+)"', (ROOT / "ui" / "index.html").read_text()):
            self.assertTrue((self.site / ref).is_file(), ref)

    def test_static_files_only(self):
        total = 0
        for path in self.site.rglob("*"):
            if not path.is_file() or path.name == ".nojekyll":
                continue
            self.assertIn(path.suffix, ALLOWED, path)
            with path.open("rb") as fh:
                self.assertNotEqual(fh.read(4), b"\x7fELF", path)
            total += path.stat().st_size
        self.assertLess(total, LIMIT)

    def test_copies_are_identical(self):
        for rel in ("ui/app.js", "results/qnx/history-edit-race-beamgate.jsonl"):
            self.assertEqual((self.site / rel).read_bytes(), (ROOT / rel).read_bytes(), rel)


class SiteErrors(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.repo = pathlib.Path(self.tmp.name)
        copy_repo_part(self.repo)

    def tearDown(self):
        self.tmp.cleanup()

    def tool(self):
        return subprocess.run([sys.executable, str(self.repo / "tools" / "pages_site.py"), "--check"],
                              capture_output=True, text=True, check=False)

    def test_check_passes_on_copy(self):
        res = self.tool()
        self.assertEqual(res.returncode, 0, res.stderr)

    def test_missing_log_is_named(self):
        index = json.loads((self.repo / "ui" / "runs.json").read_text(encoding="utf-8"))
        rel = index["groups"][0]["runs"][0]["beamgate"]["file"]
        (self.repo / rel).unlink()
        res = self.tool()
        self.assertEqual(res.returncode, 1)
        self.assertIn(rel, res.stderr)

    def test_unexpected_file_type_refused(self):
        (self.repo / "ui" / "notes.exe").write_bytes(b"x")
        res = self.tool()
        self.assertEqual(res.returncode, 1)
        self.assertIn("ui/notes.exe", res.stderr)

    def test_path_outside_repo_refused(self):
        settings = json.loads((self.repo / "ui" / "settings.json").read_text(encoding="utf-8"))
        settings["report"] = "../outside.json"
        (self.repo / "ui" / "settings.json").write_text(json.dumps(settings), encoding="utf-8")
        res = self.tool()
        self.assertEqual(res.returncode, 1)
        self.assertIn("outside the repository", res.stderr)


class Workflow(unittest.TestCase):
    text = WORKFLOW.read_text(encoding="utf-8")

    def test_manual_trigger_only(self):
        on = self.text.split("\non:", 1)[1].split("\npermissions:", 1)[0]
        self.assertIn("workflow_dispatch", on)
        for trigger in ("push", "pull_request", "schedule"):
            self.assertNotIn(trigger, on)

    def test_publishes_with_pages_actions(self):
        for needle in ("actions/upload-pages-artifact", "actions/deploy-pages",
                       "python3 tools/pages_site.py --out _site", "pages: write", "id-token: write"):
            self.assertIn(needle, self.text)
        self.assertIn("No QNX software runs here.", self.text)

    def test_no_qnx_tooling(self):
        self.assertNotRegex(self.text.lower(), r"qcc|qnxsdp|qnx_host|make qnx")


if __name__ == "__main__":
    unittest.main()
