---
id: presenter-holds-back
kind: issue
title: "After a hitch or a switch the presenting thread holds pictures back for some seconds"
state: open
priority: medium
opened: 2027-01-02
updated: 2027-01-02
cards:
  - "[[present-thread]]"
  - "[[custom-cap]]"
  - "[[present-mode]]"
issues:
  - "[[input-latency]]"
  - "[[even-pace]]"
docs:
  - data/line-at-fixed-rates-2026-12-30.txt
  - data/fixed-refresh-60-2026-12-30.txt
  - data/present-mode-2027-01-01.txt
---
## Now (2027-01-02)

Measured and understood, not changed, and until today in no work item. It costs delay, not evenness, and the user puts even frames first: so it waits for its turn.

## Known

- **At a fixed rate:** when a picture comes late by more than 0.6 of a step, its beat moves by a whole step (`beat_for`) and comes back by 0.03 ms a frame at most (`beat_steer`), some 2 ms a second. At 60 the pictures then wait up to
  20 ms, for seven to ten seconds.
- **After any switch in the menu** (present mode, frame rate): at 120 from the flip to the call 13 to 19 ms, down to 4 within 4 to 5 s, whatever was changed.
- **In a model, not built:** 2 % of a step a frame instead gives 1.0 s at 60 and 0.5 s at 120; the steps from picture to picture are 16.33 to 16.67 ms meanwhile.
- **The doubt against it:** at 60 that is about 61 pictures a second for a second or two, just where a monitor with a variable refresh changes over, so it may flicker.
- The user, 2026-12-30, on the delay after loading: "The input delay when loading in is fine. Frametime stability is more important, we can deal with input latency for a moment after loading." ([[first-release]])

## To do, when it is its turn

1. Ask the user first, as they have decided against a quicker way back after loading.
2. If it is wanted: the quicker way back behind a switch, and the flicker looked at on the G-Sync monitor at 60 before anything else.

## Ruled out

## Evidence

[line-at-fixed-rates-2026-12-30.txt](../docs/data/line-at-fixed-rates-2026-12-30.txt) [fixed-refresh-60-2026-12-30.txt](../docs/data/fixed-refresh-60-2026-12-30.txt) [present-mode-2027-01-01.txt](../docs/data/present-mode-2027-01-01.txt).

## Timeline

- 2027-01-02: opened in a review of all notes.
