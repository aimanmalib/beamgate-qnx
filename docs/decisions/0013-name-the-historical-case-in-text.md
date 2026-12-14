# 0013: Name the historical case in the text

Status: accepted (`README.md`, `docs/hantar/HANTAR.md`)

## Context

Until now the README and the submission text said only "a radiotherapy machine in the 1980s". A reader who knows the field recognised the case; a reader who did not had to find the reference at the bottom of the README. The lesson this project teaches is that case, so hiding its name made the opening vaguer than it needs to be.

## Decision

1. **The case is named in one sourced paragraph.** The first prose paragraph of the README and the first paragraph of Inspiration in `docs/hantar/HANTAR.md` carry the same 69-word paragraph, word for word. It gives the dates, the outcome and the four software causes found by Leveson and Turner (IEEE Computer, 1993). The README's old opening of "Why" is replaced by it, so the story is told once.
2. **It opens "Why", just below the first screen.** The first screen of the README keeps to short sentences: title, links, the disclaimer with the one-line summary, and the picture of the two designs. The paragraph has a 53-word sentence, so it starts "Why" instead. To keep it the first prose paragraph, the clinical-use sentence moved to Limits and the "Judges in 2 minutes" steps became a list.
3. **Text only.** The name does not appear in the video, its description, the slides, the dashboard, the gallery images or the form checklist. Those are media, and the rule I follow there is no third-party product names or marks.
4. **The maker is named nowhere.** The paragraph is about software design, not about a company.
5. **Tests hold it in place.** `tests/test_hantar.py` checks that both paragraphs equal one constant, that the case name appears nowhere else in the submission text, and that the maker is never named. `tests/test_borang.py`, `tests/test_ui.py` and the gallery checks keep their full ban.

## Consequences

- The submission description grows from 853 to 856 words, still at most 900 (decision 0012).
- Any edit to the paragraph has to be made in both files and in the test constant, or the host tests turn red.
- Back out: `git revert` the commit that made this change; the tests return to the full ban.
