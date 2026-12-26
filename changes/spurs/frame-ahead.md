---
id: frame-ahead
title: "KZ_FRAME_AHEAD: the main thread begins its next frame while the draw lists of this one are written (rejected)"
digest: "Rejected: no shorter frames even without any protection of the shared data. The SPU workers are full for most of a frame; cut SPU work first, then retry."
chapter: waits
plain: "Begin the next frame while the draw lists of this one are still being written."
gain: "none: it crashed, and the frames were no shorter, as all workers were busy anyway"
area: spurs
status: rejected
default: off
origin: ours
upstream: no
files:
  - runtime/src/ahead.cpp
symbols:
  - sub_00050580
  - sub_0051BC00
settings:
  - KZ_FRAME_AHEAD
tests: []
docs: []
issues:
  - "[[cpu-one-frame-ahead]]"
depends_on: []
related:
  - "[[lights-early]]"
  - "[[ray-split]]"
checked: 2026-12-23
---
## What it does

Only on branch `feature/frame-ahead`, not in `work`. The main thread leaves sub_50580 at once (it waits there for the 17 counters of sub_62720 and for job queue 4, sub_622C0) and
does both waits at the start of sub_51BC00, which starts the next frame's draw-list tasks.

## Invariants

- It was the first of two steps: the most that can be won, without a copy of the shared data. The copy was **not built**, because there was nothing to win.

## Interactions

- lights-early was on in all runs. K2XPC's own frame limit was off.

## Evidence

**Run 2026-12-23** by `tools/k2xauto.py`, [data](../../docs/data/ahead-2026-12-23.txt), smoky view, the same seconds after loading:
- Only the counters' wait moved: no crash, middle frame as before (6.0 to 6.3 ms), p99 9.0 against 7.6, frame to frame p99 about 5 against 2. In the measured stretch 1 % low 106 fps against 127;
  light view 163 against 199.
- Both waits moved: the game ended after 166 frames (elf08, a transfer from address AE2) and, with bad transfers skipped, after 1,720 (elf08, a jump to nowhere). In the ten
  seconds before: middle frame as before (5.2 to 6.5 ms), p99 9 to 13 ms.
- **Why:** workers with a job, of 12, by half milliseconds of a smoky frame: 3.9 **8.8 8.9 8.5 10.6 11.5 11.2 10.7 10.1** 6.3 3.5 2.3 1.6 1.0, on 8 cores (16 threads). A frame begun earlier finds them taken.

## History and pitfalls

- 2026-12-23: built, run, rejected. My estimate before it ("at best 4.0 ms instead of 6.2") looked only at the main thread, the draw-list chain and the card. It left out the
  second chain (particle update 0.5 to 2.5 ms, ray casts 1.6 to 5.0) and the sum of all SPU work, 49 worker-ms a frame.
- A new hook needs hooks.txt, exe_exports.txt **and** k2xpc_game.def, then CMake configured again (the export list is read only then), then the game code rebuilt.
- `KZ_MAIN_STACKS` cuts its file name at a space.
- 2026-12-23, 23:32, again, on [[frames-ahead]] and [[particle-feeders]] (branch `feature/frame-ahead-copy`): ends after 163 frames as before, **and now it is known by what**: elf08 reads a description of 48 bytes (first word 00F4EB78) whose last word
  (+2C) the main thread uses for a frame number; elf08 takes it for an address and asks for 3,120 bytes at AF3 (AE2 and AE6 in other runs). So what has to be kept apart are such words of every frame, not only what is freed.
- Try again when there is much less SPU work: the data shared is small (132 KB of 2.3 MB changes, issue).
