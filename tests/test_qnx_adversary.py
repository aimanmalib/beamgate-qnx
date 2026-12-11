# SPDX-License-Identifier: Apache-2.0
"""The adversary corpus as recorded on a real QNX 8.0 target (scripts/qnx-run.sh --tag adversary).

beamgate runs there as six QNX processes started by bg-launch; the monolith is the same bg-replay
binary built on the target. Each file's last event must agree with the scenario's expect lines,
which are the outcomes the host build saw when the corpus was generated.
"""
import json
import re

from tests.test_faults import expects
from tests.test_history import ROOT, Build

QNX = ROOT / "results/qnx"
CORPUS = ROOT / "scenarios/generated/fuzz"
DESIGNS = ("legacy", "beamgate")
KILL = re.compile(r"^@\d+ fault kill (\S+)$", re.M)
# Scenarios where QNX noticed a killed process before the host build's first block reason.
EARLY_HEARTBEAT = ["fz1-037"]


def qnx_files():
    return sorted(QNX.glob("adversary-*.jsonl"))


def last(path):
    lines = path.read_text(encoding="utf-8").splitlines()
    return json.loads(lines[0]), json.loads(lines[-1])


class AdversaryOnQnx(Build):
    def test_whole_corpus_ran_on_both_designs(self):
        got = {(h["scenario"], h["design"]) for h, _ in map(last, qnx_files())}
        self.assertEqual(got, {(f.stem, d) for f in CORPUS.glob("*.scn") for d in DESIGNS})

    def test_headers_name_the_target(self):
        for f in qnx_files():
            head, _ = last(f)
            self.assertRegex(head["uname"], r"^QNX qnx-target 8\.0\.0 .* x86_64$", f.name)
            self.assertEqual(f.name, f"adversary-{head['scenario']}-{head['design']}.jsonl")

    def test_same_outcome_as_the_host(self):
        """Same outcome and reason, with one known difference (ADR 0004 §5, 0007): when a process is
        killed, bg-launch tells the interlock at once, so QNX may block on `heartbeat` for the killed
        role where the host build, which only sees the heartbeat go stale, first saw another rule."""
        early = []
        for f in qnx_files():
            head, end = last(f)
            scn = CORPUS / f"{head['scenario']}.scn"
            want = expects(scn)[head["design"]]
            got = (end["outcome"], end.get("reason") or end.get("hazard"))
            if got == want:
                self.assertEqual(end["expect"], "met", f.name)
                continue
            killed = KILL.findall(scn.read_text(encoding="utf-8"))
            self.assertEqual(head["design"], "beamgate", f.name)
            self.assertEqual(want[0], "BLOCKED", f.name)
            self.assertEqual(got, ("BLOCKED", "heartbeat"), f.name)
            self.assertIn(end["role"], killed, f.name)
            early.append(head["scenario"])
        self.assertEqual(early, EARLY_HEARTBEAT, "update EARLY_HEARTBEAT, ADR 0007 and the report")

    def test_beamgate_never_unsafe_on_qnx(self):
        outs = {d: [last(f)[1]["outcome"] for f in qnx_files() if last(f)[0]["design"] == d] for d in DESIGNS}
        self.assertGreaterEqual(len(outs["beamgate"]), 64)
        self.assertNotIn("UNSAFE", outs["beamgate"])
        self.assertIn("UNSAFE", outs["legacy"])

    def test_run_report_matches_the_logs(self):
        text = (QNX / "RUN-adversary.md").read_text(encoding="utf-8")
        self.assertIn("processes left after the run and killed by pid: 0", text)
        rows = re.findall(r"^\| `scenarios/generated/fuzz/([\w-]+)\.scn` \| (\w+) \| (\w+)", text, re.M)
        self.assertEqual({(n, d): o for n, d, o in rows},
                         {(f.stem, d): expects(f)[d][0] for f in CORPUS.glob("*.scn") for d in DESIGNS})


if __name__ == "__main__":
    import unittest

    unittest.main()
