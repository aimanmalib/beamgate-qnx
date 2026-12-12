# SPDX-License-Identifier: Apache-2.0
"""Drive the replay dashboard in real browsers and save screenshots.

Serves the repository root on 127.0.0.1, then in Chromium (desktop) and WebKit
(iPhone 13 and a 320 px wide phone) it presses the demo path: Play, step forward,
switch scenario set, switch language. Every step and every overflow check lands
in <out>/report.json; the exit code is 1 when any step fails.

Needs the Python Playwright package with Chromium and WebKit installed.
"""
import argparse
import functools
import http.server
import json
import pathlib
import sys
import threading

from playwright.sync_api import sync_playwright

ROOT = pathlib.Path(__file__).resolve().parent.parent
OVERFLOW_JS = "() => [document.documentElement.scrollWidth, document.documentElement.clientWidth]"


class Quiet(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass


def serve():
    handler = functools.partial(Quiet, directory=str(ROOT))
    httpd = http.server.ThreadingHTTPServer(("127.0.0.1", 0), handler)
    threading.Thread(target=httpd.serve_forever, daemon=True).start()
    return httpd, f"http://127.0.0.1:{httpd.server_address[1]}/ui/"


class Run:
    def __init__(self, out, name):
        self.out, self.name, self.steps = out, name, []

    def step(self, label, fn):
        try:
            fn()
            self.steps.append({"view": self.name, "step": label, "ok": True})
        except Exception as e:  # report every failure, keep going
            self.steps.append({"view": self.name, "step": label, "ok": False, "error": str(e)[:300]})

    def shot(self, page, label):
        path = self.out / f"{self.name}-{label}.png"
        page.screenshot(path=str(path), full_page=True)

    def no_overflow(self, page, label):
        sw, cw = page.evaluate(OVERFLOW_JS)
        if sw > cw:
            raise AssertionError(f"horizontal overflow {sw} > {cw}")
        self.steps.append({"view": self.name, "step": f"overflow-{label}", "ok": True})


def demo_path(page, url, run):
    """The path a judge takes. Each step clicks; none only loads a URL."""
    run.step("load", lambda: (page.goto(url + "#history/edit-race"),
                              page.wait_for_selector(".lane[data-design=legacy] .log li")))
    run.step("click-play-to-end", lambda: (page.click("#play"),
                                           page.wait_for_selector('.verdict[data-outcome="UNSAFE"]', timeout=20000),
                                           page.wait_for_selector('.lane[data-design=beamgate] .verdict[data-outcome="BLOCKED"]')))
    run.no_overflow(page, "edit-race-end")
    run.shot(page, "edit-race")
    run.step("click-restart-and-step", lambda: (page.click("#restart"), page.click("#forward"), page.click("#forward"),
                                                page.click("#forward"), page.click("#forward")))
    run.step("click-faults", lambda: (page.click(".groups button:nth-child(2)"),
                                      page.wait_for_function("location.hash.startsWith('#faults/')")))
    run.step("pick-forge-beam", lambda: (page.select_option("#scenario", "forge-beam"),
                                         page.wait_for_function("document.querySelector('#scn').textContent.includes('forge-beam')")))
    run.step("scrub-to-end", lambda: (page.focus("#scrub"), page.keyboard.press("End"),
                                      page.wait_for_selector(".ev-beam-open-denied")))
    run.step("open-sources", lambda: (page.click(".sources details:nth-child(1) summary"),
                                      page.click(".sources details:nth-child(2) summary")))
    run.no_overflow(page, "forge-beam")
    run.shot(page, "forge-beam")
    run.step("click-bahasa", lambda: (page.click('[data-lang="bm"]'),
                                      page.wait_for_function("document.documentElement.lang === 'ms'")))
    run.step("click-adversary", lambda: (page.click(".groups button:nth-child(3)"),
                                         page.wait_for_selector("#summary:not([hidden]) tbody tr")))
    run.step("play-adversary", lambda: (page.click("#play"),
                                        page.wait_for_function("document.querySelector('#play').dataset.playing === 'false'",
                                                               timeout=20000)))
    run.no_overflow(page, "adversary-bm")
    run.shot(page, "adversary-bm")
    run.step("click-english", lambda: page.click('[data-lang="en"]'))


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("out", type=pathlib.Path, help="folder for screenshots and report.json")
    args = ap.parse_args(argv)
    args.out.mkdir(parents=True, exist_ok=True)
    httpd, url = serve()
    steps = []
    with sync_playwright() as p:
        views = [
            ("desktop", p.chromium, {"viewport": {"width": 1440, "height": 900}}),
            ("iphone13", p.webkit, dict(p.devices["iPhone 13"])),
            ("w320", p.webkit, {**p.devices["iPhone SE"], "viewport": {"width": 320, "height": 640}}),
        ]
        for name, engine, ctx in views:
            browser = engine.launch()
            page = browser.new_context(**ctx).new_page()
            errors = []
            page.on("pageerror", lambda e, errors=errors: errors.append(str(e)))
            run = Run(args.out, name)
            demo_path(page, url, run)
            if errors:
                run.steps.append({"view": name, "step": "page-errors", "ok": False, "error": errors[:3]})
            steps += run.steps
            browser.close()
    httpd.shutdown()
    (args.out / "report.json").write_text(json.dumps(steps, indent=1) + "\n")
    bad = [s for s in steps if not s["ok"]]
    print(f"{len(steps) - len(bad)}/{len(steps)} steps ok")
    for s in bad:
        print("FAIL", s["view"], s["step"], s.get("error", ""))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
