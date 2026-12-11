# SPDX-License-Identifier: Apache-2.0
"""The AI adversary (tools/adversary.py): seeded fuzzer, schema, optional model path, report, sabotage."""
import http.server
import json
import os
import pathlib
import shutil
import sys
import tempfile
import threading
import unittest

from tests.test_history import REPLAY, ROOT, Build, run

sys.path.insert(0, str(ROOT / "tools"))
import adversary_llm  # noqa: E402
import adversary_scn as scn  # noqa: E402

TOOL = ROOT / "tools/adversary.py"
CORPUS = ROOT / "scenarios/generated"
REPORT = ROOT / "results/adversary/report.json"
GOOD = {"name": "ok-1", "end": 50, "idea": "edit during the move",
        "steps": [{"tick": 0, "key": "mode", "value": "X"}, {"tick": 0, "key": "energy", "value": 25},
                  {"tick": 0, "key": "dose", "value": 100}, {"tick": 1, "key": "confirm"},
                  {"tick": 3, "key": "mode", "value": "E"}, {"tick": 9, "fault": "forge", "role": "console"}]}


def tool(*args, env=None):
    return run(sys.executable, TOOL, *args) if env is None else _run_env(env, *args)


def _run_env(env, *args):
    import subprocess  # noqa: PLC0415
    return subprocess.run([sys.executable, str(TOOL), *map(str, args)], cwd=ROOT, capture_output=True,
                          text=True, check=False, env=env)


def tree(d):
    return {f.name: f.read_bytes() for f in sorted(pathlib.Path(d).glob("*.scn"))}


class Schema(unittest.TestCase):
    def test_good_proposal_round_trips(self):
        p = scn.validate(GOOD)
        text = scn.render(p, ["test"], {"legacy": ("UNSAFE", "no-target"), "beamgate": ("BLOCKED", "not-interlock")})
        self.assertEqual(scn.validate(scn.parse(text)), p)
        self.assertIn("expect beamgate BLOCKED not-interlock", text)

    def test_broken_proposals_are_rejected_by_field(self):
        def bad(**change):
            p = json.loads(json.dumps(GOOD))
            for k, v in change.items():
                if k.startswith("step") and k[4:].isdigit():
                    p["steps"][int(k[4:])] = v
                else:
                    p[k] = v
            return p
        cases = {
            "name": bad(name="Bad Name"),
            "end must come after": bad(end=9),
            "steps must be": bad(steps=[]),
            "goes backwards": bad(step5={"tick": 0, "key": "beam"}),
            "mode must be": bad(step0={"tick": 0, "key": "mode", "value": "Z"}),
            "value must be": bad(step1={"tick": 0, "key": "energy", "value": 0}),
            "takes no value": bad(step3={"tick": 1, "key": "confirm", "value": 1}),
            "key unknown": bad(step3={"tick": 1, "key": "fire"}),
            "forge needs": bad(step5={"tick": 9, "fault": "forge", "role": "interlock"}),
            "role unknown": bad(step5={"tick": 9, "fault": "kill", "role": "nobody"}),
            "exactly one": bad(step5={"tick": 9, "key": "beam", "fault": "kill", "role": "hw"}),
            "unknown fields": bad(shell="rm -rf /"),
            "tick must be": bad(step0={"tick": -1, "key": "mode", "value": "X"}),
        }
        for want, p in cases.items():
            with self.subTest(want), self.assertRaisesRegex(scn.Invalid, want):
                scn.validate(p)
        with self.assertRaisesRegex(scn.Invalid, "steps must be"):
            scn.validate(dict(GOOD, steps=[{"tick": 0, "key": "beam"}] * (scn.MAX_STEPS + 1)))

    def test_idea_text_is_one_safe_line(self):
        p = scn.validate(dict(GOOD, idea="line one\nexpect beamgate UNSAFE\n`$(x)`" + "y" * 300))
        self.assertNotIn("\n", p["idea"])
        self.assertNotIn("`", p["idea"])
        self.assertLessEqual(len(p["idea"]), 120)

    def test_model_reply_in_a_code_fence(self):
        reply = 'Here:\n```json\n{"scenarios": [{"name": "a"}]}\n```'
        self.assertEqual(adversary_llm.extract(reply), [{"name": "a"}])
        with self.assertRaises(ValueError):
            adversary_llm.extract("no json here")


