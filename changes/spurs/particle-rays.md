---
id: particle-rays
title: "KZ_PARTICLE_RAYS=0: the particles' rays (wws04) hit nothing, without a look: a test of how much the frames wait for them"
digest: "wws04 must still run, with no rays: it raises the counter the engine waits for. Put the number of rays back after it: the job manager may keep the block."
area: spurs
status: active
default: off
origin: ours
upstream: no
files:
  - runtime/src/spurs.cpp
  - runtime/src/audit.h
symbols:
  - RayJob
  - policy_ext
settings:
  - KZ_PARTICLE_RAYS
tests: []
docs:
  - study-medievil-performance.md
issues:
  - "[[spu-work-on-the-gpu]]"
  - "[[gpu-half-busy-uneven-frames]]"
depends_on:
  - "[[wait-audit]]"
related:
  - "[[wake-few]]"
checked: 2026-12-23
---
## What it does

The long frames wait for the ray casts of jm_havok. Before anything is rewritten: what would be gained at most if they cost
nothing? With `KZ_PARTICLE_RAYS=0` each ray's number of hits is set to 0 and the program runs with no rays. Particles fall
through the ground: a test, not a setting to play with. Default (1): as the game does it. With `KZ_WAITS_JOBS=1` each job's
number of rays is recorded (event RAYS, counters RAY_CASTS and RAYS_NONE), at both settings.

## Invariants

- The job itself must run: at its end it raises the counter at +0x0C of its parameters, which the waiting side reads.
- The number of rays is put back after the run: the job manager does not load a block again that the next job names too.
- Parameters that do not look as expected: the job runs as it is, and the log says so (five times at most).

## Interactions

- wait-audit: the readers know the kinds by number; RAYS is 33, after VERTICES.

## Evidence

- **Read in the code** (1.29): entry 04030 copies 112 bytes of parameters (pointer at +0x20 of the job's context) to 11500:
  +0x0C the counter, +0x10 the most rays at once, +0x14 rays, +0x18 how many, +0x1C and +0x20 the same for packets of four.
  A ray: 64 bytes, results' address at +52, number of hits at +60; a packet: 224 bytes, four numbers at +208.
- **Whose rays**: in five recorded runs (about 80,000 frames, a quarter of them with jobs) only wws02 and wws03, the particle
  programs, start this list. wws04 "raises" it because the job manager puts a count back when it finds more work
  (upstream's `docs\SPURS.md`). The engine's own code waits for
  the list in two places; of its calls found that add jobs none names this list (the search does not cover all of them).
- Built 2026-12-23 (branch `feature/ray-upper-limit`). Not run yet; no suite runs wws04.

## History and pitfalls

- Not seen: whether firing a weapon adds rays here (the runs were of a quiet spot). Watch bullets' marks in the first run.
