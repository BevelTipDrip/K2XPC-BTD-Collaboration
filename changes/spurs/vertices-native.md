---
id: vertices-native
title: "KZ_VERTICES_NATIVE: the vertices of particles (wws01) as a whole job in C++"
digest: "Eight at once, rounding toward zero. At the end in this order: system +20 = 0, object +220 down, lock +4 down; the last opens the card's lock."
chapter: native
plain: "The corners of each particle on the screen, worked out where the data lies."
gain: "14 → 1.6 us a job (on tape)"
area: spurs
status: active
default: off
origin: ours
upstream: candidate
files:
  - runtime/src/particle_vertices.cpp
symbols: []
settings:
  - KZ_VERTICES_NATIVE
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

A job makes the vertices of one particle system: {system, view, format}. Squares or fans of four triangles, turned to the eye or stretched along the speed, lit or not, with trails, bytes from curves, two kinds of fading; particles of 128 or 352
bytes. A vertex is 18 to 30 bytes, its parts chosen by bits of the format (12 place, 200 way since the last frame, 20 normal, 10 colour, 400 four bytes from curves, 1 place in the texture). Formats: the head of `particle_vertices.cpp`.

## Invariants

- The program's order of operations, rounding toward zero; a group of eight in which a number leaves the processor's range goes through the same steps in the SPU's own arithmetic.
- Vertices are written in order, in whole lines, never read back.
- At the end, in this order: system +20 = 0, object +220 minus 1, lock +4 minus 1; the last job opens the card's lock with the word at +8.

## Interactions

- Takes the place of [[particle-vertex]] (one vertex at a time) where it is on. [[particles-half]]: takes address and lock from memory as the program does. [[particles-before]]: what draw lists see is compared on tape.
- Given back: the lamp dimmed by a grid (+9F0 is 2 or more, lit), more than 64 pictures in a texture, constants out of bounds. The log names the first four.

## Evidence

- Tapes: `level2` right 118 of 120 (so is the program: two jobs go on to one that is not on the tape), `tasks` 40 of 40; 14.3 to 1.6 and 19.0 to 3.7 us; by kind 8.9 to 23 us against 0.7 to 1.4.
- 154,000 changed jobs; found one mistake (the middle vertex's way in fans without a trail). Eight threads on one job up to 4,000 times, also mixed with the translated program: lock, counters and vertices exact.

## History and pitfalls

- 2026-12-28: written by a sub-agent in 30 minutes from the translated program.
- With fewer than four curves the program reads the kind of the missing ones from what an earlier job left at 19A84: those bytes of a vertex differ from run to run in the original, too.
