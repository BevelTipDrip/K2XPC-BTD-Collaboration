---
id: wake-few
title: "KZ_WAKE_FEW: a job added to a list wakes one SPU worker, none while one is looking for work; one worker per group watches before it sleeps"
digest: "looking must drop before a worker asks whether there is more, and before it sleeps; the bell must ring before looking is read. Else a job can wait unseen."
area: spurs
status: active
default: off
origin: ours
upstream: candidate
files:
  - runtime/src/spurs.cpp
  - runtime/src/spurs.h
symbols:
  - work_added
  - worker_main
  - spurs_line_stored
  - kick
settings:
  - KZ_WAKE_FEW
  - KZ_WAKE_WATCH
tests:
  - tests/spurs
docs: []
issues:
  - "[[gpu-half-busy-uneven-frames]]"
depends_on: []
related:
  - "[[wait-audit]]"
checked: 2026-12-22
---
## What it does

The engine's lists set their ready count to 8 for each job added to an empty list ("up to eight SPUs"), and each time all
sleeping workers of the group were woken by the thread that adds the job. `work_added` wakes one instead, which passes
it on if there is more (`worker_main`), and none while a worker of the group is awake and looking. The last worker of a
group to run dry watches the bell for `KZ_WAKE_WATCH` us (50; 0: never) before it sleeps.

## Invariants

- The adder stores the ready count, rings (`epoch`), then reads `looking`. A worker raises `looking` before it reads
  `epoch`, and lowers it, under the lock, before it asks whether there is more, or before `WaitOnAddress`, which compares
  `epoch`. So a job is seen by the looking worker, or the bell is.
- `seen`: more than two rings that no looking worker has read wake another (Windows may have stopped it).
- One watcher in each group (`watched`), not all.
- Off, `work_added` is `kick` with all SPUs, as before; signals, tasks and shutdown always use `kick`.

## Interactions

- wait-audit: a ring that wakes nobody is a KICK with 0 of its sleepers.
- Upstream (docs/SPURS.md, STATUS.md): all workers spinning longer was slower (KZ_SPINS), as was placing threads.

## Evidence

- Why (run of 2026-12-22 23:45, 3,072 runs of elf08): 16 threads woken in middle runs, 390 in long ones, same draws; 2.75 us
  each on its thread. Its signals come 3 us apart (p50), 97 % within 50 us; 75 % of sleeps end within 20 us. The main
  thread wakes some 75 threads a frame too.
- SPURS suite (2026-12-22, the user's go): 0 failed off, on, on with KZ_WAKE_WATCH=0; 16 more runs on, four at a time,
  0 failed. Not run in the game yet.

## History and pitfalls

- 2026-12-22: first idea, one wake for each job counted, dropped: the ready count is always 8, whatever is added.
