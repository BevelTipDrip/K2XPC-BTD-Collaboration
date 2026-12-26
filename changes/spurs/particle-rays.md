---
id: particle-rays
title: "KZ_PARTICLE_RAYS=0: the particles' rays (wws04) hit nothing, without a look: a test of how much the frames wait for them"
digest: "KZ_PARTICLE_RAYS=0 is a test only: particles fall through the ground. Back in since 2026-12-23, by ray-split's way; it runs without a crash."
chapter: measure
plain: "A test: all rays of the particles hit nothing, at no cost. Shows what the best possible fix could gain, before one is built."
gain: "frame 6.3 → 5.4 ms in a heavy view: worth building ray-memory"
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
- Built 2026-12-23 (branch `feature/ray-upper-limit`). No suite runs wws04.
- **Run by the user 2026-12-23 01:19 with =0: crash** a second into the level, 0.25 s after the first rays were answered:
  `SPU 04000000 (wws02): DMA read of unmapped guest address 00000000`, size F0. Not known why: the particle update expects
  something from a ray job that this does not give it. Not followed up: the rays per job, recorded in the run before it at
  the default ([data](../../docs/data/rays-2026-12-23.txt)), answered the question better.

## History and pitfalls

- 2026-12-23: rejected and taken out on branch `feature/ray-split`; what it showed led to [[ray-split]] and `KZ_ASIDE=1`.

- Not seen: whether firing a weapon adds rays here (the runs were of a quiet spot). Watch bullets' marks in the first run.
- 2026-12-23, later: it put the numbers of rays back after the job, the mistake that crashed [[ray-split]] twice: the next job on that
  worker, of whatever program, got them in its parameters. Likely the cause of its crash too [inferred; that crash was on another
  worker, so through memory written wrongly]. "The particle update expects something from a ray job" is withdrawn.
- 2026-12-23, evening: built again by ray-split's way (all but the first ray of a job answered with no hit, the number put back at the first call). **Runs through, no crash**, so the old one was its own mistake.
  It showed what the rays cost: light view 1 % / 0.1 % low 165 / 145 to 209 / 190 fps, frame to frame p99 1.92 to 0.67 ms; smoky p50 6.44 to 5.44 ms. That led to [[ray-memory]].
