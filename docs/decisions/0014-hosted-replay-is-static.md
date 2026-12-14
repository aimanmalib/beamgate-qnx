# 0014. The hosted replay is a static copy of committed logs

Status: accepted

## Context

Reviewers asked to see the dashboard without cloning the repository. The QNX licence for this event does not allow QNX software to run on servers or in the cloud, so a hosted demo cannot build or run beamgate on QNX. The dashboard never needed that: it only replays JSON lines that the QNX target already wrote and that are committed under `results/`.

## Decision

- `tools/pages_site.py` builds `_site/` from files in the repository: `ui/`, every log and scenario that `ui/runs.json` names, the report that `ui/settings.json` names, and the logo the page links. Paths keep the repository layout, so `repo_root: ".."` still works. A missing file is an error that names the file; a file type outside a short list (html, js, css, json, jsonl, woff2, svg, png, scn, txt) is refused. `--check` verifies the list without writing.
- `_site/index.html` forwards to `ui/` and repeats the disclaimer in English and Bahasa Melayu, taken from `ui/strings.json`.
- `.github/workflows/pages.yml` runs `tools/pages_site.py` and publishes `_site` with the GitHub Pages actions. It starts only by hand (`workflow_dispatch`), because Pages is switched on only once the repository is public. It installs nothing and builds nothing.
- The local path stays: `bash scripts/ui-serve.sh` serves the same files on 127.0.0.1.

## Consequences

- The hosted page shows exactly the runs in `results/qnx/`; new runs appear only after they are committed and the workflow is started again.
- No QNX software, headers or binaries reach the hosted copy; `tests/test_pages_site.py` checks that every file in the site is one of the listed types, that none is an ELF binary, and that the site stays under 5 MB.
- Undo: delete the workflow and switch Pages off in the repository settings; the dashboard keeps working locally.
