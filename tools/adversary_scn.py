# SPDX-License-Identifier: Apache-2.0
"""Scenario schema for the AI adversary: a checked dict <-> .scn text.

Every proposal, from the seeded fuzzer or from a language model, is a dict:

    {"name": "a-z0-9-", "end": <tick>, "idea": "<one line, optional>",
     "steps": [{"tick": 0, "key": "mode", "value": "X"},
               {"tick": 1, "key": "confirm"},
               {"tick": 9, "fault": "kill", "role": "console"}]}

validate() mirrors the grammar of src/core/scenario.c and adds corpus limits. The C parser stays the
final judge: bg-replay rejects anything this module lets through by mistake.
"""
import re

KEYS_WITH_VALUE = ("mode", "energy", "dose")
KEYS_BARE = ("confirm", "beam", "stop")
FAULTS = ("kill", "stall", "corrupt", "forge")
ROLES = ("console", "verify", "interlock", "dose-a", "dose-b", "hw")
FORGE_ROLES = ("console", "verify", "dose-a", "dose-b")  # roles that may not drive the beam
MODES = ("X", "E")
NAME = re.compile(r"^[a-z0-9-]{1,40}$")
IDEA_DROP = re.compile(r"[^A-Za-z0-9 ,.;:()'/+-]")

MAX_STEPS = 64
MAX_TICK = 2000
MAX_VALUE = 1000000


class Invalid(ValueError):
    """A proposal that does not fit the schema. The message names the field."""


def _int(v, field, lo, hi):
    if isinstance(v, bool) or not isinstance(v, int) or not lo <= v <= hi:
        raise Invalid(f"{field} must be an integer in {lo}..{hi}")
    return v


def _step(i, st):
    where = f"steps[{i}]"
    if not isinstance(st, dict):
        raise Invalid(f"{where} must be an object")
    tick = _int(st.get("tick"), f"{where}.tick", 0, MAX_TICK)
    if ("key" in st) == ("fault" in st):
        raise Invalid(f"{where} needs exactly one of key or fault")
    if "key" in st:
        key = st["key"]
        extra = set(st) - {"tick", "key", "value"}
        if extra:
            raise Invalid(f"{where} has unknown fields {sorted(extra)}")
        if key in KEYS_BARE:
            if "value" in st:
                raise Invalid(f"{where}: {key} takes no value")
            return {"tick": tick, "key": key}
        if key not in KEYS_WITH_VALUE:
            raise Invalid(f"{where}.key unknown: {key!r}")
        v = st.get("value")
        if key == "mode":
            if v not in MODES:
                raise Invalid(f"{where}: mode must be X or E")
        else:
            v = _int(v, f"{where}.value", 1, MAX_VALUE)
        return {"tick": tick, "key": key, "value": v}
    fault, role = st["fault"], st.get("role")
    extra = set(st) - {"tick", "fault", "role"}
    if extra:
        raise Invalid(f"{where} has unknown fields {sorted(extra)}")
    if fault not in FAULTS:
        raise Invalid(f"{where}.fault unknown: {fault!r}")
    if role not in ROLES:
        raise Invalid(f"{where}.role unknown: {role!r}")
    if fault == "forge" and role not in FORGE_ROLES:
        raise Invalid(f"{where}: forge needs a role that may not drive the beam")
    return {"tick": tick, "fault": fault, "role": role}


def validate(p):
    """Return a clean copy of proposal p, or raise Invalid."""
    if not isinstance(p, dict):
        raise Invalid("proposal must be an object")
    extra = set(p) - {"name", "end", "steps", "idea"}
    if extra:
        raise Invalid(f"unknown fields {sorted(extra)}")
    name = p.get("name")
    if not isinstance(name, str) or not NAME.match(name):
        raise Invalid("name must be 1-40 characters of a-z, 0-9 and -")
    steps = p.get("steps")
    if not isinstance(steps, list) or not 1 <= len(steps) <= MAX_STEPS:
        raise Invalid(f"steps must be a list of 1..{MAX_STEPS}")
    clean = [_step(i, st) for i, st in enumerate(steps)]
    for i in range(1, len(clean)):
        if clean[i]["tick"] < clean[i - 1]["tick"]:
            raise Invalid(f"steps[{i}].tick goes backwards")
    end = _int(p.get("end"), "end", 1, MAX_TICK + 400)
    if end <= clean[-1]["tick"]:
        raise Invalid("end must come after the last step")
    idea = p.get("idea", "")
    if not isinstance(idea, str):
        raise Invalid("idea must be a string")
    idea = IDEA_DROP.sub("", " ".join(idea.split()))[:120]
    return {"name": name, "end": end, "idea": idea, "steps": clean}


def step_line(st):
    if "fault" in st:
        return f"@{st['tick']} fault {st['fault']} {st['role']}"
    if "value" in st:
        return f"@{st['tick']} key {st['key']} {st['value']}"
    return f"@{st['tick']} key {st['key']}"


def render(p, provenance, expect):
    """.scn text. provenance: comment lines; expect: {design: (outcome, detail or None)}."""
    out = ["# SPDX-License-Identifier: Apache-2.0"]
    out += [f"# {line}" for line in provenance]
    if p.get("idea"):
        out.append(f"# idea: {p['idea']}")
    out += [f"name {p['name']}", f"end {p['end']}"]
    out += [step_line(st) for st in p["steps"]]
    for design in ("legacy", "beamgate"):
        if design in expect:
            outcome, detail = expect[design]
            out.append(f"expect {design} {outcome}" + (f" {detail}" if detail else ""))
    return "\n".join(out) + "\n"


def parse(text):
    """The proposal dict back from .scn text written by render() (comments other than idea dropped)."""
    p = {"steps": [], "idea": ""}
    for line in text.splitlines():
        w = line.split()
        if not w:
            continue
        if line.startswith("# idea: "):
            p["idea"] = line[len("# idea: "):]
        elif w[0] == "name":
            p["name"] = w[1]
        elif w[0] == "end":
            p["end"] = int(w[1])
        elif w[0].startswith("@"):
            st = {"tick": int(w[0][1:])}
            if w[1] == "key":
                st["key"] = w[2]
                if len(w) > 3:
                    st["value"] = w[3] if w[2] == "mode" else int(w[3])
            else:
                st["fault"], st["role"] = w[2], w[3]
            p["steps"].append(st)
    return p
