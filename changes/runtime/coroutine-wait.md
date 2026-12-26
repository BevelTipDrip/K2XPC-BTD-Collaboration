---
id: coroutine-wait
title: "A recording of the time when all five coroutines of the object update wait for an SPU"
digest: "sub_731F8 looks round and round until one can go on: samples show it as work. A word that is NOT zero means ready. 0.19 ms a tick, 0.62 the night before."
chapter: measure
plain: "Shows when the main thread stands still in the update of the game's objects, which looks like work to a profiler."
gain: "0.19 ms of a tick"
area: runtime
status: active
default: on
origin: ours
upstream: no
files:
  - runtime/src/tick.cpp
symbols:
  - sub_000731F8
settings: []
tests: []
docs: []
issues:
  - main-thread-waits
depends_on: []
related:
  - tick-watch
  - plain-jump
checked: 2026-12-25
---
## What it does

Only on branch `feature/coroutine-wait` (1a0faaa), not in `work`. The update of all objects (sub_67B760) runs up to five at a time; a soldier's animation (sub_6485D8) is given to an SPU, and the next object goes on until it is there. When all wait,
sub_731F8 looks round and round. The hook records that as a wait of the main thread (`MAIN_WAIT 731F8`, with the number that wait).

## Invariants

- The word a coroutine waits for becomes 1 when the answer is there. I had it the wrong way round first: the game stood in the loading screen.

## Interactions

- None: with the recorder off the engine's function runs.

## Evidence

[Data](../../docs/data/particles-half-2026-12-25.txt). Second level: 4 waits a tick, 33 us in the middle, 105 for the longest tenth, 0.19 ms a tick. A build of the night before (without [[sound-rays]], [[task-slots]], [[physics-first]],
[[particle-vertex]]): 0.62 ms a tick in 3.7 waits, by samples. What was built since for other reasons has already taken two thirds of it away.

## History and pitfalls

- 2026-12-25: built to see what the waits end with; with 0.19 ms left there was no need.
