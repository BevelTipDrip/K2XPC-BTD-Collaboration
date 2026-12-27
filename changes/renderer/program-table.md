---
id: program-table
title: "Programs by address in a table of fixed size, not in two maps that only grow (KZ_PROGRAM_TABLE=0: the maps)"
digest: "Two maps by address doubled in one draw: 17.5 ms, once a minute. A place may be taken only if its copy is older than two blocks, else a draw is lost."
chapter: renderer
plain: "Two hash maps of shader programs doubled in size in the middle of a draw. Now a table of fixed size."
gain: "the longest frame 20 → 8 ms (with sets-spread)"
area: renderer
status: active
default: on
origin: ours
upstream: submitted https://github.com/dodoflump/K2XPC/pull/133
files:
  - runtime/src/gpu/pipeline.cpp
  - tests/rsx/test.cpp
  - tests/rsx/run.sh
symbols:
  - place_of
  - program_at
  - fprog_get
settings:
  - KZ_PROGRAM_TABLE
tests:
  - tests/rsx scenes (program places; KZ_PROGRAM_TABLE=4)
docs:
  - data/gpu-starved-2026-12-25.txt
issues:
  - "[[gpu-starved]]"
depends_on: []
related:
  - "[[sets-spread]]"
  - "[[early-block-labels]]"
checked: 2026-12-25
---
## What it does

The engine writes patched copies of its fragment programs to new addresses all the time. `program_at` (what was found at an address) and `fprog_get` (a copy of what it held, for a draw that comes after the memory was given to something
else) kept every address for good, in two maps. At 131,073 addresses, after about a minute of play, both doubled in the same draw: 7.60 + 9.89 ms on the drawing thread, one frame of 18 to 24 ms.
Now: 8,192 places, an address may be in any of eight (four until 2026-12-26) and takes the one used longest ago; one lookup a draw for both.

## Invariants

- `fprog_get`'s copy is of use for three blocks (`program_blocks - block <= 2`), some 250 addresses. If a place that young is taken, the log says so ("a program's place was taken while its copy could still be needed").
- Taking a place forgets both halves (`last`, `kept.p`, `kept.tick`): a program left over would be believed while nothing new was sent (`guest_tick`).

## Interactions

- [[early-block-labels]] makes the copies needed more often.
- KZ_TEST_KEPT=1 fails two checks of the scene "constants", with the maps too: the scene changes constants without a new command.

## Evidence

Second level, swinging view, 45 s, one run each ([data](../../docs/data/gpu-starved-2026-12-25.txt)), together with [[sets-spread]]: longest frame 20.1 -> 8.3 ms, draws of 1 ms and more 44 -> 0; 0.1 % low 130.5 -> 133.8 fps,
1 % 147.5 -> 152.4 (within what runs differ by). Looking programs up, heavy still view: 563 -> 302 us a frame. Renderer suite 584 checks in every variant, 0 failed; the planted mistake fails 36 of 48 strips.

## History and pitfalls

- **2026-12-26: four places for an address are too few.** 84 of 866 logs have "a program's place was taken while its copy could still be needed", one to four times each. No draw was ever left out by it (0 of the logs). In the clean series an address has eight places in the
  same table: no such line in the first run, and looking up costs no more. In `work` since 10e2cc5: no such line in its first run either.
- 2026-12-25: found with SLOW_DRAW ([[wait-audit]]). First suspected: a new block of card memory (0.2 ms, none during play), then a circle of waits.
- Code of upstream's (1.1.0 has it too).
