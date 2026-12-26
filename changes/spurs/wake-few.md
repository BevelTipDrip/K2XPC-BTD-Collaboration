---
id: wake-few
title: "KZ_WAKE_FEW: a job added to a list wakes one SPU worker, none while one is looking for work; one worker per group watches before it sleeps"
digest: "Rejected, code taken out: 103 threads woken a frame, not 453, and the frames no evener. Workers sleep because the geometry task runs long, not the reverse."
chapter: waits
plain: "Wake one worker for a job instead of all of them."
gain: "none: 103 threads woken a frame instead of 453, and the frames no evener. The workers slept because the frame was long, not the other way round"
area: spurs
status: rejected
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
  - open_to_all
  - wake_lost
  - run_taskset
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
- `open_to_all`: a list with priority 0 for any worker of its group wakes all, as before.
- The net: naps of 2 to 64 ms instead of endless sleep (only with the switch); `wake_lost` logs work whose bell rang more
  than 500 us before a napping worker found it. Any such line in a game log is a bug to look into.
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
  0 failed.
- **2026-12-23, the user: "the second run hung at a black screen".** Stacks (`hang.ps1`): all 13 SPURS workers asleep, the
  main thread in the sound library (usleep 100 ms, return address 9C1624), the queue waiting at 0560DC. Cause as in the
  digest; reproduced by the new test `closed`: 827 of 3,000 jobs missed, 0 after the fix. Suite with the fix, one at a time:
  6 runs on, 0 failed, 0 missed. 
- **A/B by the user, 2026-12-23** ([data](../../docs/data/ab-2026-12-23-wake-few.txt)): it does what it says (threads woken 453
  to 103 a frame, sleeps 314 to 88; elf08's long runs wake 5 at p99, 262 before) and **the frames are not better**: p99 9.83
  off, 10.30 on; p99.9 11.27 / 12.15 ms; change p99 4.22 / 4.25; at 1,500-1,700 draws p90 8.25 / 8.45. p99 of 1,500 frames
  moves by 1.3 (off) and 2.5 ms (on) within a run. elf08 is not shorter: p90 2.61 / 2.73, p99 3.07 / 3.08 ms. Never froze.
- The net caught at least 8 lost wake-ups in 160 s, all of workload 11 (Havok's tasks): one more gap, not found yet.

## History and pitfalls

- 2026-12-22: first idea, one wake for each job counted, dropped: the ready count is always 8, whatever is added.
- 2026-12-23: 19 clean runs of the suite had not shown the hang: no test had a list closed to a worker. Upstream's claim gap
  (`run_taskset`) can delay a task until the one before it ends; closed here only with the switch on.
- 2026-12-23: **the reason given for it (each thread woken costs elf08 2.75 us, 0.8 ms in long runs) does not hold**: the fit
  took for a cause what goes along with it: a long run of elf08 leaves the workers idle, and idle workers are woken. Not
  to be retried for this purpose. Stays off.
- 2026-12-23: rejected and taken out on branch `work` (two commits reverted). Its two tests went too. Worth keeping in mind: one worker woken is not enough for a list
  that is closed to it (LibMP3 and SPU 5), and upstream has a gap where a task waits for the one before it to end (the commit message has it).
