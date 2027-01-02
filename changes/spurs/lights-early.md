---
id: lights-early
title: "KZ_LIGHTS_EARLY: the lights task and the shadow map tasks run beside the geometry task, not after it"
digest: "Only for its own run of elf11, and not if elf08 has started the lights already: a second elf09 in a frame crashes elf06 or freezes the game."
chapter: waits
plain: "The engine began the lists for lights and shadows only when the geometry list was done, though they need nothing from it. Now they run beside it."
gain: "frame 6.8 → 6.2 ms"
area: spurs
status: active
default: on
confirm: "look: lights that come and go"
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/152)
files:
  - runtime/src/spurs.cpp
  - runtime/src/spurs.h
  - runtime/src/audit.h
symbols:
  - lights_start
  - lights_frame
  - lights_done
  - lights_same
  - lights_off
  - Lights
  - run_taskset
settings:
  - KZ_LIGHTS_EARLY
tests: []
docs: []
issues:
  - "[[gpu-half-busy-uneven-frames]]"
depends_on: []
related:
  - "[[task-footprint]]"
  - "[[ray-split]]"
checked: 2026-12-23
---
## What it does

The chain a frame waits for: elf13 (visible surfaces) -> elf11 (scheduler) -> elf08 (geometry draw lists, 2.4 ms at the smoky spot; two elf07 beside it) -> elf09
(lights) -> elf13 (shadow maps' visible surfaces) -> elf06 (their draw lists). elf08 starts elf09 at its end. With `KZ_LIGHTS_EARLY=1` the runtime starts elf09 when
elf11 has ended:

1. `lights_start`, after elf11: stores the address and the length of the list of lights where elf08 would (elf09's structure + A0C, + A10), from the first
   elf13's output (+ 10, + C), and puts elf09 into the taskset with the arguments it had in the frames before.
2. That elf09 starts the shadow tasks by itself, as always.
3. `lights_done`: when elf08 starts elf09 at its end, that task is taken off the taskset without a run.

It learns the arguments by scene (elf11's own 16 bytes of arguments) from normal frames, and begins after 30 in a row in which arguments and words were as expected.

## Invariants

- **The early start belongs to one run of elf11** (`lights_frame` gives it a number, `lights_start` compares it) and only comes if elf08 has not started the lights itself (`Lights::seen`). The worker can lose its processor between the
  end of elf11 and `lights_start` for longer than elf08 takes, even into the next frame. A second elf09 adds shadow tasks to a frame that is over: elf06 reads address 0, or the main thread's counters never reach zero again (a freeze).
- elf09 runs once a frame: `Lights::owed` says that elf08's start is still to come, `Lights::id` which task is ours. If none came by the next elf11, it goes off.
- In every frame, when elf08's start comes, its arguments and the two words it stored are compared with what was used. A difference: off for that scene, logged.
- The main thread's three counters (lines 011F4380 lights, 011F4400 geometry and forward, 011F4480 shadows) are zero together only at the end of all: elf09 adds its shadow
  tasks to theirs before it lowers its own.
- `Taskset::lights_m` is not held while the taskset's line is changed to make the task pending: a worker may take it at once.

## Interactions

- `KZ_ASIDE=2` with it: the shortest middle frame (6.12 ms), but uneven (frame to frame p99 3.74 ms). 1 stays the better one.
- wait-audit: counter LIGHTS_EARLY.
- The recorder of task-footprint found the dependency; after a change of the game's version look again.

## Evidence

- What elf09 needs of elf08: [data](../../docs/data/lights-2026-12-23.txt), [data](../../docs/data/touch-2026-12-23.txt).
- **Run 2026-12-23** by `tools/k2xauto.py`, one run each ([data](../../docs/data/auto-2026-12-23.txt), "stack"), against `KZ_ASIDE=1,KZ_RAY_SPLIT=32`: smoky view p50 6.80 to 6.22 ms, 1 % / 0.1 % low
  119 / 109 to 127 / 117 fps, frame to frame p99 1.92 to 2.25 ms; light view p50 4.66 to 4.22 (RTSS's limit), 1 % / 0.1 % low 150 / 136 to 199 / 171, frame to frame 2.18 to 0.98. A second run with the jobs
  recorded: 13,775 early starts in 16,421 flips, never off.
- **A second run of the same settings** (20:01, "back-on-work"): smoky p50 6.26, 1 % / 0.1 % low 122 / 112, frame to frame 2.71; light 171 / 139, frame to frame 1.76. With the runs
  without it (smoky 1 % low 122 122 122 and 119, frame to frame 1.90 1.86 1.90 1.92; light 1 % low 169 158 157 and 150): **sure is the shorter middle frame, about 0.5 ms at the
  smoky spot. There the lows are the same and the change from frame to frame is larger; in the light view the lows are better, by less than the first run said.**
- **Corrected 2026-12-23, 20:50** (the user: "I'm not seeing the same .1% lows you say you measured"): the light view's numbers are after RTSS's limiter. Before it: 149 / 136 fps without, 162 / 145 and 159 / 134 with, frame to frame 2.32 against 2.37 and 2.46 ms: a small gain in the lows, none in evenness.
- Picture: 12 of each view, off and on: ground and shadows the same in brightness and colour. Draws, passes and clears a frame are as steady as without it.
- SPURS suite on and off: 0 failed (it does not run these tasks). On in the versions the user has played since 2026-12-26; not looked at by itself. One level only.

## History and pitfalls

- 2026-12-23: built, run, merged into `work`.
- 2026-12-24, 20:00: a crash in elf06 (read of address 0), six cores, one queue thread (run y6-h1), in the same millisecond as a second "from here on the lights ..." line. Found: the race above. **Proved** by a build that holds the worker
  back for 6 ms every 400 frames: the old code froze or switched itself off within seconds, on eight cores too; a check of `seen` alone still failed (the next frame had begun); with the number of the run two runs of 40 s, eight and six
  cores, went through with the lights early all the time. The run of 15:55 that did not end when asked to is most likely the same.
  The branch `cpu-series` on the fork had the fault in its first form (18da275, step 3); replaced the same evening (b33f9ae, step 4). After it: eight runs of a minute, five of them kept to six cores, none stopped.
