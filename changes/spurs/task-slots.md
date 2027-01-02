---
id: task-slots
title: "KZ_TASK_SLOTS=1: as many tasks at once as there are workers for them, six instead of five"
digest: "The engine asks for 5 tasks at once. With KZ_LIST_HALVES=4 that is full, and what KZ_LIGHTS_EARLY starts early waits. More workers cannot help before this."
chapter: waits
plain: "The engine allows five tasks at once, because it had five SPUs for them. Here there are six workers, and the sixth sat idle while lights and shadows waited."
gain: "draw lists done after 2.64 ms, not 2.85"
area: spurs
status: active
default: on
origin: ours
upstream: candidate (withdrawn 2027-01-02: https://github.com/dodoflump/K2XPC/pull/152)
files:
  - runtime/src/spurs.cpp
symbols:
  - cellSpursCreateTasksetWithAttribute
settings:
  - KZ_TASK_SLOTS
tests:
  - "tests/spurs, with KZ_TASK_SLOTS=1"
docs:
  - data/second-level-2026-12-25.txt
issues:
  - "[[gpu-starved]]"
depends_on: []
related:
  - "[[list-halves]]"
  - "[[lights-early]]"
checked: 2026-12-25
---
## What it does

A taskset has a most number of tasks that run at the same time. The engine asks for 5 for tm_general (the draw lists) and tm_AI: all SPUs it has on the console. Upstream raises 5 to its own number of workers for job lists, not for
tasksets, where it made no difference: one elf08 and two elf07 at a time. With [[list-halves]] at 4 there are four elf08 and an elf07 for more than a millisecond, and the lights (elf09), the shadow maps' visibility and their lists,
which [[lights-early]] starts beside them, waited for one of the five to end while a sixth worker slept. With `KZ_TASK_SLOTS=1` a taskset that asks for 5 gets as many as there are task workers.

## Invariants

- Never more than 6: the engine's tasks expect SPU numbers below 6 (upstream's note at KZ_TASK_WORKERS).
- Only when there are more than five task workers (12 logical processors: four, so nothing changes there).

## Interactions

- `KZ_ASIDE=1` leaves the particles' ray casts to the same workers (0.9 of the six on average): with `KZ_ASIDE=0` as well the lists end another 0.24 ms earlier, but the frames got no shorter.
- The second elf07 now starts with the first and takes the sixth place; the lights still wait for the first elf07 to end. Lights before the second elf07 would be the next step [not tried].

## Evidence

[Data](../../docs/data/second-level-2026-12-25.txt), 3. Second level, still: the lists are done 2.64 ms after the start of the first, not 2.85; the frame's mean does not change by itself (4.62, 4.64 ms). With [[sound-rays]]: see there.
On the critical path of long frames while the camera swings, elf08 goes from 1.38 to 0.47 ms and others take its place.

## History and pitfalls

- 2026-12-25: found with `tools/k2xchain.py`: a task that was started at 0.93 ms ran at 1.86, exactly when another ended. My first explanation, that the ray casts took the place, was only part of it: without them it still waited, with a
  worker free.
- **"From here on the lights start beside the geometry" in the log says that the task was made ready, not that it ran.** Since KZ_LIST_HALVES=4 (2026-12-24) it had not.
