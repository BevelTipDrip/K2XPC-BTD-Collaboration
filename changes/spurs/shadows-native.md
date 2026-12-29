---
id: shadows-native
title: "KZ_SHADOWS_NATIVE: the draw lists of the shadow maps (elf06) as a whole in C++"
digest: "elf06 never turns a vertex attribute off, and looks at the streams again when only the indices differ. The sun's steps are written last to first."
chapter: native
plain: "The lists of what casts shadows, made on the game's memory instead of copies."
gain: "162 → 24 us a run (on tape)"
area: spurs
status: active
default: off
origin: ours
upstream: candidate
files:
  - runtime/src/shadows.cpp
  - runtime/src/lists.cpp
  - runtime/src/lists.h
symbols: []
settings:
  - KZ_SHADOWS_NATIVE
tests: []
docs:
  - spu-rewrite.md
issues:
  - "[[spu-work-on-the-gpu]]"
depends_on:
  - "[[native-functions]]"
related:
  - "[[job-tapes]]"
checked: 2026-12-28
---
## What it does

The shadow maps' lists: {description, a lamp's parameters or 0, the sun's, counter}. Leaves out what looks too small from the camera, lies beside the planes, or looks too small from the lamp (for the sun: too small for that step). The sun's
steps are written last to first; for each the program waits until its two words (+580 + 4k, +570 + 4k) are filled in. Formats: the head of `shadows.cpp`.

## Invariants

- As in the digest; and 5A50 in elf06 is the loop that draws one view, not a level-of-detail step (that is elf13's).

## Interactions

- [[shadow-parts]]: later parts do not clear and have higher marks; done natively. [[geometry-native]], [[forward-native]]: the same `lists.cpp`.
- Given back: more than 4 steps or 12 planes, runs whose transfers are recorded.

## Evidence

- Tape `tasks`: 40 of 40; 162 to 24 us, first run 206 to 31. 1,600 changed runs: none different.
- In the game since 2026-12-28 (feature/native-jobs): on the PC in three runs of the second and first level and an explosion (sf-1 to sf-3), on the Steam Deck in 25 s a view and in the user's 27 minutes; no error, pictures as before. (Corrected 2026-12-29: that run had no explosion, the route was played wrongly; with one, all ten together: ex-10, no error.)

## History and pitfalls

- 2026-12-28: written by a sub-agent from the translated program.
