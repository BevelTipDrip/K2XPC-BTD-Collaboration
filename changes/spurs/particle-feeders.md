---
id: particle-feeders
title: "KZ_PARTICLE_FEEDERS: several programs hand out the particle update's jobs (unfinished, crashes)"
digest: "Not to be used: with 2 the game ends at once (wws03 reads address 100). The list is taken by an atomic counter, but something else expects one program."
area: spurs
status: rejected
default: off
origin: ours
upstream: no
files:
  - runtime/src/particles.cpp
symbols:
  - sub_004DF560
settings:
  - KZ_PARTICLE_FEEDERS
tests: []
docs: []
issues:
  - "[[main-thread-waits]]"
depends_on: []
related:
  - "[[particles-late]]"
checked: 2026-12-23
---
## What it does

Only on branch `feature/particle-feeders`. sub_4E0750 raises the count of what still runs (+30164 of the manager) and adds one job of wws03 (sub_4DF560, called at 4E0B7C). This raises it once more for each further one and adds
the same job n times.

## Invariants

- wws03 takes its part of the list of particle systems by an atomic counter (line 202C6080 in one run), as pointers, up to 256 at a time: 256 and then 88 in the run looked at.

## Interactions

- Hooks sub_4DF560: the game code is built anew.

## Evidence

- **What wws03 does in a frame** ([data](../../docs/data/game-arch-2026-12-23.txt)): 10,412 transfers. 3,166 reads and 2,336 stores of whole lines with a reservation (lists of jobs, counters); 800 times a definition of 3.4 KB, of
  which there are only 198 in 40 frames.
- One feeder: 1.64 ms (smoky, 617 jobs) and 1.44 ms (light, 479), the update 2.03 and 1.73.
- **Run 2026-12-23 with 2**: ended when the level began, "SPU 04000002 (wws03): DMA read of unmapped guest address 00000100".

## History and pitfalls

- 2026-12-23: the user's idea ("it might be worth seeing if the particle work could be paralellized"); built, run, crashed. Not given up: first to be read is what the program does before it takes from the list and after the list has
  ended, and which of its parameters (the manager's +304 to +332, one set) each job needs for itself. The rest of the time could go down without a second program: the definitions read again and again.
