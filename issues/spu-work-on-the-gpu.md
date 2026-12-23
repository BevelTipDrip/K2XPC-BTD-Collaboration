---
id: spu-work-on-the-gpu
kind: issue
title: "Move SPU work whose results only the GPU draws to compute shaders: particles (with their ray casts), skinning"
state: open
priority: high
opened: 2026-12-23
updated: 2026-12-23
cards: []
docs:
  - study-medievil-performance.md
issues:
  - "[[gpu-half-busy-uneven-frames]]"
---
## Now (2026-12-23)

**The user, 2026-12-23:** "For something like ray casts, could it make sense to run those calculations with GPU compute
instead? There may be other things dome on the SPUs that would be much faster on the GPU." And 2026-12-22: "The PS3 [...]
often unloaded work the GPU would normally do onto the cells cores. But on the PC, the penalty for moving that data around
is HUGE."

**Measured** (run occ-off, 2,312 frames with every job): 44.9 worker-ms of SPU work a frame.

| Program | worker-ms a frame | Who uses the result |
|---|---|---|
| wws04 ray casts | 11.7 (26 %) | particle update (below) |
| wws02 particle update | 6.1 (14 %) | particle vertices, ray casts |
| wws23 skinning | 5.9 (13 %) | drawing [not checked: only drawing?] |
| elf04 kd-tree | 5.9 (13 %) | not known |
| wws01 particle vertices | 4.9 (11 %) | drawing |
| wws05 light probes | 2.1 (5 %) | drawing [not checked] |
| elf08, elf07, elf06, elf13 draw lists, visibility | 4.4 (10 %) | the command queue: stays on the CPU |
| wws03 particle manager | 1.7 (4 %) | particle update |

- **Every recorded filling of the ray-cast list came from the particle update (1.17 a frame) or from ray casts themselves
  (2.43); none from the main thread.** Only fillings of an empty list are recorded, so a few others may be missed.
- **Inferred:** most ray casts are particles hitting the world; particles then are 24.4 of 44.9 worker-ms (54 %).
  It would fit the user's observation that the card gets close to 100 % where there is little smoke.

**Read in the code** (1.29), where the main thread waits for the ray casts: it reads no result there.
- 4E07DC (every frame): waits for jm_havok and jm_particles, then swaps the particle system's two buffers.
- 508148 (some frames): waits for jm_havok inside the physics step, before objects are removed from the physics world: the
  rays must not read a world that changes [inferred].

**What a trip to the card costs here** (measured, same run): 0.2 ms from submit to start (p99 1.1), 0.05 to be noticed (p99
0.3). So a result the CPU needs in the same frame costs about 0.3 ms, 1.4 at worst; one that only drawing uses costs none.

**Order to try, none built:**
1. See what the long ray casts are (the run with `-Dev -Stacks wws04`) and confirm who asks for them.
2. Keep the main thread from waiting for them: particle rays against a copy of the world, or a frame late.
3. Particles as one chain on the card (update, collision, vertices): no ray casts, no vertices uploaded. Large: the game's
   particle formats and programs have to be understood and rewritten.
4. Skinning on the card: the smaller first step into compute, and fewer vertices uploaded.

**Not on the card:** rays that decide the game (bullets, sight of the AI): their results must be exact and come back at once.

## Ruled out

## Evidence

## Timeline

- 2026-12-23: opened on the user's idea; shares, askers and the two waits read.
