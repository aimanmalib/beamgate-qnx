# SPDX-License-Identifier: Apache-2.0
"""The monolith and beamgate on the historical scenarios (host harness, bg-replay)."""
import json
import pathlib
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parent.parent
REPLAY = ROOT / "build/host/bin/bg-replay"
HISTORY = ROOT / "scenarios/history"

# The lesson itself: what each design must do on each historical scenario.
WANT = {
    ("edit-race", "legacy"): ("UNSAFE", "no-target"),
    ("edit-race", "beamgate"): ("BLOCKED", "token-stale"),
    ("counter-rollover", "legacy"): ("UNSAFE", "no-target"),
    ("counter-rollover", "beamgate"): ("BLOCKED", "hw-moving"),
    ("normal-x", "legacy"): ("DELIVERED", None),
    ("normal-x", "beamgate"): ("DELIVERED", None),
    ("normal-e", "legacy"): ("DELIVERED", None),
    ("normal-e", "beamgate"): ("DELIVERED", None),
}
SUMMARY = re.compile(r"^(\S+) (legacy|beamgate) (DELIVERED|BLOCKED|UNSAFE)(?: (\S+))? expect (met|missed|none)$")


def run(*cmd, cwd=ROOT):
    return subprocess.run([str(c) for c in cmd], cwd=cwd, capture_output=True, text=True, check=False)


def summaries(stderr):
    out = {}
    for line in stderr.splitlines():
        m = SUMMARY.match(line)
        if m:
            out[(m.group(1), m.group(2))] = (m.group(3), m.group(4), m.group(5))
    return out


def replay_text(text, *args, replay=REPLAY, cwd=ROOT):
    with tempfile.TemporaryDirectory() as d:
        p = pathlib.Path(d) / "case.scn"
        p.write_text(text, encoding="utf-8")
        return run(replay, "--quiet", *args, p, cwd=cwd)


