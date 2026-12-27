---
id: physics-tasks
title: "KZ_PHYSICS_TASKS=6: Havok's collisions on six SPU workers instead of the four the game asks for"
digest: "Rejected: the wait for a physics step 8 % shorter, elf01's time 32 % longer, 0.1 % low 25 to 40 fps worse. Each task needs its own buffer (table 1007288)."
chapter: split
plain: "The physics works on four processors because the console had no more to give. With six, the frames of an explosion got worse, not better."
gain: "none: the wait 1.45 → 1.33 ms, but four to five long frames in an explosion instead of none or one"
area: spurs
status: rejected
default: n/a
origin: ours
upstream: no
files:
  - tools/ppurecomp/hooks.txt
symbols: []
settings:
  - KZ_PHYSICS_TASKS
tests: []
docs:
  - data/native-physics-and-player-build-2026-12-26.txt
issues:
  - "[[explosion-rays]]"
depends_on: []
related:
  - "[[physics-first]]"
  - "[[task-slots]]"
checked: 2026-12-26
---
## What it does

The game sets up Havok's SPU pool in 4E2380, with the number 4 at four places. Havok itself has no fixed number: it copies the list of what each task is given. Hooks raise it at 80B880 (tasks at once), 80B500 (the list) and 80B298 (how
many to start), make the missing buffers for measurements with the game's own functions (4E5570) and tell the stepper (4FBAB0). Only on the branch `feature/physics-tasks` (263db8a, not pushed).

## Invariants

- A task without a buffer of its own crashes at the first step: the program writes to it always.
- Not more than 6: the engine knows no SPU number above 5.

## Interactions

- The physics' tasks share the task workers with the draw lists, the rays and skinning ([[aside-default]], [[task-slots]]): two more of them take those workers' places.

## Evidence

[Data](../../docs/data/native-physics-and-player-build-2026-12-26.txt), H: three runs each at the canisters. The wait 1.45 to 1.33 ms on average, elf01 331 to 436 worker-ms, frames over 6.2 ms 0, 1 and 0 to 4, 5 and 5,
0.1 % low 181, 180 and 187 to 159, 149 and 147 fps.

## History and pitfalls

- 2026-12-26: tried because all tasks end together, which looked as if the work would divide well. It divides, but costs more in all [inferred: two workers share a core, and more tasks ask for the same queue].
