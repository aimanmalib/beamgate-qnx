# SPDX-License-Identifier: Apache-2.0
"""Host build: the portable core compiles warning-free and the C tests pass."""
import pathlib
import re
import subprocess
import unittest

ROOT = pathlib.Path(__file__).resolve().parent.parent


def run(*cmd):
    return subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, check=False)


class HostBuild(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.build = run("make", "host")

    def test_make_host_succeeds(self):
        self.assertEqual(self.build.returncode, 0, self.build.stderr[-2000:])

    def test_core_library_built(self):
        self.assertTrue((ROOT / "build/host/libbgcore.a").is_file())

    def test_c_smoke_test_passes(self):
        res = run(str(ROOT / "build/host/tests/test_smoke"))
        self.assertEqual(res.returncode, 0, res.stderr)
        self.assertIn("ok smoke", res.stdout)


class SourceRules(unittest.TestCase):
    """House rules for target sources (checked on every file, not a sample)."""

    def sources(self):
        for sub in ("src", "include", "tests/c"):
            yield from sorted((ROOT / sub).rglob("*.[ch]"))

    def test_spdx_header_on_every_source(self):
        for path in self.sources():
            head = path.read_text(encoding="utf-8").splitlines()[:2]
            self.assertTrue(any("SPDX-License-Identifier: Apache-2.0" in l for l in head), path)

    def test_files_stay_under_400_lines(self):
        for path in self.sources():
            n = len(path.read_text(encoding="utf-8").splitlines())
            self.assertLessEqual(n, 400, path)

    def test_core_has_no_wall_clock(self):
        pat = re.compile(r"clock_gettime|gettimeofday|[^a-z_]time\(")
        for path in sorted((ROOT / "src/core").rglob("*.[ch]")):
            self.assertIsNone(pat.search(path.read_text(encoding="utf-8")), path)

    def test_qnx_layer_is_guarded(self):
        for path in sorted((ROOT / "src/qnx").rglob("*.c")):
            self.assertIn("#if defined(__QNX__)", path.read_text(encoding="utf-8"), path)


if __name__ == "__main__":
    unittest.main()
