---
id: visibility-native
title: "KZ_VISIBILITY_NATIVE: the visibility program (elf13) natively as a whole"
digest: "Being written (branch feature/native-visibility). Must carry along visible-native, views-shared, quality-keep and hzb. Same objects in the same order."
chapter: native
plain: "In every frame it is worked out anew which things of the level can be seen. To be done on the game's memory, without copies."
gain: "being written, not measured yet"
area: spurs
status: active
default: off
origin: ours
upstream: candidate
files:
  - runtime/src/visible.cpp
symbols: []
settings:
  - KZ_VISIBILITY_NATIVE
tests: []
docs:
  - spu-rewrite.md
issues:
  - "[[spu-work-on-the-gpu]]"
  - "[[deck-pacing]]"
depends_on:
  - "[[visible-native]]"
related:
  - "[[views-shared]]"
  - "[[quality-keep]]"
  - "[[hzb]]"
checked: 2026-12-29
---
## What it does

**Being written.** elf13 as a whole; so far only its inner functions are native ([[visible-native]]).

## Invariants

- The same objects in the same order, the same quality steps, the same marks as today with the same switches.

## Interactions

- [[views-shared]] splits a run among workers, [[quality-keep]] remembers steps, [[hzb]] leaves out hidden objects: all three hook into this program.

## Evidence

- Why: on the Steam Deck 4.4 ms a frame in 7 runs, 1.3 more on helpers, in every frame. Tape `tasks`: 640 us as translated, 171 with KZ_VISIBLE, 272 the first time; 944 KB read, 94 written.

## History and pitfalls

- 2026-12-29: begun by a sub-agent.
