// SPDX-License-Identifier: Apache-2.0
// Pure replay logic: turn a run log (JSON lines, simulation ticks) into the state at a tick.
// No DOM here. The safety decisions were made by the C core during the run; this file only reads them.
"use strict";

const BgReplay = (() => {
  const RX_KEYS = ["mode", "energy", "dose"];
  const HIDDEN = new Set(["header", "start"]);

  function parse(text) {
    const events = [];
    let header = null;
    text.split("\n").forEach((line) => {
      if (!line.trim()) return;
      const ev = JSON.parse(line);
      if (ev.ev === "header") header = ev;
      else if (!HIDDEN.has(ev.ev)) events.push(ev);
    });
    return { header, events };
  }

  // State of one design after every event at or before `tick`.
  function stateAt(events, tick, roles) {
    const s = {
      lamp: "off", reason: null, hazard: null, rx: {}, token: null, copied: null,
      procs: Object.fromEntries(roles.map((r) => [r, "alive"])), outcome: null, shown: 0,
    };
    for (const ev of events) {
      if (ev.tick > tick) break;
      s.shown += 1;
      switch (ev.ev) {
        case "key":
          if (RX_KEYS.includes(ev.key) && ev.value !== undefined) s.rx[ev.key] = ev.value;
          break;
        case "token": s.token = { seq: ev.seq, mode: ev.mode, energy: ev.energy }; break;
        case "setup-copied": s.copied = { mode: ev.mode }; break;
        case "beam-on": if (s.lamp !== "unsafe") { s.lamp = "on"; s.reason = null; } break;
        case "beam-off": if (s.lamp !== "unsafe") { s.lamp = "off"; s.reason = ev.reason; } break;
        case "block": if (s.lamp !== "unsafe") { s.lamp = "held"; s.reason = ev.reason; } break;
        case "hazard": s.lamp = "unsafe"; s.hazard = ev.hazard; break;
        case "fault": if (ev.role in s.procs) s.procs[ev.role] = ev.fault; break;
        case "forge": if (ev.src in s.procs) s.procs[ev.src] = "forge"; break;
        case "outcome": s.outcome = ev; break;
        default: break;
      }
    }
    return s;
  }

  // Marks for the tape: a mark per event kind that matters, plus beam-on and hazard spans.
  function tape(events, end) {
    const marks = [];
    const spans = [];
    let on = null;
    let hazard = null;
    for (const ev of events) {
      const kind = {
        key: "key", token: "token", "beam-on": "on", "beam-off": "off", block: "block",
        hazard: "hazard", fault: "fault", forge: "fault", "beam-open-denied": "block",
        "check-skipped": "fault", halted: "fault",
      }[ev.ev];
      if (kind) marks.push({ tick: ev.tick, kind });
      if (ev.ev === "beam-on" && on === null) on = ev.tick;
      if ((ev.ev === "beam-off" || ev.ev === "block") && on !== null) {
        spans.push({ from: on, to: ev.tick, kind: "on" });
        on = null;
      }
      if (ev.ev === "hazard" && hazard === null) hazard = ev.tick;
    }
    if (on !== null) spans.push({ from: on, to: end, kind: "on" });
    if (hazard !== null) spans.push({ from: hazard, to: end, kind: "hazard" });
    return { marks, spans };
  }

  // Sorted distinct ticks with an event in any of the given logs: the stops for step back / forward.
  function stops(logs) {
    const set = new Set([0]);
    logs.forEach((evs) => evs.forEach((ev) => set.add(ev.tick)));
    return [...set].sort((a, b) => a - b);
  }

  function next(list, tick) { return list.find((x) => x > tick); }
  function prev(list, tick) { return [...list].reverse().find((x) => x < tick); }

  return { parse, stateAt, tape, stops, next, prev };
})();

if (typeof module !== "undefined") module.exports = BgReplay;
