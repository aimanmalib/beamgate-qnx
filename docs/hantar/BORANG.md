# Submission form: steps 1 and 2, field by field

This sheet follows steps 1 and 2 of the QNX Global Hackathon form on Devpost. Long answers point to a section of
[`HANTAR.md`](HANTAR.md), so each text has one source. The gallery rows below are the files and captions in
`docs/gallery/devpost/gallery.json`, and `tests/test_borang.py` checks that they match.

## Step 1: Project overview

| # | Field | Limit or choices | Answer |
|---|---|---|---|
| 1.1 | Project name (required) | 60 characters | `HANTAR.md`, section "Project name" |
| 1.2 | Elevator pitch (required) | 200 characters | `HANTAR.md`, section "Tagline" |
| 1.3 | Thumbnail | image file | `docs/gallery/devpost/1-replay.png` |

## Step 2: Project details

| # | Field | Limit or choices | Answer |
|---|---|---|---|
| 2.1 | About the project (required) | Markdown, no limit shown | `HANTAR.md`, the text between the two comment markers in "About the project" |
| 2.2 | Built with (required) | 25 tags | `HANTAR.md`, section "Built with" |
| 2.3 | "Try it out" links | URLs | `HANTAR.md`, section "Links": the repository, the hosted replay demo (https://aimanmalib.github.io/beamgate-qnx/) and the tutorial |
| 2.4 | Image gallery | JPG, PNG or GIF, 5 MB, 3:2, 15 images | The 8 PNG files in `docs/gallery/devpost/` (1500 x 1000), in the order below, captions below |
| 2.5 | Demo video URL (required) | YouTube only, public | https://youtu.be/lpn6esb0QEg (the same link as `HANTAR.md` "Links" and the README) |

Gallery captions. Captions over 119 characters did not fit on a draft of this form, so each one is 119 or fewer.
Every card carries the line "Educational simulation, not a medical device." The cards are built by
`tools/gallery.py` from committed files (decision 0011).

| Image | Caption |
|---|---|
| 1-replay.png | The same keystrokes on two designs, replayed from a QNX 8.0 run: the monolith fires an unsafe beam, beamgate holds it. |
| 2-designs.png | Left, one process and one shared setup record. Right, separate QNX processes; only the interlock may open the beam. |
| 3-history.png | I rebuilt two known failure classes as operator scenarios. On QNX 8.0 the monolith goes unsafe; beamgate blocks both. |
| 4-faults.png | Faults injected into live QNX 8.0 processes: beamgate blocked all seven and named why. The monolith went unsafe in 4. |
| 5-forged-write.png | The console tries to switch the beam on by itself. The resource manager refuses the open; true dose 0. |
| 6-adversary.png | A seeded adversary wrote 64 scenarios. 14 were unsafe on the monolith and 0 on beamgate, then all ran on QNX 8.0. |
| 7-codelab.png | The codelab adds a dose limit in config and one rule in C. A dose of 900 is then blocked on QNX 8.0 with rx-limit. |
| 8-bahasa.png | The dashboard also speaks Bahasa Melayu. Here the forged beam write from the QNX 8.0 run is held and the reason named. |
