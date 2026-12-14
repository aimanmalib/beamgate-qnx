# 0016. The Pages site has no `.nojekyll` marker

Status: accepted

## Context

`tools/pages_site.py` wrote an empty `_site/.nojekyll`. Decision 0014 says every file in the site is one of a short list of types, and the test skipped this one file by name. A marker file with no extension is outside that list.

## Decision

- The builder no longer writes `.nojekyll`. The workflow publishes `_site` as an artifact with `actions/upload-pages-artifact` and `actions/deploy-pages`; that path serves the files as they are and does not run Jekyll, so the marker did nothing.
- `tests/test_pages_site.py` checks every file in `_site`, dotfiles included, against the list. It fails on the old builder.

## Consequences

- The site holds only the listed file types.
- Undo: if Pages is ever switched to "deploy from a branch", Jekyll runs again; add the marker back and add it to the list in decision 0014 and the test.
