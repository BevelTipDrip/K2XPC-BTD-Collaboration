---
id: particle-feeders
title: "KZ_PARTICLE_FEEDERS: several programs hand out the particle update's jobs (unfinished, crashes)"
digest: "Not to be used: the game ends in the first frames, also with a part of the list for each program: they share more, likely where results go."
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

- **Corrected:** wws03 does not share its list. The parameters (288 bytes, 48 into the manager, copied when the job is added) have the list at +30 and its length at +34, and one program goes through all of it, 256 pointers at
  a time. The atomic counter in the same line is the count of what still runs (+30164). At +18 is an address that changes between two from frame to frame, at +14 the allocator of 256 KB blocks (+301A0, with a lock).

## Interactions

- Hooks sub_4DF560: the game code is built anew.

## Evidence

- **What wws03 does in a frame** ([data](../../docs/data/game-arch-2026-12-23.txt)): 10,412 transfers. 3,166 reads and 2,336 stores of whole lines with a reservation (lists of jobs, counters); 800 times a definition of 3.4 KB, of
  which there are only 198 in 40 frames.
- One feeder: 1.64 ms (smoky, 617 jobs) and 1.44 ms (light, 479), the update 2.03 and 1.73.
- **Run 2026-12-23 with 2**: ended when the level began, "SPU 04000002 (wws03): DMA read of unmapped guest address 00000100".

- **Run again with a part of the list for each** (n = 2 and 3, a list of 302): ends in the first frames as before (wws03 reads address 100; wws02 gets a number for an address). Before the parts, wws02 found the particle blocks
  (464 bytes each, one after the other) written over.

## History and pitfalls

- 2026-12-23: the user's idea ("it might be worth seeing if the particle work could be paralellized"); built, run, crashed. Not given up: first to be read is what the program does before it takes from the list and after the list has
  ended, and which of its parameters (the manager's +304 to +332, one set) each job needs for itself. The rest of the time could go down without a second program: the definitions read again and again.
