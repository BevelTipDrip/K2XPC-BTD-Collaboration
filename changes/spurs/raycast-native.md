---
id: raycast-native
title: "KZ_RAYCAST_NATIVE: the ray casts (wws04) as whole jobs in C++"
digest: "All answers first, then the job manager. Of two hits equally near the first counts. rays.share() runs before native::job, or KZ_RAY_SPLIT is passed by."
chapter: native
plain: "Every spark asks with a ray what it would hit. The whole job is done on the game's memory, without copies."
gain: "82 → 18 us a job; on the Steam Deck an explosion at 60 fps: 50 missed refreshes → 2"
area: spurs
status: active
default: off
origin: ours
upstream: candidate
files:
  - runtime/src/raycast_job.cpp
  - runtime/src/raycast_job.h
  - runtime/src/spurs.cpp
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

A whole job of wws04, natively (branch feature/native-raycast, 9b2d92a, not pushed): queries, tree and shapes are read where they lie. All answers are worked out first; then the job manager is asked (+34), the answers are written, it is asked again (+44), and the counter goes up. Eight neighbouring rays go through the trees together,
each in its own order (a sixth less time than one by one). Shapes: triangle meshes under their byte code, sphere, cylinder, triangle, box, capsule, both convex solids, lists, moved and turned shapes, both collision filters. Pieces of [[ray-split]] and [[ray-memory]] are cast so, too.

Given back before anything is written or asked: packets of four rays, rays that want several answers or have hits already, coordinates from 2^20 on, shape kind 12 and from 16 on, a byte code tree over anything but a mesh or a list, a composite shape inside a mesh, very deep nesting. None was on tape or in the game. The log names the first four.

## Invariants

- Rounding toward zero, the program's order of operations, each ray's own order of things. Nothing written or asked before all rays are done. The parameters are copied before the first call to the job manager.
- Thing +11 set: not to be hit. Ray +30 set: the first hit stays, distance 0.

## Interactions

- [[rays-native]], [[mesh-triangle]]: still help the jobs given back: leave them on.
- `KZ_RAY_SPLIT`, `KZ_RAY_MEMORY`: `rays.share()` runs before `native::job` with this switch, else a whole job would pass them by.
- Bytes that the program never sets (answer +1C, +40, +48, +4C, sometimes +18 and +20 to +3F) are 0 now; the native update reads only the normal and +10.

## Evidence

- Tapes, tolerance 0: level2 115 of 115 comparable jobs, tasks 37 of 37, as the translated program. 281 us as translated, 82 with the two inner functions, **18.4** now (first run 317, 101, 33); 190 to 17 KB read.
- Changed jobs against the translated program: 136,696 real jobs with changed rays, 876,000 rays, 0 wrong. Made-up worlds 120,000, 0 wrong. Kinds of shapes mixed, 1 to 6 worlds in 10,000 differ in the last bits: rubbish in an unused lane sends the program's whole vector to its less exact estimate. Test tools: `tools/spu/rays`.
- In the game (2026-12-29, rx-on against rx-off, the canisters' explosion, with all ten native programs): some 850 rays a frame, no error, nothing given back, pictures alike. On this PC the lows of the explosion do not move (1 % 176 against 179): the main thread does not wait for the rays there. 
- **On the Steam Deck, the same explosion, two runs each (2026-12-29): 54 and 50 missed refreshes without, 2 and 2 with; 1 % low 29 against 57 fps; ray casts 18.2 to 5.7 ms a frame** ([data](../../docs/data/deck-pacing-2026-12-28.txt), "AN EXPLOSION ON THE DECK BY SCRIPT").

## History and pitfalls

- 2026-12-29: written by a sub-agent. A ray that starts on a triangle's plane gave a distance of -0 (found by changed jobs). Without branches 10 to 15 % slower. Time jobs in turns: the same job 200 times over looks 40 % faster.
