---
id: replay-crash
kind: issue
title: "One F9 recording crashes the replay after its first pictures"
state: open
priority: low
opened: 2027-01-02
updated: 2027-01-02
cards:
  - "[[f9-recorder]]"
issues:
  - "[[drawing-thread]]"
docs:
  - data/long-ticks-2026-12-31.txt
---
## Now (2027-01-02)

Noted on 2026-12-31 and not looked into. The game itself ran on; only `rsxreplay` stops.

## Known

- The recording is `bug_20261231_052215` in `<workspace>/captures/bugs` (this PC only, it holds game data): the battle on the beach, the second of two directions. It crashes without any measuring switched on, too.
- The recording of the first direction, six seconds before (`bug_20261231_052209`), plays.

## To do, when it is its turn

1. Whether the replay of today's version still crashes. Then where (`hang-crash-capture`, the crash part).
2. If a memory page is missing in the recording, the fault is the recorder's: players send such recordings.

## Ruled out

## Evidence

[long-ticks-2026-12-31.txt](../docs/data/long-ticks-2026-12-31.txt).

## Timeline

- 2027-01-02: opened in a review of all notes: the line had stood in a data file only.
