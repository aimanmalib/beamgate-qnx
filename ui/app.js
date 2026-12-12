// SPDX-License-Identifier: Apache-2.0
// Controller: load files, follow the URL hash (#group/scenario@tick), drive playback.
"use strict";

(() => {
  const $ = (id) => document.getElementById(id);
  const T = (k, v) => BgText.t("ui", k, v);
  const app = { settings: null, index: null, run: null, logs: {}, stops: [], tick: 0, playing: false, report: null };

  async function getText(path) {
    const res = await fetch(path, { cache: "no-cache" });
    if (!res.ok) throw new Error(path);
    return res.text();
  }
  const getJson = async (path) => JSON.parse(await getText(path));
  const fromRoot = (file) => `${app.settings.repo_root}/${file}`;

  function fail(file) {
    stop();
    $("status").textContent = T("error_load", { file });
    $("status").dataset.kind = "error";
  }

  function route() {
    const m = /^#([a-z]+)\/([^@]+)(?:@(\d+))?$/.exec(decodeURIComponent(location.hash));
    const [g, s] = (m ? `${m[1]}/${m[2]}` : app.settings.default_run).split("/");
    const group = app.index.groups.find((x) => x.id === g) || app.index.groups[0];
    const run = group.runs.find((r) => r.scenario === s) || group.runs[0];
    return { group, run, tick: m && m[3] ? Number(m[3]) : null };
  }

  function setHash(group, run, tick) {
    const h = `#${group.id}/${run.scenario}${tick ? "@" + tick : ""}`;
    if (location.hash !== h) history.replaceState(null, "", h);
  }

  function drawPicker(group, run) {
    const box = $("groups");
    box.replaceChildren();
    app.index.groups.forEach((g) => {
      const b = document.createElement("button");
      b.type = "button";
      b.textContent = T("group." + g.id);
      b.setAttribute("aria-pressed", String(g === group));
      b.addEventListener("click", () => { location.hash = `#${g.id}/${g.runs[0].scenario}`; });
      box.append(b);
    });
    $("group-note").textContent = T("group_note." + group.id);
    const sel = $("scenario");
    sel.replaceChildren();
    group.runs.forEach((r) => {
      const o = document.createElement("option");
      o.value = r.scenario;
      o.textContent = r.scenario;
      o.selected = r === run;
      sel.append(o);
    });
    sel.onchange = () => { location.hash = `#${group.id}/${sel.value}`; };
  }

  async function drawSummary(group) {
    const box = $("summary");
    box.hidden = group.id !== "adversary";
    if (box.hidden) return;
    try {
      app.report = app.report || (await getJson(fromRoot(app.settings.report)));
      BgView.drawSummary(app.report, $("sum-body"), $("sum-note"));
    } catch (e) { fail(app.settings.report); }
  }

  async function load() {
    stop();
    const { group, run, tick } = route();
    drawPicker(group, run);
    drawSummary(group);
    if (app.run === run) { seek(tick === null ? app.tick : tick); return; }
    $("status").dataset.kind = "";
    $("status").textContent = T("loading");
    try {
      const [legacy, beamgate, scn] = await Promise.all([
        getText(fromRoot(run.legacy.file)), getText(fromRoot(run.beamgate.file)), getText(fromRoot(run.source)),
      ]);
      app.logs = { legacy: BgReplay.parse(legacy), beamgate: BgReplay.parse(beamgate) };
      $("scn").textContent = scn;
    } catch (e) { fail(e.message); return; }
    app.run = run;
    app.group = group;
    app.stops = BgReplay.stops([app.logs.legacy.events, app.logs.beamgate.events]);
    $("scrub").max = String(run.end);
    ["legacy", "beamgate"].forEach((d) => {
      const track = document.querySelector(`.track[data-design="${d}"]`);
      BgView.drawTape(track, BgReplay.tape(app.logs[d].events, run.end), run.end);
    });
    BgView.drawProv($("prov"), app.logs.beamgate.header);
    $("status").textContent = "";
    $("deck").hidden = false;
    seek(tick === null ? 0 : tick);
  }

  function roles(design) {
    return design === "beamgate" ? app.settings.beamgate_roles : app.settings.legacy_tasks;
  }

  function seek(tick) {
    if (!app.run) return;
    const end = app.run.end;
    app.tick = Math.max(0, Math.min(end, Math.round(tick)));
    $("scrub").value = String(app.tick);
    $("scrub").setAttribute("aria-valuetext", T("tick", { t: app.tick, end }));
    $("head").style.left = BgView.pct(app.tick, end);
    $("clock").textContent = T("tick", { t: app.tick, end });
    ["legacy", "beamgate"].forEach((d) => {
      const lane = document.querySelector(`.lane[data-design="${d}"]`);
      const evs = app.logs[d].events;
      BgView.drawLane(lane, d, BgReplay.stateAt(evs, app.tick, roles(d)), evs, app.tick, end);
    });
    if (!app.playing) setHash(app.group, app.run, app.tick);
  }

  let last = 0;
  let carry = 0;
  function frame(now) {
    if (!app.playing) return;
    carry += ((now - last) / 1000) * app.settings.ticks_per_second;
    last = now;
    const whole = Math.floor(carry);
    if (whole > 0) {
      carry -= whole;
      seek(app.tick + whole);
    }
    if (app.tick >= app.run.end) { stop(); return; }
    requestAnimationFrame(frame);
  }

  function drawPlay() {
    const b = $("play");
    b.dataset.playing = String(app.playing);
    b.querySelector(".play-label").textContent = T(app.playing ? "pause" : "play");
  }

  function start() {
    if (!app.run) return;
    if (app.tick >= app.run.end) seek(0);
    app.playing = true;
    carry = 0;
    last = performance.now();
    drawPlay();
    requestAnimationFrame(frame);
  }

  function stop() {
    const was = app.playing;
    app.playing = false;
    drawPlay();
    if (was && app.run) setHash(app.group, app.run, app.tick);
  }

  function setLang(l) {
    BgText.set(l);
    try { localStorage.setItem("beamgate.lang", l); } catch (e) { /* storage may be off */ }
    document.querySelectorAll("[data-lang]").forEach((b) => b.setAttribute("aria-pressed", String(b.dataset.lang === BgText.lang)));
    BgText.apply(document);
    drawPlay();
    if (app.index) { const r = route(); drawPicker(r.group, r.run); drawSummary(r.group); }
    if (app.run) seek(app.tick);
  }

  function wire() {
    $("play").addEventListener("click", () => (app.playing ? stop() : start()));
    $("restart").addEventListener("click", () => { stop(); seek(0); });
    $("back").addEventListener("click", () => { stop(); seek(BgReplay.prev(app.stops, app.tick) ?? 0); });
    $("forward").addEventListener("click", () => { stop(); seek(BgReplay.next(app.stops, app.tick) ?? app.run.end); });
    $("scrub").addEventListener("input", (e) => { stop(); seek(Number(e.target.value)); });
    document.querySelectorAll("[data-lang]").forEach((b) => b.addEventListener("click", () => setLang(b.dataset.lang)));
    window.addEventListener("hashchange", load);
  }

  async function boot() {
    wire();
    try {
      const [strings, settings, index] = await Promise.all([
        getJson("strings.json"), getJson("settings.json"), getJson("runs.json"),
      ]);
      BgText.load(strings);
      app.settings = settings;
      app.index = index;
    } catch (e) {
      $("status").textContent = `Could not load ${e.message}. Serve the repository root over HTTP (bash scripts/ui-serve.sh), then open /ui/.`;
      $("status").dataset.kind = "error";
      return;
    }
    let saved = null;
    try { saved = localStorage.getItem("beamgate.lang"); } catch (e) { /* storage may be off */ }
    setLang(saved && app.settings.langs.includes(saved) ? saved : app.settings.default_lang);
    load();
  }

  document.addEventListener("DOMContentLoaded", boot);
})();
