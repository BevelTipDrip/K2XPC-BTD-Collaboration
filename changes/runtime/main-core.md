---
id: main-core
title: "KZ_MAIN_CORE=n: a core of its own for the engine's main thread"
digest: "Rejected: the main thread gains 0.22 ms a frame, the workers lose a core and elf08 takes 5 % longer. No shorter frames, 0.1 % low 12 fps worse."
chapter: waits
plain: "A core of its own for the main thread, which shares one with SPU work almost half of the time."
gain: "none: the main thread gains 0.22 ms, but the workers lose a core, and the 0.1 % low falls by 12 fps"
area: runtime
status: rejected
default: off
origin: ours
upstream: no
files:
  - runtime/src/runtime.cpp
  - runtime/src/spurs.cpp
symbols:
  - thread_core
settings:
  - KZ_MAIN_CORE
tests: []
docs:
  - data/work-1.1.0-2026-12-25.txt
issues:
  - "[[gpu-starved]]"
depends_on: []
related:
  - "[[wait-audit]]"
  - "[[visible-native]]"
checked: 2026-12-25
---
## What it does

Only on branch `feature/main-thread-core` (this PC), not in `work`. The main thread's affinity is both halves of core n, that of the SPURS workers everything else. Only with twelve processors or more.

## Invariants

- Affinity is set by each thread for itself, inside the process's own mask (KZ_AFFINITY): if core n is not wholly in it, nothing happens.

## Interactions

- KZ_STAGES_CORE=5 ([[queue-stages]]) holds core 5: with both, twelve processors are left to twelve workers, the recorder and the driver.

## Evidence

[Data](../../docs/data/work-1.1.0-2026-12-25.txt). Measured first (MAIN_AT, [[wait-audit]]): a job runs on the other half of the main thread's core 40 to 48 % of its time, and the same stretches of its code (return address to return
address, 70 of them, medians) then take 13 to 23 % longer. Windows moves it about twice a frame.

With core 4 for it alone: its work 2.44 to 2.22 ms a frame (still), as reckoned. But elf08 5.87 to 6.15 ms, and the frames: middle 4.97 to 5.01 ms, 0.1 % low 132 to 120 fps (still), 127 to 116 (swinging).

## History and pitfalls

- 2026-12-25: tried because the main thread took 0.4 ms longer when elf13 got shorter ([[visible-native]]). The reason was found; this cure costs as much as it brings.
- What follows from it: the processor is full. Less SPU work in all makes the main thread faster too; moving threads about does not (upstream's notes say the same of placing all of them).
