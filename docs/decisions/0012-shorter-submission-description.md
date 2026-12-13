# 0012 — A shorter submission description

Status: accepted (`docs/hantar/HANTAR.md`, between the `huraian mula` and `huraian akhir` markers)

## Context

The "About the project" text in `docs/hantar/HANTAR.md` was 1383 words. Judges read many entries, and a text that long is skimmed, not read. The other entries in this event keep their description at 900 words or fewer, with at least 500. The text is pasted into the form from this file at submit time, so the file is the only copy to change.

## Decision

1. **The description is 849 words, at most 900.** Words are counted the same way the house submission check counts them, on the text between the two markers.
2. **Kept unchanged:** the disclaimer; the credit to Leveson and Turner (IEEE Computer, 1993) and the whole first paragraph of Inspiration, word for word; the run totals and the three-row table that `tests/test_hantar.py` checks against `results/`; the named rules `token-stale` and `hw-moving` and the `EPERM` refusal; the QNX calls that show the design uses QNX (`resmgr_attach`, `io_open`, `name_attach`, `MsgSend`, `MsgReply`, `procmgr_ability`, `timer_create`); all ten section headings in the form's order; and the four judging criteria, word for word.
3. **Removed or merged:** repeats between sections (the single rulebook, the absence of timing figures), the details of the three target scripts, the per-file config list, the adversary note on detection order (still in decision 0007), the shared-target housekeeping, the "real faults" item, the codelab line in Accomplishments, and most of the Limitations list.
4. **No new claims.** Shortening only cuts and joins sentences; every number in the new text was already in the old one.

## Consequences

- The longer detail still lives in the README, the decisions and `docs/tutorial.md`; nothing was lost from the repository.
- A future result that changes a count still fails `tests/test_hantar.py` until this text is updated.
- Back out: `git revert` the commit that made this change.
