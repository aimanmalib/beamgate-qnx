# SPDX-License-Identifier: Apache-2.0
"""Injected faults (scenarios/faults/) on the host build: the monolith against beamgate.

The same scenarios run on QNX 8.0 as six processes; tests/test_qnx_faults.py checks those logs.
"""
import json
import unittest

from tests.test_history import REPLAY, ROOT, Build, run, summaries

FAULTS = ROOT / "scenarios/faults"


def scenarios():
    return sorted(FAULTS.glob("*.scn"))


def expects(path):
    """{design: (outcome, detail)} from the scenario's expect lines."""
    out = {}
    for line in path.read_text(encoding="utf-8").splitlines():
        w = line.split()
        if w and w[0] == "expect" and w[1] in ("legacy", "beamgate"):
            out[w[1]] = (w[2], w[3] if len(w) > 3 else None)
    return out


def host_stream(design, scn):
    res = run(REPLAY, "--design", design, scn)
    if res.returncode != 0:
        raise AssertionError(res.stderr)
    return res.stdout.splitlines()


def events(lines, src, ev):
    return [e for e in map(json.loads, lines) if e["src"] == src and e["ev"] == ev]


class FaultScenariosOnHost(Build):
    def test_at_least_six_and_all_blocked_by_beamgate(self):
        files = scenarios()
        self.assertGreaterEqual(len(files), 6)
        for f in files:
            want = expects(f)
            self.assertEqual(set(want), {"legacy", "beamgate"}, f.name)
            self.assertEqual(want["beamgate"][0], "BLOCKED", f.name)

    def test_both_designs_meet_expectations(self):
        for f in scenarios():
            for d in ("legacy", "beamgate"):
                res = run(REPLAY, "--quiet", "--design", d, f)
                self.assertEqual(res.returncode, 0, f"{f.name} {d}: {res.stderr}")
                got = summaries(res.stderr)[(f.stem, d)]
                self.assertEqual((got[0], got[1]), expects(f)[d], f"{f.name} {d}")

    def test_monolith_is_unsafe_somewhere(self):
        unsafe = [f.stem for f in scenarios() if expects(f)["legacy"][0] == "UNSAFE"]
        self.assertGreaterEqual(len(unsafe), 3, unsafe)

    def test_forged_beam_write_is_refused_by_the_machine(self):
        lines = host_stream("beamgate", FAULTS / "forge-beam.scn")
        self.assertEqual([e["errno"] for e in events(lines, "console", "forge")], ["EPERM"])
        self.assertEqual([e["errno"] for e in events(lines, "hw", "beam-open-denied")], ["EPERM"])
        self.assertEqual([e["reason"] for e in events(lines, "hw", "block")], ["not-interlock"])
        self.assertEqual(events(lines, "interlock", "beam-on"), [])

    def test_forged_beam_write_succeeds_in_the_monolith(self):
        lines = host_stream("legacy", FAULTS / "forge-beam.scn")
        forged = events(lines, "legacy", "beam-on")
        self.assertEqual([e.get("forged-by") for e in forged], ["console"])
        self.assertEqual(json.loads(lines[-1])["outcome"], "UNSAFE")


if __name__ == "__main__":
    unittest.main()
