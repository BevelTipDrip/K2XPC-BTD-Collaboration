---
id: tick-watch
title: "One SPU worker watching for the tick's animation jobs, and these jobs first"
digest: "Rejected, never committed: the tick got 0.1 ms shorter, the lows did not move. Animation first (as decals-first does) gained nothing at all."
chapter: waits
plain: "One worker stays awake while the game's logic runs, for its animation jobs."
gain: "none: 0.1 ms of a tick, nothing in the lows"
area: spurs
status: rejected
default: off
origin: ours
upstream: no
files:
  - runtime/src/spurs.cpp
  - runtime/src/tick.cpp
symbols:
  - cellSpursReadyCountStore
  - worker_main
  - sub_00253FB8
settings: []
tests: []
docs:
  - data/object-update-2026-12-24.txt
issues:
  - "[[main-thread-waits]]"
depends_on: []
related:
  - "[[wake-few]]"
  - "[[plain-jump]]"
  - "[[tick-spread]]"
  - "[[decals-first]]"
checked: 2026-12-24
---
## What it does

Nothing now: it was taken out before a commit. What it did:

An object of the tick that needs an animation starts a job (wws24, workload jm_anim, some 25 a tick) and signals it with cellSpursReadyCountStore, which wakes all sleeping workers of the group: 4.5 us of the main thread, and some 10 us until
the job runs. While a tick was on, one worker of the group watched the bell and did not sleep, and the signal only changed the number. A second part gave jm_anim priority over all others for that time.

## Invariants

If it is ever tried again: the signal changes the number first and then looks for a watcher; a watcher that leaves looks for work once more. So no signal falls in between. Only for lists that all six workers may take ([[wake-few]] hung on one
that is closed to the sixth).

## Interactions

- [[tick-spread]] was on in all runs.

## Evidence

[Data](../../docs/data/object-update-2026-12-24.txt), part A. With the ends of [[plain-jump]], two pairs of 35 s a view: the tick 1.74 and 1.83 to 1.65 and 1.71 ms (smoky), 1.62 and 1.52 to 1.47 and 1.51 (light); long frames 4.1 and 3.2 a
second without, 3.9 and 4.4 with; 1 % low 184 and 186 without, 186 and 183 with. Priority on top (12 s): 1.59 to 1.73 ms, nothing gained. SPURS suite 0 failed.

## History and pitfalls

- 2026-12-24: runs of 12 s had shown 1.72 to 1.39 ms in the light view. The long ones did not bear it out.
- The tick is mostly the game's own work: about 1.3 of 1.6 ms. The rest: 0.15 ms at the end of jobs that have reported but do not count as done yet (sub_006CA020, a tight loop, 7 us each), the wake-ups, the switches.
