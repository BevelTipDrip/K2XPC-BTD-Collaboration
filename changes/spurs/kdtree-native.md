---
id: kdtree-native
title: "KZ_KDTREE_NATIVE: the rays of sounds, logic and physics, and the tree over the world (elf04), natively"
digest: "Two functions inside the translated task: 04A58 (a job of rays, wws04's 049A0) and 041B0 (the tree). The queue, its lock and the waits stay translated."
chapter: native
plain: "Sounds, soldiers and falling things ask with rays, too, what is in their way. Answered on the game's memory, without copies; the search tree over the world is built so, too."
gain: "199 → 47 us a run (on tape); PC, just after an explosion: 1 % low 219 → 256 fps (one run each)"
area: spurs
status: active
default: on
confirm: "listen: shots and explosions behind walls are muffled and clear up around the corner"
origin: ours
upstream: candidate
files:
  - runtime/src/kdtree.cpp
  - runtime/src/raycast_job.cpp
  - runtime/src/raycast_job.h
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
  - "[[raycast-native]]"
related:
  - "[[rays-physics]]"
  - "[[sound-rays]]"
checked: 2026-12-29
---
## What it does

In the releases since 0.1.0. elf04 has two kinds of jobs on tape: 109 of rays and 9 that build the tree. The ray job is wws04's with other addresses: cast by [[raycast-native]], which can now give several answers a ray. The tree over some 890 things is built natively.
Who asks (3,920 rays; names inferred from their shape): sounds 2,382 (long, between ear and sources), ground checks 684, short ones of 0.7 m 820, up to four answers 34 (bullets?).

Given back before anything is written: packets of four, more than 16 answers wanted, rays with hits already, coordinates from 2^20 on, unknown shapes, trees of fewer than 2 or more than 65,536 things. Job kinds 34 to 36 (a tree built by several) and 38 were never on tape and are not touched.

## Invariants

- Of several answers a new one replaces the farthest (the first of equals); the ray then looks as far as that old one was. An any-hit ray stores distance 0 and ends there if it wants one answer.
- The tree: the order of the boxes and the rounding toward zero decide the planes. Parts under 8 boxes are cut at the mean, larger ones at 7 planes; of more than 10 / 100 / 1,000 / 10,000 boxes only every 2nd / 3rd / 4th / 5th counts. What comes from a part of at most 256 boxes never reaches the two arrays.

## Interactions

- [[rays-physics]], [[mesh-triangle]]: still help what is given back: leave them on. KZ_NATIVE_CHECK does not compare these two functions. Bytes the program never sets are 0, as in [[raycast-native]].

## Evidence

- Tape kdtree, 120 runs: 540 us as translated, 199 with today's inner functions, **47** now (first run 616, 246, 82). A ray job copied 698 KB in; now 54 KB are read where they lie. Right to the bit in 100 runs, the other 20 with one last bit in a hit's normal, as with today's inner functions: the program's own last bit depends on rubbish in an unused lane.
- Against the translated program: 1.2 million made-up worlds (9.5 million rays) 0 wrong; 122,653 real jobs with changed rays 0 wrong, 373 with a last bit in the normal; 200,000 made-up trees (86 million boxes) every byte the same. wws04 still right on its tapes. Test tools: `tools/spu/kdtree`.
- In the game (2026-12-29, PC, the canisters' explosion, all native programs, one run each): no error, nothing given back, pictures as before; the sound was off: **how sounds are muffled by walls has to be heard once** (not done, though it is on in the public releases since 0.1.0); 1 % / 0.1 % low of the seconds after the explosion 219 / 205 without, 256 / 230 with (kt-on against rx-on). 
- On the Steam Deck (2026-12-29, one run each): in the explosion 3.85 to 1.14 ms of work a frame, else 2.22 to under 1; missed refreshes in it 3 to 1, too few to tell ([data](../../docs/data/deck-pacing-2026-12-28.txt), "THE COLLISION TREE NATIVE, TOO").

## History and pitfalls

- 2026-12-29: written by a sub-agent. `runtime/src/share.h` hides the system's header of that name if the folder is given with `-I`: use `-iquote`. A tape can hold two versions of the tree.
- Not on the tape: each start of the task copies 93 KB of program and clears 137 KB of local store (2 to 7 us in a stand-in test).
