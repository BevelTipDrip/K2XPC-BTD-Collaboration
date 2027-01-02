---
id: checkpoint-stall
kind: issue
title: "Each checkpoint save costs one long frame: 33 to 51 ms on the Steam Deck, up to 69 on the PC"
state: open
priority: medium
opened: 2027-01-02
updated: 2027-01-02
cards: []
issues:
  - "[[deck-pacing]]"
  - "[[giant-ticks]]"
docs:
  - data/deck-pacing-2026-12-28.txt
  - data/mouse-window-2026-12-29.txt
---
## Now (2027-01-02)

**Waits:** the user, 2027-01-02: "I wouldn't worry about the checkpoints for now."

Found in recordings of the user's sessions, never looked into, and until today in no work item. What the main thread does in that frame is open.

## Known

- **Steam Deck, 2026-12-28:** each of the five saves of a session ("write CHECKPNT.DAT, 501008 bytes" in the log) cost one frame of 33 to 51 ms.
- **PC, a session of the same day:** long frames near three of four saves, 48 to 69 ms, where frames usually take 5.5 at most. So it is not the Deck's speed.
- **PC, 2026-12-29:** 23.8 ms, 3.9 s before one save, and 23.7 ms, 2.1 s before another. So the long frame may come seconds before the file is written.
- The writing itself runs on a thread of its own (22 to 40 ms on the Deck).
- All of this is from versions before 0.1.0. Whether it is the same today was not measured.

## To do, when it is its turn

1. In a recording of today's version: the frames from 5 s before to 1 s after each "write CHECKPNT.DAT" in the log, on both machines.
2. What the main thread does in the long one: the samples of its calls (`KZ_TICK_WHOLE` of test/ticks-linux, `KZ_TICK_STACKS` on the PC).

## Ruled out

## Evidence

[deck-pacing-2026-12-28.txt](../docs/data/deck-pacing-2026-12-28.txt) [mouse-window-2026-12-29.txt](../docs/data/mouse-window-2026-12-29.txt).

## Timeline

- 2027-01-02: opened in a review of all notes: the lines had stood in two data files only.
