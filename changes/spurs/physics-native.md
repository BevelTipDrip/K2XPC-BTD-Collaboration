---
id: physics-native
title: "KZ_COLLIDE_WHOLE, KZ_INTEGRATE_NATIVE: the common part of the physics (elf01, elf00) natively"
digest: "Pairs of bodies, a thing against a mesh or parts, two meshes, two convex shapes; elf00 solver. Queue, locks, waits, new contacts stay translated. Exact."
chapter: native
plain: "What falls, flies and collides is worked out by two programs that the main thread waits for. Their common part is done in C++ now; in an explosion the wait is shorter."
gain: "Steam Deck, an explosion: collisions 3.0 → 1.6 ms a frame; with all rays native, too, no missed refresh"
area: spurs
status: active
default: off
origin: ours
upstream: candidate
files:
  - runtime/src/collide_whole.cpp
  - runtime/src/collide_convex.cpp
  - runtime/src/integrate_native.cpp
  - runtime/src/havok.h
  - runtime/src/tape_profile.cpp
symbols: []
settings:
  - KZ_COLLIDE_WHOLE
  - KZ_INTEGRATE_NATIVE
tests: []
docs:
  - spu-rewrite.md
issues:
  - "[[spu-work-on-the-gpu]]"
  - "[[deck-pacing]]"
depends_on:
  - "[[collide-native]]"
  - "[[mesh-triangle]]"
related:
  - "[[job-tapes]]"
  - "[[kdtree-native]]"
checked: 2026-12-29
---
## What it does

Branch feature/native-physics (05383c8 and a Linux correction, not pushed). `KZ_COLLIDE_WHOLE=1` (with `KZ_COLLIDE=1,KZ_TRIANGLES=1`): in elf01 the job over pairs of bodies, a thing against a mesh or against parts, two meshes, two convex shapes. `KZ_INTEGRATE_NATIVE=1`: in elf00 the solver's rows, and writing its results out.

Left to the program: elf01: shapes inside each other, the moment of touching, a triangle against an edge, numbers of new contacts, refreshing old ones, boxes of shapes, locks, the queue. elf00: row kinds 6, 9, 10, 17, 18, 23, 24 (on no tape; the handover was tried by force), row lists in pieces, building the rows, moving the bodies.

## Invariants

- One run is the whole task: a job from Havok's queue, done, the next; it sleeps on a semaphore's line and keeps its worker. A task without a buffer of its own crashes ([[physics-tasks]]).
- Physics feeds itself: exact to the bit, or shown to do no harm. Nothing from any Havok SDK: only what the translated program shows.
- `rsqrt` in `spu_ops.h` takes another path for all four numbers if one is out of range: unused lanes can change the last bit.

## Interactions

- Bodies and shapes are still copied: translated functions inside need them in the local store (elf01 345 to 259 KB in a run).
- [[physics-first]], [[physics-awake]]: the order and the waiting of these tasks.

## Evidence

- Tapes, exact to the bit, us least: elf01 255 to 131 (explosion), 182 to 95 (calm), 235 to 121 (ragdolls); elf00 96 to 75, 57 to 46, 82 to 63. 358 of 360 runs of elf01 right: the rest are Havok's own stopwatch notes, which differ in the translated program, too (one new: our functions write no notes). elf00 360 of 360.
- Changed runs (bodies moved, turned, speeds, flags, random numbers): elf01 some 2,900 the same, elf00 1,417, none different but the stopwatch. Tool: `tools/spu/tapes-mutants-physics.patch`.
- In the game, PC (ph-on): the canisters' explosion, no error, pictures as before, no gain in the lows seen.
- Steam Deck, one run each, all rays native in both (kp-off, kp-on; [data](../../docs/data/deck-pacing-2026-12-28.txt)): in the explosion collide 2.99 to 1.64 ms a frame, the main thread's wait for physics 1.7 to 1.3; missed refreshes 2 to 0, 0.1 % low 31 to 55 fps; in four runs with everything native 1 in all. Else collide 1.58 to 0.92.

## History and pitfalls

- 2026-12-29: written by a sub-agent. Before this the run times of elf00, elf01 and elf04 were taken for work: they hold the tasks' waiting for each other.
- Next by size: elf00's making of contact rows, some 0.1 ms a slow Deck frame [likely].
