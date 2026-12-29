---
id: kdtree-native
title: "KZ_KDTREE_NATIVE: the rays of sounds, logic and physics (elf04) natively"
digest: "Being written (branch feature/native-kdtree). Reads 645 KB a run, writes 13. A run waits for work and holds its worker meanwhile."
chapter: native
plain: "Sounds, soldiers and falling things ask with rays, too, what is in their way. To be answered on the game's memory, without copies."
gain: "being written, not measured yet"
area: spurs
status: active
default: off
origin: ours
upstream: candidate
files:
  - runtime/src/raycast_job.cpp
symbols: []
settings:
  - KZ_KDTREE_NATIVE
tests: []
docs:
  - spu-rewrite.md
issues:
  - "[[spu-work-on-the-gpu]]"
  - "[[deck-pacing]]"
depends_on:
  - "[[native-functions]]"
related:
  - "[[raycast-native]]"
  - "[[rays-physics]]"
checked: 2026-12-29
---
## What it does

**Being written; nothing native yet but the two inner functions of [[rays-physics]].** elf04 as a whole, with the native rays of [[raycast-native]].

## Invariants

- As in [[raycast-native]].

## Interactions

- [[sound-rays]]: how often the sounds ask. [[physics-native]]: tasks that wait hold their worker.

## Evidence

- Tape kdtree (120 of 24,124 runs, an explosion): 120 of 120 the same again as translated, 856 us, 645 KB read, 13 written; in the game 1,226 us, 191 of it waiting. On the Steam Deck 1.7 ms of work a frame, 3.7 in an explosion. elf04 on tape no longer stops the game (212644a).

## History and pitfalls

- 2026-12-29: begun by a sub-agent.
