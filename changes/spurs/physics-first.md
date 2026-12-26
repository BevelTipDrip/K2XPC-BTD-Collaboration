---
id: physics-first
title: "KZ_PHYSICS_FIRST=1: Havok's tasks and the ray casts before all other jobs, as the main thread waits for them"
digest: "Raw 1 % low 169 to 172 fps, change from frame to frame 11 % less. Do not let both groups of workers share a list: shorter waits, much worse 0.1 % lows."
chapter: waits
plain: "In the physics step the main thread waits for Havok's jobs and ray casts while other jobs are ahead of them in line. Now they go first."
gain: "1 % low 169 → 172 fps, frame-to-frame change 2.58 → 2.29 ms"
area: spurs
status: active
default: off
origin: ours
upstream: candidate
files:
  - runtime/src/spurs.cpp
  - runtime/src/spurs.h
  - runtime/src/tick.cpp
  - tools/ppurecomp/hooks.txt
symbols:
  - physics_first
  - spurs_first
  - sub_000622C0
settings:
  - KZ_PHYSICS_FIRST
tests:
  - "tests/spurs"
docs:
  - data/tick-2026-12-25.txt
issues:
  - "[[main-thread-waits]]"
depends_on: []
related:
  - "[[decals-first]]"
  - "[[task-slots]]"
  - "[[tick-spread]]"
  - "[[ray-split]]"
checked: 2026-12-25
---
## What it does

A logic tick has two physics steps. The main thread waits for each step's tasks (4FBEB8), and before it for all ray casts to end, as a step throws away the picture of the world that they read (sub_508098 -> 622C0(6)). Both had their
workers among those of the draw lists (`KZ_ASIDE=1` for the rays, all tasksets by upstream's rule), behind four parts of elf08 of a millisecond each. With `KZ_PHYSICS_FIRST=1`:

1. the taskset HavokSpursTaskSet and the list jm_havok belong to the first group of workers, with priorities 1 and 2: before the particles (7) and graphics jobs (8);
2. while the main thread waits for jm_gfx to be empty (622C0(4), at the end of the draw lists), that list goes first (`spurs_first`, as in [[decals-first]]).

It also records the waits in 622C0 (KZ_WAITS, MAIN_WAIT 622C0 with the number of the list): 4 jm_gfx, 5 jm_particles, 6 jm_havok.

## Invariants

- One group for a list: the job manager keeps something for each SPU number, and both groups have the numbers 0 to 5.

## Interactions

- Overrides `KZ_ASIDE` for the rays. The pieces of [[ray-split]] go to both groups as before.
- The first group is nearly full (some 89 %): what goes first there makes others wait. The wait for jm_gfx comes twice as often and is twice as long, in ordinary frames.
- elf04, the rays for the sounds, is in Havok's taskset too: with [[sound-rays]] 30 times a second.
- Hooks sub_622C0: the game code is built anew.

## Evidence

[Data](../../docs/data/tick-2026-12-25.txt). Second level, still, eight runs without and seven with it:

- **Raw 1 % low 168.6 to 172.1 fps, 0.1 % 150.7 to 153.3, frame to frame p99 2.58 to 2.29 ms** (means). Six of the seven were better than the mean without, one much worse (157.7), cause not known.
- The wait for the rays before a step: 0.55 to 1.13 ms (p50), then 0.19.
- Swinging: a little; the wall and the monitor's side of the limiter: nothing; six cores: nothing (one pair).
- What is left of the long frames gathers at the tick itself, the update of all objects: 43 and 49 % of the longest 1 %, 10 and 15 without.

## History and pitfalls

- 2026-12-25: the user: "Yes, you can do that" to the logic tick. The wait had been taken for the main thread's own work, since the engine reads memory in a loop without a system call.
- **Rejected on the way: a list for both groups** (KZ_SHARED_LISTS; each number held by one worker at a time). The task workers are idle 70 % of the time, so it looked right, and every wait got shorter. The 0.1 % low fell to 99 to 125 fps.
- **Not possible: the tick's update of the objects in slices over several frames.** Between ticks the game draws each object between its last two states. One not updated yet when the tick has begun would be drawn at the older one: every
  object would jump back for some frames, 15 times a second.
