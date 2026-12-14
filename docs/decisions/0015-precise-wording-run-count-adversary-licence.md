# 0015: Precise wording for the run count, the adversary and the licence

Status: accepted (`README.md`, `docs/hantar/HANTAR.md`, `docs/hantar/BORANG.md`, gallery card 6, `ui/strings.json`, `docs/tutorial.md`)

## Context

Three sentences in the public text said more, or less, than the evidence shows. The text is pasted into the submission form from `docs/hantar/HANTAR.md`, so the repository is the place to fix them.

## Decision

1. **Run count.** "Every QNX outcome matches" becomes "151 of the 152 QNX runs met their expected outcome". `results/qnx/RUN.md` has 152 runs; one, `fz1-037`, missed its expected reason and blocked the beam on a missed heartbeat, which is the safe side. Decision 0007 already explains that difference. `tests/test_hantar.py` counts the runs from `results/qnx/RUN.md` and names every miss.
2. **Seeded adversary.** "AI adversary" becomes "seeded adversary". The recorded corpus comes from the seeded generator; the optional language-model path was not used for it. The file names `tools/adversary.py` and `0007-ai-adversary.md` stay as they are, and so do the uploaded video and its description.
3. **Licence line.** "The QNX licence does not allow publishing benchmark results" becomes "QNX asks entries not to publish evaluations of QNX's own software (forum topic 45882). Every figure here is for beamgate's own code." The organiser's forum answer limits the rule to evaluations of QNX's own software. Rule 5 of decision 0001 is stricter than that, and it still holds: no timing figures are added.

## Consequences

- The public text matches `results/qnx/RUN.md`, the generator that wrote the corpus, and the organiser's own wording.
- Each sentence is checked by `tests/test_hantar.py`; a change that brings back the old wording fails the tests.
- Back out: `git revert` the commit that made each change.
