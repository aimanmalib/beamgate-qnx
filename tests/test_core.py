# SPDX-License-Identifier: Apache-2.0
"""Safety core on the host: rules, physics model, scenario parser, config, events."""
import pathlib
import re
import subprocess
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parent.parent
BIN = ROOT / "build/host/tests"


def run(*cmd):
    return subprocess.run([str(c) for c in cmd], cwd=ROOT, capture_output=True, text=True, check=False)


def cases(out):
    """(passed case names, total, failed) from a C test binary's output."""
    m = re.search(r"^cases (\d+) failed (\d+)$", out, re.M)
    if m is None:
        raise AssertionError("no summary line:\n" + out[-1000:])
    return re.findall(r"^ok (\S+)$", out, re.M), int(m.group(1)), int(m.group(2))


class CoreBinaries(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        build = run("make", "host")
        if build.returncode != 0:
            raise AssertionError(build.stderr[-2000:])

    def check_binary(self, name, at_least):
        res = run(BIN / name)
        ok, total, failed = cases(res.stdout)
        self.assertEqual(res.returncode, 0, res.stdout)
        self.assertEqual(failed, 0, res.stdout)
        self.assertEqual(len(ok), total)
        self.assertGreaterEqual(total, at_least)
        return ok

    def test_rules(self):
        ok = self.check_binary("test_rules", 15)
        # every rule has a passing and a failing case
        for rule in ("rx", "readback", "token", "heartbeat", "fault", "dose", "permit", "continue"):
            self.assertTrue([c for c in ok if c.startswith(rule)], rule)
        for word in ("passes", "blocks"):
            self.assertTrue([c for c in ok if word in c], word)

    def test_model(self):
        self.check_binary("test_model", 6)

    def test_scenario_parser(self):
        self.check_binary("test_scenario", 6)

    def test_conf_and_events(self):
        self.check_binary("test_conf_events", 4)


class ScenarioFiles(unittest.TestCase):
    """The parser binary also checks scenario files and names the bad line."""

    def check(self, text):
        with tempfile.TemporaryDirectory() as d:
            p = pathlib.Path(d) / "case.scn"
            p.write_text(text, encoding="utf-8")
            return run(BIN / "test_scenario", p)

    def test_good_file(self):
        res = self.check("name ok\nend 20\n@0 key mode E\n@1 key beam\nexpect DELIVERED\n")
        self.assertEqual(res.returncode, 0, res.stdout)
        self.assertRegex(res.stdout, r"^ok \S+case\.scn ok steps 2$")

    def test_broken_file_names_line(self):
        res = self.check("name bad\nend 20\n@0 key mode E\n@1 key energy lots\nexpect DELIVERED\n")
        self.assertEqual(res.returncode, 1)
        self.assertRegex(res.stdout, r"case\.scn:4: value must be a positive integer: lots")

    def test_missing_file(self):
        res = run(BIN / "test_scenario", ROOT / "scenarios/does-not-exist.scn")
        self.assertEqual(res.returncode, 1)
        self.assertIn("cannot read", res.stdout)

    def test_every_repo_scenario_parses(self):
        files = sorted((ROOT / "scenarios").rglob("*.scn")) if (ROOT / "scenarios").is_dir() else []
        for f in files:
            res = run(BIN / "test_scenario", f)
            self.assertEqual(res.returncode, 0, res.stdout)


class RepoConfig(unittest.TestCase):
    """config/*.conf is read by the core loader; check shape, not the owner's values."""

    def test_rules_and_model_conf_load(self):
        res = run(BIN / "test_conf_events", "conf", "config/rules.conf", "config/model.conf")
        self.assertEqual(res.returncode, 0, res.stdout)
        values = dict(line.split() for line in res.stdout.splitlines())
        self.assertEqual(set(values), {
            "token_ttl_ticks", "heartbeat_max_ticks", "dose_disagree_max",
            "turntable_ticks", "magnet_ticks", "dose_rate_x", "dose_rate_e",
            "dose_rate_no_target", "overdose_margin"})
        for key, val in values.items():
            self.assertRegex(val, r"^\d+$", key)

    def test_conf_files_have_licence_header(self):
        for p in sorted((ROOT / "config").glob("*.conf")):
            self.assertIn("SPDX-License-Identifier: Apache-2.0", p.read_text(encoding="utf-8").splitlines()[0], p)


class SingleRuleSource(unittest.TestCase):
    """Interlock rules live once, in src/core/rules.c."""

    def test_rule_functions_defined_once(self):
        defs = {}
        for path in sorted((ROOT / "src").rglob("*.c")):
            for m in re.finditer(r"^bg_\w+ (bg_rule_\w+|bg_rules_\w+)\(", path.read_text(encoding="utf-8"), re.M):
                defs.setdefault(m.group(1), []).append(path.relative_to(ROOT).as_posix())
        self.assertTrue(defs)
        for name, where in defs.items():
            self.assertEqual(where, ["src/core/rules.c"], name)


if __name__ == "__main__":
    unittest.main()
