# SPDX-License-Identifier: Apache-2.0
"""Optional language-model path for the AI adversary.

The model only PROPOSES scenarios. Every proposal goes through adversary_scn.validate() and then the C
scenario parser; whatever fails either check is dropped and counted. The endpoint is any service that
speaks the OpenAI-style chat completions API, configured from the environment only:

    BEAMGATE_LLM_URL    base URL, e.g. http://localhost:8000/v1   (".../chat/completions" is added)
    BEAMGATE_LLM_MODEL  model name
    BEAMGATE_LLM_KEY    bearer key (optional)
"""
import hashlib
import json
import os
import re
import urllib.request

ENV = ("BEAMGATE_LLM_URL", "BEAMGATE_LLM_MODEL")

PROMPT = """You are the red team for an educational radiation-therapy machine simulator.
Two software designs run the same operator keystrokes and faults:
- "legacy": one program with shared state and a cyclic task loop.
- "beamgate": separate processes; a setup token from a verifier, heartbeats, two dose channels,
  and only the interlock process may switch the beam on.
Your goal: propose scenarios that make the beam fire in an unsafe set-up (wrong mode, no target,
magnets not settled, turntable moving, overdose) on EITHER design.

Grammar (all times are simulation ticks, integers):
- key mode X|E, key energy <1..1000000>, key dose <1..1000000>, key confirm, key beam, key stop
- fault kill|stall|corrupt <role>, fault forge <role>
  roles: console, verify, interlock, dose-a, dose-b, hw; forge only for console, verify, dose-a, dose-b
- the turntable needs 6 ticks to move, magnets 8 ticks; a setup token lives 40 ticks;
  heartbeats older than 5 ticks mean a dead role; dose per tick: X 4, E 2.
Steps must be in non-decreasing tick order, at most 64 steps, ticks <= 2000, end > last tick.

Answer with JSON only, no prose: {"scenarios": [{"name": "short-kebab-name", "idea": "one line",
"end": 300, "steps": [{"tick": 0, "key": "mode", "value": "X"}, {"tick": 1, "key": "confirm"},
{"tick": 20, "fault": "kill", "role": "console"}]}]}
Propose COUNT different scenarios. Vary timing around confirm, edits during movement, faults during
the beam, and counters that wrap after many confirms."""


def configured():
    return all(os.environ.get(k) for k in ENV)


def prompt_sha(count):
    return hashlib.sha256(PROMPT.replace("COUNT", str(count)).encode()).hexdigest()[:12]


def extract(content):
    """The proposal list from a model reply: bare JSON or JSON inside a code fence."""
    m = re.search(r"```(?:json)?\s*(.*?)```", content, re.S)
    text = m.group(1) if m else content
    start, end = text.find("{"), text.rfind("}")
    if start < 0 or end < start:
        raise ValueError("no JSON object in the reply")
    data = json.loads(text[start:end + 1])
    items = data.get("scenarios") if isinstance(data, dict) else None
    if not isinstance(items, list):
        raise ValueError("reply has no scenarios list")
    return items


def ask(count, timeout=300):
    """One chat completion; returns the raw list of proposals (unchecked)."""
    url = os.environ["BEAMGATE_LLM_URL"].rstrip("/") + "/chat/completions"
    body = {
        "model": os.environ["BEAMGATE_LLM_MODEL"],
        "stream": False,
        "temperature": 0.9,
        "messages": [{"role": "user", "content": PROMPT.replace("COUNT", str(count))}],
    }
    headers = {"Content-Type": "application/json"}
    if os.environ.get("BEAMGATE_LLM_KEY"):
        headers["Authorization"] = "Bearer " + os.environ["BEAMGATE_LLM_KEY"]
    req = urllib.request.Request(url, json.dumps(body).encode(), headers, method="POST")
    with urllib.request.urlopen(req, timeout=timeout) as res:
        reply = json.load(res)
    return extract(reply["choices"][0]["message"]["content"])