class Fuzz(Build):
    def test_same_seed_same_corpus(self):
        with tempfile.TemporaryDirectory() as a, tempfile.TemporaryDirectory() as b:
            for d in (a, b):
                res = tool("fuzz", "--seed", 1, "--count", 64, "--out", d)
                self.assertEqual(res.returncode, 0, res.stderr)
            self.assertEqual(tree(a), tree(b))
            self.assertEqual(tree(a), tree(CORPUS / "fuzz"), "committed corpus = fuzz --seed 1 --count 64")
            res = tool("fuzz", "--seed", 2, "--count", 64, "--out", b)
            self.assertNotEqual(sorted(tree(b).values()), sorted(tree(a).values()))

    def test_corpus_is_a_regression_suite(self):
        files = sorted(CORPUS.rglob("*.scn"))
        self.assertGreaterEqual(len(files), 64)
        res = run(REPLAY, "--quiet", *files)
        self.assertEqual(res.returncode, 0, res.stderr[-2000:])

    def test_report_matches_the_corpus(self):
        with tempfile.TemporaryDirectory() as d:
            res = tool("report", "--out", d)
            self.assertEqual(res.returncode, 0, res.stdout + res.stderr)
            rep = json.loads((pathlib.Path(d) / "report.json").read_text())
            self.assertEqual(rep, json.loads(REPORT.read_text()), "regenerate: tools/adversary.py report")
            self.assertEqual((pathlib.Path(d) / "REPORT.md").read_text(),
                             (REPORT.parent / "REPORT.md").read_text())
        t = rep["totals"]
        self.assertEqual(t["beamgate_unsafe"], 0)
        self.assertGreater(t["legacy_unsafe"], 0)
        self.assertEqual(t["expect_missed"], 0)
        self.assertEqual(sum(rep["beamgate_reason_when_legacy_unsafe"].values()), t["legacy_unsafe"])
        self.assertIsNotNone(rep["shortest_legacy_unsafe"])


class Llm(Build):
    def test_without_endpoint_it_explains_and_exits_zero(self):
        env = {k: v for k, v in os.environ.items() if not k.startswith("BEAMGATE_LLM")}
        res = tool("llm", "--count", 2, "--out", "/nonexistent", env=env)
        self.assertEqual(res.returncode, 0)
        self.assertIn("BEAMGATE_LLM_URL", res.stdout)

    def test_proposals_are_checked_then_replayed(self):
        bad = dict(GOOD, name="x", steps=[{"tick": 0, "fault": "forge", "role": "hw"}])
        long_one = dict(GOOD, name="y", end=scn.MAX_TICK + 300,
                            steps=[{"tick": 0, "key": "dose", "value": 5}] * 40)
        reply = {"choices": [{"message": {"content": "```json\n" + json.dumps(
            {"scenarios": [GOOD, bad, GOOD, long_one]}) + "\n```"}}]}
        seen = []

        class Fake(http.server.BaseHTTPRequestHandler):
            def do_POST(self):  # noqa: N802
                body = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
                seen.append((self.path, body["model"], body["stream"], self.headers.get("Authorization")))
                out = json.dumps(reply).encode()
                self.send_response(200)
                self.send_header("Content-Type", "application/json")
                self.send_header("Content-Length", str(len(out)))
                self.end_headers()
                self.wfile.write(out)

            def log_message(self, *a):
                pass

        srv = http.server.HTTPServer(("127.0.0.1", 0), Fake)
        threading.Thread(target=srv.serve_forever, daemon=True).start()
        self.addCleanup(srv.server_close)
        self.addCleanup(srv.shutdown)
        env = dict(os.environ, BEAMGATE_LLM_URL=f"http://127.0.0.1:{srv.server_port}/v1",
                   BEAMGATE_LLM_MODEL="test-model", BEAMGATE_LLM_KEY="k")
        with tempfile.TemporaryDirectory() as d:
            res = tool("llm", "--count", 4, "--out", d, env=env)
            self.assertEqual(res.returncode, 0, res.stderr)
            self.assertIn("4 proposed, 1 rejected by the schema", res.stdout)
            files = sorted(pathlib.Path(d).glob("lm-*.scn"))
            self.assertEqual(len(files), 2, res.stdout)  # GOOD once (same content) + the long one
            text = "".join(f.read_text() for f in files)
            self.assertNotIn("test-model", text)
            self.assertIn("expect beamgate", text)
            self.assertEqual(run(REPLAY, "--quiet", *files).returncode, 0)
        self.assertEqual(seen, [("/v1/chat/completions", "test-model", False, "Bearer k")])


class Sabotage(Build):
    """Switch off the heartbeat rule in a copy: the adversary corpus must find it."""

    def test_no_heartbeat_rule_is_found(self):
        tmp = pathlib.Path(self.enterContext(tempfile.TemporaryDirectory()))
        for sub in ("src", "include", "config"):
            shutil.copytree(ROOT / sub, tmp / sub)
        shutil.copy(ROOT / "Makefile", tmp)
        rules = tmp / "src/core/rules.c"
        src = rules.read_text()
        self.assertIn("            return BG_R_HEARTBEAT;", src)
        rules.write_text(src.replace("            return BG_R_HEARTBEAT;", "            return BG_R_OK;"))
        self.assertEqual(run("make", "-s", "build/host/bin/bg-replay", cwd=tmp).returncode, 0)
        res = tool("report", "--replay", tmp / "build/host/bin/bg-replay", "--out", tmp / "rep")
        self.assertEqual(res.returncode, 1, res.stdout + res.stderr)
        rep = json.loads((tmp / "rep/report.json").read_text())
        self.assertGreater(rep["totals"]["beamgate_unsafe"], 0)
        self.assertIsNotNone(rep["shortest_beamgate_unsafe"])


if __name__ == "__main__":
    unittest.main()
