# 0011 — A 3:2 gallery for the submission form

Status: accepted (`tools/gallery.py`, `docs/gallery/devpost/`, `docs/hantar/BORANG.md`)

## Context

The form's image gallery asks for 3:2 images, and its first image is also the thumbnail. The repository had no such image: `docs/media/` holds an SVG and two dashboard shots in other shapes, and the video stills are build outputs that are not committed. A draft of this form cut captions longer than 119 characters. The gallery is public, so it follows the same rules as the rest of the repository: no timing figures from the target (decision 0010), no name of the historical machine or its maker (decision 0009), and the disclaimer on every surface.

## Decision

1. **Eight cards at 1500 x 1000, in form order.** `docs/gallery/devpost/gallery.json` holds every title, caption and source; the tool holds no text. Card 1 (the replay) is the thumbnail.
2. **Three kinds of card.**
   - `terminal`: lines picked by pattern from committed files under `results/` or `docs/`, shown as plain text or as a table. A gap between picked lines is shown as "…". No line is typed by hand, and a pattern that finds nothing fails the build.
   - `figure`: a committed SVG (`docs/media/designs.svg`).
   - `page`: the replay dashboard in `ui/`, served on 127.0.0.1 and opened at a committed QNX run and tick. `hide` removes the event log column, so the two lanes stay readable at thumbnail size; card 5 shows the events themselves.
3. **The footer is always the English disclaimer**, "Educational simulation, not a medical device.", on the Bahasa Melayu card too. The judges read English, and the disclaimer must not depend on the card's language.
4. **The tool refuses a bad card.** `tools/gallery.py` fails with a named message when a caption is over 119 characters, when a picked line or a caption matches a timing figure or a historical name, when content overflows the card, or when a PNG is not 1500 x 1000 or is over 5 MB. `--check` compares the card pages with the hashes in `cards.json` and fails when a source changed.
5. **The form sheet follows the config.** `docs/hantar/BORANG.md` gives steps 1 and 2 of the form: short answers point to sections of `HANTAR.md`, and the gallery table lists the PNG files and captions in config order. `tests/test_borang.py` checks the table against `gallery.json`, the thumbnail against the first card, and the caption limit. `tests/test_gallery.py` checks that every line on a card is a line of its source and every number in a caption appears in its sources.
6. **Only the render path needs a browser.** Tests use `--html-only`, so CI needs no browser.

## Consequences

- A new run that changes a result makes `--check` fail until the gallery is rendered again; a changed count in a caption fails its test.
- Uploading the images to the form is a manual step, read from `BORANG.md`.
- Back out: delete `docs/gallery/devpost/`, `tools/gallery.py`, `docs/hantar/BORANG.md` and the two tests. Nothing else reads them.
