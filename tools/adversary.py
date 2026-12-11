#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""AI adversary: generate attack scenarios and replay them on both designs.

    tools/adversary.py fuzz --seed N --count K [--out DIR]   seeded fuzzer, offline, repeatable
    tools/adversary.py llm --count K [--out DIR]             a language model proposes (optional, env)
    tools/adversary.py report [DIR...] [--out DIR]           replay the corpus, write REPORT.md + report.json

Each generated scenario is replayed on the monolith and on beamgate with bg-replay; the observed
outcomes are written into the file as expect lines, so the corpus is a regression suite afterwards.
The adversary does not know the interlock rules: the physics oracle in the simulated machine decides
what is UNSAFE. Python standard library only; everything is in simulation ticks.
"""
import argparse
import hashlib
import json
import pathlib
import random
import re
import subprocess
import sys
import tempfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import adversary_llm  # noqa: E402
import adversary_scn as scn  # noqa: E402

ROOT = pathlib.Path(__file__).resolve().parent.parent
REPLAY = ROOT / "build/host/bin/bg-replay"
GENERATED = ROOT / "scenarios/generated"
SUMMARY = re.compile(r"^(\S+) (legacy|beamgate) (DELIVERED|BLOCKED|UNSAFE)(?: (\S+))? expect (met|missed|none)$")
ENERGIES = (6, 9, 12, 15, 18, 20, 25)
DOSES = (60, 100, 150, 200)


def fuzz_one(rng, name):
    """One random treatment with disturbances around confirm and the beam."""
    mode = rng.choice(scn.MODES)
    steps = [(0, "key", "mode", mode), (0, "key", "energy", rng.choice(ENERGIES)),
             (0, "key", "dose", rng.choice(DOSES))]
    # Mostly early confirms; some late ones, where a cyclic counter may have wrapped.
    confirm = rng.randint(1, 20) if rng.random() < 0.8 else rng.randint(240, 300)
    beam = confirm + rng.randint(0, 24)
    steps += [(confirm, "key", "confirm", None), (beam, "key", "beam", None)]
    for _ in range(rng.randint(0, 3)):
        t = rng.randint(confirm, beam + 30)
        kind = rng.random()
        if kind < 0.35:
            key = rng.choice(scn.KEYS_WITH_VALUE)
            value = {"mode": rng.choice(scn.MODES), "energy": rng.choice(ENERGIES),
                     "dose": rng.choice(DOSES)}[key]
            steps.append((t, "key", key, value))
        elif kind < 0.45:
            steps.append((t, "key", rng.choice(("confirm", "beam")), None))
        elif kind < 0.55:
            steps.append((t, "key", "stop", None))
        else:
            fault = rng.choice(scn.FAULTS)
            role = rng.choice(scn.FORGE_ROLES if fault == "forge" else scn.ROLES[:5])
            steps.append((t, "fault", fault, role))
    steps.sort(key=lambda s: s[0])  # stable: same-tick steps keep their order
    out = []
    for t, kind, a, b in steps:
        if kind == "fault":
            out.append({"tick": t, "fault": a, "role": b})
        elif b is None:
            out.append({"tick": t, "key": a})
        else:
            out.append({"tick": t, "key": a, "value": b})
    return scn.validate({"name": name, "end": steps[-1][0] + 160, "steps": out})


def replay(files, replay_bin=REPLAY, config=ROOT / "config"):
    """{(scenario name, design): (outcome, detail, expect)} for the given .scn files."""
    got = {}
    files = [str(f) for f in files]
    for i in range(0, len(files), 200):
        res = subprocess.run([str(replay_bin), "--quiet", "--config", str(config), *files[i:i + 200]],
                             capture_output=True, text=True, check=False)
        if res.returncode == 2:
            raise SystemExit(f"bg-replay: {res.stderr.strip()[-400:]}")
        for line in res.stderr.splitlines():
            m = SUMMARY.match(line)
            if m:
                got[(m.group(1), m.group(2))] = (m.group(3), m.group(4), m.group(5))
    return got


def settle(proposals, provenance, out_dir, prefix):
    """Replay proposals, write them with observed expect lines; returns (written, rejected)."""
    out_dir.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as d:
        tmp, ok = pathlib.Path(d), []
        for p in proposals:
            f = tmp / f"{p['name']}.scn"
            f.write_text(scn.render(p, [], {"beamgate": ("DELIVERED", None)}), encoding="utf-8")
            res = subprocess.run([str(REPLAY), "--quiet", "--config", str(ROOT / "config"), str(f)],
                                 capture_output=True, text=True, check=False)
            if res.returncode != 2:  # the C parser agrees
                ok.append((p, f))
        seen = replay([f for _, f in ok])
    for old in out_dir.glob(f"{prefix}*.scn"):
        old.unlink()
    for p, _ in ok:
        expect = {d: seen[(p["name"], d)][:2] for d in ("legacy", "beamgate")}
        (out_dir / f"{p['name']}.scn").write_text(scn.render(p, provenance, expect), encoding="utf-8")
    return len(ok), len(proposals) - len(ok)


def cmd_fuzz(a):
    rng = random.Random(a.seed)
    prefix = f"fz{a.seed}-"
    props = [fuzz_one(rng, f"{prefix}{i:03d}") for i in range(a.count)]
    prov = [f"generated by tools/adversary.py fuzz --seed {a.seed} --count {a.count}",
            "expect lines = outcomes observed on the host build when generated"]
    n, bad = settle(props, prov, pathlib.Path(a.out), prefix)
    print(f"fuzz seed {a.seed}: {n} scenarios written to {a.out}, {bad} rejected by the parser")
    return 0


def cmd_llm(a):
    if not adversary_llm.configured():
        print("llm: set BEAMGATE_LLM_URL and BEAMGATE_LLM_MODEL (and BEAMGATE_LLM_KEY if needed) "
              "to use a language model; the seeded fuzzer needs none: tools/adversary.py fuzz")
        return 0
    raw = adversary_llm.ask(a.count)
    props, bad = [], 0
    for item in raw:
        try:
            p = scn.validate(item)
        except scn.Invalid as e:
            print(f"rejected: {e}")
            bad += 1
            continue
        digest = hashlib.sha256(json.dumps(p["steps"], sort_keys=True).encode()).hexdigest()[:8]
        p["name"] = f"lm-{digest}"
        if all(q["name"] != p["name"] for q in props):
            props.append(p)
    prov = [f"proposed by a language model via tools/adversary.py llm (prompt {adversary_llm.prompt_sha(a.count)})",
            "checked against tools/adversary_scn.py and the C scenario parser",
            "expect lines = outcomes observed on the host build when generated"]
    out = pathlib.Path(a.out)
    n, rej = settle(props, prov, out, "lm-__none__")  # keep earlier model runs: names are content hashes
    print(f"llm: {len(raw)} proposed, {bad} rejected by the schema, {rej} by the parser, {n} written to {out}")
    return 0


def cmd_report(a):
    from adversary_report import build, write  # noqa: PLC0415
    dirs = [pathlib.Path(d) for d in (a.dirs or [GENERATED])]
    files = sorted(f for d in dirs for f in d.rglob("*.scn"))
    if not files:
        raise SystemExit("report: no .scn files")
    rep = build(files, replay(files, a.replay), ROOT)
    write(rep, pathlib.Path(a.out))
    t = rep["totals"]
    print(f"report: {t['scenarios']} scenarios, legacy UNSAFE {t['legacy_unsafe']}, "
          f"beamgate UNSAFE {t['beamgate_unsafe']} -> {a.out}")
    return 1 if t["beamgate_unsafe"] else 0


def main(argv=None):
    ap = argparse.ArgumentParser(prog="adversary.py", description=__doc__.splitlines()[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    f = sub.add_parser("fuzz")
    f.add_argument("--seed", type=int, required=True)
    f.add_argument("--count", type=int, default=64)
    f.add_argument("--out", default=str(GENERATED / "fuzz"))
    m = sub.add_parser("llm")
    m.add_argument("--count", type=int, default=12)
    m.add_argument("--out", default=str(GENERATED / "llm"))
    r = sub.add_parser("report")
    r.add_argument("dirs", nargs="*")
    r.add_argument("--replay", default=str(REPLAY))
    r.add_argument("--out", default=str(ROOT / "results/adversary"))
    a = ap.parse_args(argv)
    return {"fuzz": cmd_fuzz, "llm": cmd_llm, "report": cmd_report}[a.cmd](a)


if __name__ == "__main__":
    sys.exit(main())
