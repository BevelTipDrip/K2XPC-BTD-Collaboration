---
id: input-latency
kind: issue
title: "From the hand to the screen: how late a turn is seen, the author's build against ours, and what of it we can win back"
state: open
priority: high
opened: 2026-12-29
updated: 2026-12-29
cards:
  - "[[present-thread]]"
  - "[[frames-ahead]]"
  - "[[even-clock]]"
issues:
  - "[[even-pace]]"
  - "[[deck-pacing]]"
  - "[[upstream-contributions]]"
docs:
  - latency-test-plan.md
  - data/present-thread-2026-12-28.txt
---
## Now (2026-12-29)

**The user** asks for a comparison on the desktop, RTSS off: the author's build and cap; his cap with our speed and nothing that adds delay; our cap the same way; our cap at its steadiest; Reflex; and "some of the things that let the CPU run ahead may not be as necessary, we may be able to claw back a lot of latency".
Measured from input to picture, with the worst 10, 5, 1 and 0.1 %. **The plan is written: [latency-test-plan](../docs/latency-test-plan.md); nothing of it is built or run.** Waiting for the user's go.

## Found while planning

- The author's fixed rates read the input just in time (`input_soon`, his `docs/INPUT.md`); at UNCAPPED that is off, and the user plays UNCAPPED with RTSS. So the way the user plays reads its input too early.
- With `KZ_FRAMES_AHEAD=2` at a fixed rate that wait aims at the blank of an older frame. Measured in old recordings: one frame more waits in the queue (three leave after the game's last step, at 60 and 120). Inferred: the input is read a whole period too early (16.7 ms at 60, 8.3 at 120, 4.2 at 237). The Deck's runs have one frame ahead.
- `KZ_REFLEX=1` sleeps after the input has been read: it cannot save delay. The place for it is `input_soon`.
- Only turning the view is read per frame. Moving and firing wait for the game's 15 Hz tick (0 to 67 ms) in every build.
- Our delays at 237 were 4.2 ms too short (k2xseen.py took the refresh of the frame before); corrected in the data file. The differences stay.
- "The game's step to the screen" on the Deck may be a frame off as a whole (two frames leave after the last step); between two runs with the same number ahead the difference holds, and so does "last commands to the screen".

## Ruled out

## Evidence

- [Data](../docs/data/present-thread-2026-12-28.txt), "CORRECTION, 2026-12-29".

## Timeline

- 2026-12-29: opened; the plan written.
