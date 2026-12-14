# 0017. A ten-slide deck printed from committed facts

Status: accepted

## Context

Judges asked for slides they can read without running anything. A deck written by hand drifts from the code and the logs.

## Decision

- `deck/kandungan.json` holds the slide text. A separate deck tool prints it to `docs/deck.pdf` and writes `deck/index.html`, `deck/meta.json` (the text on each slide) and `deck/JANA.json` (the PDF hash and the source files). The PDF is committed; the tool is not part of this repository.
- Every number on a slide must appear in `README.md` or `results/adversary/REPORT.md`. The tool refuses to print otherwise, and `tests/test_deck.py` checks it again from `deck/meta.json`.
- The colours and fonts are the replay dashboard's (`deck/tema.css` reads the values of `ui/style.css` and the fonts in `ui/fonts/`). Every slide uses the dark surface, like the dashboard.
- The historical case and its maker are not named on any slide (decision 0013). The first and last slides say "Educational simulation, not a medical device." No timing figures.
- Shell-style capitals in slide prose (error names, signal names, outcome words) are written out in plain words; the terminal slide keeps the real `bg-replay` output.

## Consequences

- If a README count changes, `tests/test_deck.py` fails until the deck is printed again.
- The repository and hosted replay links on the slides answer only once the repository is public.
- Undo: delete `deck/` and `docs/deck.pdf` and remove the slides link.
