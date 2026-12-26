---
id: plain-jump
title: "KZ_PLAIN_JUMP=1: a finished coroutine leaves its stack without unwinding it"
digest: "Only for the jumps inside fiber.cpp, where nothing on the stack needs cleaning up. The game's own setjmp (jump.cpp) keeps its frame: upstream tried without."
chapter: port
plain: "Switching from one game object to the next unwound the whole stack. Now it only sets the registers."
gain: "0.1 ms of a logic tick at most"
area: runtime
status: active
default: off
origin: ours
upstream: no
files:
  - runtime/src/fiber.cpp
symbols:
  - fiber_main
settings:
  - KZ_PLAIN_JUMP
tests: []
docs:
  - data/object-update-2026-12-24.txt
issues:
  - "[[main-thread-waits]]"
depends_on: []
related:
  - "[[tick-watch]]"
  - "[[tick-spread]]"
checked: 2026-12-24
---
## What it does

The logic tick updates every object of the game in a piece of work of its own (sub_0067B760), up to five in turns, on stacks of the engine's own; `fiber.cpp` gives each a Windows fiber. A piece that ends jumps back to the start of its fiber
with longjmp and takes the next object. Windows' longjmp unwinds the stack frame by frame if the buffer names a frame (setjmp puts it there): 0.76 us a few frames deep. With the frame set to 0 it only sets the registers: 0.02 us.

## Invariants

- Nothing with a destructor may lie on such a stack when the piece ends: it would not run. Today there is only translated game code and the hooks it calls, all returned by then.
- Not for `jump.cpp`: upstream's docs\K2XPC.md says the game stopped after loading a checkpoint without the frame there.

## Interactions

- None known. `tests/services` has a test of 1,200 such pieces; it runs the game's code and was not run.

## Evidence

- [Data](../../docs/data/object-update-2026-12-24.txt), part F: the two times above, 100,000 jumps each, twice.
- In the game it is worth 0.1 ms a tick at most (1.5 to 1.8 ms), less than the spread between runs. Two runs of 35 s a view with it (pm-e, pm-f): no crash, no flashing. SPURS suite 0 failed (it does not use this).

## History and pitfalls

- 2026-12-24: found by sampling the tick: 0.14 ms of it stood still under sub_732D8. Built, run, merged into `work`. A tidy small thing for upstream, not a gain anyone would see.
