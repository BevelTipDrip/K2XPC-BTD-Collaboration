---
id: probes-native
title: "KZ_PROBES_NATIVE: the light at the place of an object (wws05) in C++, as a job or without one"
digest: "2: the draw lists work their light out themselves. The picture is written before the block's gate opens; the counter (+78) stays up until the run is over."
chapter: native
plain: "Some 540 tiny jobs a frame work out how light falls on objects; starting them costs about as much as the work."
gain: "1.7 → 0.25 ms a frame, 511 → 112 jobs"
area: spurs
status: active
default: off
origin: ours
upstream: candidate
files:
  - runtime/src/probes_native.cpp
  - runtime/src/probes.h
  - runtime/src/lists.cpp
symbols: []
settings:
  - KZ_PROBES_NATIVE
tests: []
docs:
  - spu-rewrite.md
issues:
  - "[[spu-work-on-the-gpu]]"
depends_on:
  - "[[native-functions]]"
related:
  - "[[job-tapes]]"
checked: 2026-12-28
---
## What it does

wws05 finds the up to four light points nearest to a place, mixes their nine colours and puts out either those (for a particle system) or a picture of 8 x 8 (for an object). `=1`: the whole job natively. `=2`: also, the native draw lists (elf08,
elf07) call the same function for their own objects instead of queueing a job for each. Formats (job B0 bytes, turning DA0, point 60): the head of `probes_native.cpp`.

## Invariants

- Cut off, do not round; add in the order 1, 0, 2 to 8; of points equally far the first found stays.
- With 2: a picture is written before the block's gate can open (the writer holds one count of it), and the job's counter (+78) stays up by one from the first picture to the end of the run: the engine waits for it (0050F668) before it frees the points.
- Kept between frames: the four points found for a place, 2,048 slots shared by all workers. An entry counts only if the four distances are the same to the bit; every 256th hit is searched anew.

## Interactions

- 2 needs [[geometry-native]] (and [[forward-native]] for elf07's). wws03 still makes 139 jobs a run (nine colours for a particle system); doing those in [[feeder-native]] would also end wws01's wait for them: not built.
- Takes the place of [[light-probes]].

## Evidence

- Tapes: `level2` right 119 of 120 (as translated), `tasks` 40 of 40; 3.5 to 4.7 us to 1.0. 26,602 places and 300,000 changed jobs: none different. The list with 2 against the translated one and its jobs: 40 taped, 560 changed runs the same.
- In the game (pb-1, pb-2, second level): 511 jobs and 1.23 ms with 1, 112 and 0.25 ms with 2; elf08 0.70 to 0.75. Lows the same. First level (pb-3): no error, light on objects as before.

## History and pitfalls

- 2026-12-28: written by a sub-agent in 33 minutes from the translated program.
- The player of tapes cannot judge elf08 with 2 (the points are not on its tape).
