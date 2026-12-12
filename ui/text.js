// SPDX-License-Identifier: Apache-2.0
// UI text: every visible word comes from strings.json. No text lives in code.
"use strict";

const BgText = (() => {
  let all = {};
  let lang = "en";
  const HTML_LANG = { en: "en", bm: "ms" };

  // t("ui", "tick", {t: 4}) -> "Tick 4 of …"; keys may contain dots ("lamp.on").
  // A missing key falls back to English, then to the key itself.
  function t(section, key, vars) {
    const pick = (l) => all[l] && all[l][section] && all[l][section][key];
    let s = pick(lang);
    if (s === undefined) s = pick("en");
    if (s === undefined) s = key;
    return String(s).replace(/\{(\w+)\}/g, (m, name) =>
      vars && vars[name] !== undefined && vars[name] !== null ? String(vars[name]) : "");
  }

  // Word for a value from the logs (role, reason, key, fault, hazard); raw value when unknown.
  function word(section, value) {
    const s = all[lang] && all[lang][section] && all[lang][section][value];
    return s !== undefined ? s : value;
  }

  function apply(root) {
    root.querySelectorAll("[data-t]").forEach((el) => {
      const [section, ...rest] = el.dataset.t.split(".");
      el.textContent = t(section, rest.join("."));
    });
    root.querySelectorAll("[data-t-label]").forEach((el) => {
      const [section, ...rest] = el.dataset.tLabel.split(".");
      el.setAttribute("aria-label", t(section, rest.join(".")));
    });
    document.documentElement.lang = HTML_LANG[lang] || lang;
    document.title = t("ui", "doc_title");
  }

  return {
    load(data) { all = data; },
    set(l) { if (all[l]) lang = l; },
    get lang() { return lang; },
    t, word, apply,
  };
})();