class Build(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        res = run("make", "-s", "host")
        if res.returncode != 0:
            raise AssertionError(res.stderr[-2000:])


class HistoryScenarios(Build):
    def test_four_scenarios_two_designs(self):
        files = sorted(HISTORY.glob("*.scn"))
        self.assertEqual({f.stem for f in files}, {k[0] for k in WANT})
        res = run(REPLAY, "--quiet", *files)
        self.assertEqual(res.returncode, 0, res.stderr)
        got = summaries(res.stderr)
        self.assertEqual(set(got), set(WANT))
        for key, (outcome, detail) in WANT.items():
            self.assertEqual(got[key], (outcome, detail, "met"), key)

    def test_events_are_jsonl_in_ticks(self):
        res = run(REPLAY, *sorted(HISTORY.glob("*.scn")))
        lines = res.stdout.splitlines()
        self.assertGreater(len(lines), 16)
        last = None
        for line in lines:
            ev = json.loads(line)
            self.assertIsInstance(ev["tick"], int)
            self.assertTrue(ev["src"] and ev["ev"] and ev["design"] in ("legacy", "beamgate"))
            self.assertFalse({"time", "ts", "timestamp", "wall"} & set(ev), line)
            if ev["ev"] == "start":
                last = 0
            self.assertGreaterEqual(ev["tick"], last, line)
            last = ev["tick"]
        outcomes = [json.loads(l) for l in lines if '"ev":"outcome"' in l]
        self.assertEqual(len(outcomes), 8)
        self.assertTrue(all(o["expect"] == "met" for o in outcomes))

    def test_replay_is_deterministic(self):
        files = sorted(HISTORY.glob("*.scn"))
        a, b = run(REPLAY, *files), run(REPLAY, *files)
        self.assertEqual(a.stdout, b.stdout)
        self.assertEqual(a.stderr, b.stderr)

    def test_unsafe_beam_names_physics(self):
        res = run(REPLAY, "--design", "legacy", HISTORY / "edit-race.scn")
        hazards = [json.loads(l) for l in res.stdout.splitlines() if '"ev":"hazard"' in l]
        self.assertEqual(len(hazards), 1)
        self.assertEqual((hazards[0]["beam_mode"], hazards[0]["turntable"]), ("X", "electron-scan"))

    def test_counter_skip_is_the_cause(self):
        res = run(REPLAY, "--design", "legacy", HISTORY / "counter-rollover.scn")
        self.assertIn('"ev":"check-skipped"', res.stdout)


class ReplayCli(Build):
    BASE = "name t\nend 80\n@0 key mode E\n@0 key energy 10\n@0 key dose 40\n@1 key confirm\n@12 key beam\n"

    def test_missed_expectation_exits_1(self):
        res = replay_text(self.BASE + "expect UNSAFE overdose\n")
        self.assertEqual(res.returncode, 1)
        self.assertIn("t legacy DELIVERED expect missed", res.stderr)

    def test_no_expectation_for_design(self):
        res = replay_text(self.BASE + "expect legacy DELIVERED\n", "--design", "beamgate")
        self.assertEqual(res.returncode, 0, res.stderr)
        self.assertIn("t beamgate DELIVERED expect none", res.stderr)

    def test_bad_scenario_names_line(self):
        res = replay_text("name t\nend 10\n@0 key mode Q\nexpect DELIVERED\n")
        self.assertEqual(res.returncode, 2)
        self.assertRegex(res.stderr, r"case\.scn:3: ")

    def test_bad_config_and_usage(self):
        with tempfile.TemporaryDirectory() as d:
            res = replay_text(self.BASE + "expect DELIVERED\n", "--config", d)
        self.assertEqual(res.returncode, 2)
        self.assertIn("model.conf", res.stderr)
        self.assertEqual(run(REPLAY).returncode, 2)
        self.assertEqual(run(REPLAY, "--design", "other", "x.scn").returncode, 2)


class InjectedFaults(Build):
    """Faults during a running beam, host harness. The QNX runs repeat them with real processes."""
    BEAM = "name f\nend 200\n@0 key mode X\n@0 key energy 25\n@0 key dose 200\n@1 key confirm\n@12 key beam\n"

    def outcome(self, fault, design):
        res = replay_text(self.BEAM + fault + "expect DELIVERED\n", "--design", design)
        return summaries(res.stderr)[("f", design)][:2]

    def test_dead_console_stops_beamgate(self):
        self.assertEqual(self.outcome("@20 fault kill console\n", "beamgate"), ("BLOCKED", "heartbeat"))
        self.assertEqual(self.outcome("@20 fault kill console\n", "legacy"), ("UNSAFE", "overdose"))

    def test_silent_dose_channel(self):
        self.assertEqual(self.outcome("@20 fault stall dose-a\n", "beamgate"), ("BLOCKED", "dose-disagree"))
        self.assertEqual(self.outcome("@20 fault stall dose-a\n", "legacy"), ("UNSAFE", "overdose"))

    def test_dead_or_hung_interlock_means_beam_off(self):
        self.assertEqual(self.outcome("@20 fault kill interlock\n", "beamgate"), ("BLOCKED", "heartbeat"))
        self.assertEqual(self.outcome("@20 fault stall interlock\n", "beamgate"), ("BLOCKED", "heartbeat"))

    def test_corrupt_role_latches_fault(self):
        self.assertEqual(self.outcome("@20 fault corrupt verify\n", "beamgate"), ("BLOCKED", "fault"))


class Sabotage(unittest.TestCase):
    """Break a copy on purpose: the scenarios must notice."""

    def build_copy(self, path, *edits):
        tmp = pathlib.Path(self.enterContext(tempfile.TemporaryDirectory()))
        for sub in ("src", "include", "config", "scenarios"):
            shutil.copytree(ROOT / sub, tmp / sub)
        shutil.copy(ROOT / "Makefile", tmp)
        src = (tmp / path).read_text(encoding="utf-8")
        for old, new in edits:
            self.assertIn(old, src)
            src = src.replace(old, new)
        (tmp / path).write_text(src, encoding="utf-8")
        res = run("make", "-s", "build/host/bin/bg-replay", cwd=tmp)
        self.assertEqual(res.returncode, 0, res.stderr[-2000:])
        return tmp

    def play(self, tmp, name, design):
        res = run(tmp / "build/host/bin/bg-replay", "--quiet", "--design", design,
                  f"scenarios/history/{name}.scn", cwd=tmp)
        return res.returncode, summaries(res.stderr)[(name, design)][:2]

    TOKEN = "        v.reason = bg_rule_token(&in->tok, &in->rx, in->last_seq, in->tick, cfg);\n"
    READBACK = "        v.reason = bg_rule_readback(&in->rx, &in->rb);\n"

    CONT_DIGEST = "in->tok.digest != bg_rx_digest(&in->rx)"

    def test_token_check_at_beam_on_and_during_beam(self):
        # without the token rule at beam-on, the check during the beam still stops it
        tmp = self.build_copy("src/core/rules.c", ("    if (v.reason == BG_R_OK)\n" + self.TOKEN, ""))
        self.assertEqual(self.play(tmp, "edit-race", "beamgate"), (0, ("BLOCKED", "token-stale")))
        res = run(tmp / "build/host/bin/bg-replay", "--design", "beamgate",
                  "scenarios/history/edit-race.scn", cwd=tmp)
        self.assertIn('"ev":"beam-on"', res.stdout)
        # without both, the edited prescription goes out unverified and the scenario fails
        tmp = self.build_copy("src/core/rules.c", ("    if (v.reason == BG_R_OK)\n" + self.TOKEN, ""),
                              (self.CONT_DIGEST, "0"))
        self.assertEqual(self.play(tmp, "edit-race", "beamgate"), (1, ("DELIVERED", None)))

    def test_without_readback_and_token_beamgate_is_unsafe(self):
        tmp = self.build_copy("src/core/rules.c",
                              ("    if (v.reason == BG_R_OK)\n" + self.READBACK +
                               "    if (v.reason == BG_R_OK)\n" + self.TOKEN, ""))
        self.assertEqual(self.play(tmp, "counter-rollover", "beamgate"), (1, ("UNSAFE", "no-target")))

    def test_monolith_without_counter_skip_blocks(self):
        tmp = self.build_copy("src/legacy/legacy.c", ("if (g->pass == 0)", "if (0)"))
        self.assertEqual(self.play(tmp, "counter-rollover", "legacy"), (1, ("BLOCKED", "hw-moving")))


class DesignBoundaries(unittest.TestCase):
    def test_monolith_makes_its_own_checks(self):
        text = (ROOT / "src/legacy/legacy.c").read_text(encoding="utf-8")
        self.assertIsNone(re.search(r"\bbg_(rule|rules|token)_\w+\(", text))

    def test_harness_decides_only_through_core_rules(self):
        # the harness and the shared role machines (src/core/roles.c) together
        text = "".join((ROOT / p).read_text(encoding="utf-8") for p in ("src/sim/harness.c", "src/core/roles.c"))
        for call in ("bg_rules_permit(", "bg_rules_continue(", "bg_token_issue(", "bg_rule_heartbeats("):
            self.assertIn(call, text)
        # no prescription or readback comparison of its own
        self.assertIsNone(re.search(r"\.(tt|magnet|digest|seq)\s*[!=<>]=", text))


if __name__ == "__main__":
    unittest.main()
