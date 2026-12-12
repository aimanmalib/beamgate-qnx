// SPDX-License-Identifier: Apache-2.0
// Drawing: state from replay.js plus words from text.js -> DOM. No decisions are made here.
"use strict";

const BgView = (() => {
  const T = (k, v) => BgText.t("ui", k, v);
  const W = (section, v) => BgText.word(section, v);

  function el(tag, cls, text) {
    const n = document.createElement(tag);
    if (cls) n.className = cls;
    if (text !== undefined) n.textContent = text;
    return n;
  }

  // One log line in words. Values from the log are passed through the word tables first.
  function eventText(ev) {
    const v = { ...ev };
    if (ev.key) v.key = W("key", ev.key);
    if (ev.role) v.role = W("role", ev.role);
    if (ev.src) v.src = W("role", ev.src);
    if (ev.reason) v.reason = W("reason", ev.reason);
    if (ev.hazard) v.hazard = W("hazard", ev.hazard);
    if (ev.fault) v.fault = W("fault", ev.fault);
    if (ev.outcome) v.outcome = T("outcome." + ev.outcome);
    if (ev["forged-by"]) v.forged = W("role", ev["forged-by"]);
    let key = ev.ev;
    if (ev.ev === "key" && ev.value !== undefined) key = "key_value";
    if (ev.ev === "beam-on" && ev["forged-by"]) key = "beam-on-forged";
    return BgText.t("ev", key, v);
  }

  function pct(tick, end) { return `${Math.min(100, (100 * tick) / Math.max(1, end))}%`; }

  function drawTape(track, tp, end) {
    const box = track.querySelector(".marks");
    box.replaceChildren();
    tp.spans.forEach((s) => {
      const n = el("span", `span ${s.kind}`);
      n.style.left = pct(s.from, end);
      n.style.width = `calc(${pct(s.to, end)} - ${pct(s.from, end)})`;
      box.append(n);
    });
    tp.marks.forEach((m) => {
      const n = el("span", `mark ${m.kind}`);
      n.style.left = pct(m.tick, end);
      box.append(n);
    });
  }

  function fact(dl, term, value, muted) {
    dl.append(el("dt", "", term), el("dd", muted ? "muted" : "", value));
  }

  function drawFacts(dl, design, s) {
    dl.replaceChildren();
    const rx = s.rx;
    const hasRx = rx.mode !== undefined || rx.energy !== undefined || rx.dose !== undefined;
    fact(dl, T("rx"), hasRx ? T("rx_value", rx) : T("rx_none"), !hasRx);
    if (design === "beamgate") {
      fact(dl, T("token"), s.token ? T("token_value", s.token) : T("token_none"), !s.token);
    } else {
      fact(dl, T("copied"), s.copied ? T("copied_value", s.copied) : T("token_none"), !s.copied);
    }
  }

  function drawProcs(ul, s) {
    ul.replaceChildren();
    Object.entries(s.procs).forEach(([role, st]) => {
      const li = el("li", `proc ${st === "alive" ? "alive" : "hit"}`);
      li.dataset.state = st;
      li.append(el("span", "proc-name", W("role", role)), el("span", "proc-state", T("proc." + st)));
      ul.append(li);
    });
  }

  function drawVerdict(box, s, end) {
    box.replaceChildren();
    const o = s.outcome;
    box.dataset.outcome = o ? o.outcome : "";
    if (!o) {
      box.append(el("p", "pending", T("verdict_pending", { end })));
      return;
    }
    const why = o.reason ? W("reason", o.reason) : o.hazard ? W("hazard", o.hazard) : "";
    box.append(el("p", "v-head", T("outcome." + o.outcome)));
    if (why) box.append(el("p", "v-why", why));
    box.append(el("p", "v-dose", T("verdict_dose", { dose: o.true_dose })));
  }

  function drawLog(ol, events, tick) {
    ol.replaceChildren();
    const shown = events.filter((ev) => ev.tick <= tick && ev.ev !== "outcome");
    if (!shown.length) {
      ol.append(el("li", "empty", T("events_empty")));
      return;
    }
    shown.forEach((ev) => {
      const li = el("li", `ev ev-${ev.ev}${ev.tick === tick ? " now" : ""}`);
      li.append(el("span", "ev-tick", String(ev.tick)), el("span", "ev-text", eventText(ev)));
      ol.append(li);
    });
    ol.scrollTop = ol.scrollHeight;
  }

  function drawLane(lane, design, s, events, tick, end) {
    const lamp = lane.querySelector(".lamp");
    lamp.dataset.state = s.lamp;
    lamp.querySelector(".lamp-text").textContent = T("lamp." + s.lamp);
    drawFacts(lane.querySelector(".facts"), design, s);
    drawProcs(lane.querySelector(".procs ul"), s);
    drawVerdict(lane.querySelector(".verdict"), s, end);
    drawLog(lane.querySelector(".log"), events, tick);
  }

  function drawProv(dl, header) {
    dl.replaceChildren();
    if (!header) return;
    fact(dl, T("prov_target"), header.uname);
    fact(dl, T("prov_commit"), header.sha);
    fact(dl, T("prov_command"), header.command);
  }

  function drawSummary(report, body, note) {
    body.replaceChildren();
    ["legacy", "beamgate"].forEach((d) => {
      const o = report.outcomes[d] || {};
      const tr = el("tr");
      const th = el("th", "", T("lane." + d));
      th.scope = "row";
      tr.append(th);
      ["UNSAFE", "BLOCKED", "DELIVERED"].forEach((k) => {
        const td = el("td", k === "UNSAFE" && o[k] ? "bad" : "", String(o[k] || 0));
        tr.append(td);
      });
      body.append(tr);
    });
    note.textContent = T("summary_note", { count: report.totals.scenarios });
  }

  return { eventText, drawTape, drawLane, drawProv, drawSummary, pct };
})();
