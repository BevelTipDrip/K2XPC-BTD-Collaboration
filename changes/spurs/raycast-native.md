---
id: raycast-native
title: "KZ_RAYCAST_NATIVE: the ray casts (wws04) as whole jobs in C++"
digest: "Being written (branch feature/native-raycast). The walk and the shape code are native already; the job around them, its cache and its transfers are not."
chapter: native
plain: "Every spark asks with a ray what it would hit. The whole job is done on the game's memory, without copies."
gain: "being written, not measured yet"
area: spurs
status: active
default: off
origin: ours
upstream: candidate
files:
  - runtime/src/raycast_job.cpp
  - runtime/src/raycast_job.h
symbols: []
settings:
  - KZ_RAYCAST_NATIVE
tests: []
docs:
  - spu-rewrite.md
issues:
  - "[[spu-work-on-the-gpu]]"
  - "[[deck-pacing]]"
depends_on:
  - "[[native-functions]]"
related:
  - "[[job-tapes]]"
  - "[[rays-native]]"
checked: 2026-12-29
---
## What it does

A whole job of wws04, natively: queries, tree and shapes are read where they lie. **Being written; not in the game yet.** Details follow with the result.

## Invariants

- As in [[rays-native]]: the same answers as the translated program.

## Interactions

- [[rays-native]], [[mesh-triangle]]: its two inner functions. [[particle-rays]], [[ray-split]], [[ray-memory]]: who asks, and how the jobs are cut.

## Evidence

- Why: on the Steam Deck in the slow frames of an explosion 10.5 ms of work a frame instead of 2.4, 30 jobs instead of 9 ([data](../../docs/data/deck-pacing-2026-12-28.txt), "THE USER'S SESSION WITH THE TIED CALL").

## History and pitfalls

- 2026-12-29: begun by a sub-agent.
