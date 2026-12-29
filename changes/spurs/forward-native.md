---
id: forward-native
title: "KZ_FORWARD_NATIVE: the draw list of transparent things (elf07) as a whole in C++"
digest: "Shares lists.cpp with geometry and shadows: a change there touches all three; play all three tapes. The list ends at the first 0 and is not sorted."
chapter: native
plain: "The list of transparent things to draw, made on the game's memory instead of copies."
gain: "447 → 67 us a run (on tape)"
area: spurs
status: active
default: off
origin: ours
upstream: candidate
files:
  - runtime/src/forward.cpp
  - runtime/src/lists.cpp
  - runtime/src/lists.h
symbols: []
settings:
  - KZ_FORWARD_NATIVE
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

elf07's list is already in order. Kind 0: each object by its mesh's program 12 into what is being drawn to. Kind 1: two smaller pictures (640x360 by program 13, 320x180 by program 14), some once more by program 15 into a third. Fog colour by the
kind of blending. Formats: the head of `forward.cpp`. What elf08, elf07 and elf06 share (blocks, gates, state, programs, constants, streams, light, one object) is in `lists.cpp`.

## Invariants

- The same bits as the program. A divisor of 0 gives a very large number, not infinity, as on the SPU.

## Interactions

- [[geometry-native]], [[shadows-native]]: the same `lists.cpp`. [[particles-before]]: reads what is kept. [[probes-native]] with 2: its light without jobs.
- Given back: a kind of list other than 0 or 1, more than 32,768 entries, runs whose transfers are recorded.

## Evidence

- Tape `tasks`: 40 of 40; 447 to 67 us, first run 557 to 100. 560 changed runs: none different.
- In the game since 2026-12-28 (feature/native-jobs): on the PC in three runs of the second and first level and an explosion (sf-1 to sf-3), on the Steam Deck in 25 s a view and in the user's 27 minutes; no error, pictures as before. (Corrected 2026-12-29: that run had no explosion, the route was played wrongly; with one, all ten together: ex-10, no error.)

## History and pitfalls

- 2026-12-28: written by a sub-agent (45 minutes for this and [[shadows-native]]). Changed runs found five mistakes that 40 right tapes had hidden, one of them in elf08's code as well (parameter 0 was read 4 GB too far on).
